// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// What the library takes from its host executable (SPEC.md section 7): the host's objects (FIFileSystem,
// FILogFileMgr), the shared empty-string headers of FStringA and FStringW, and the small-block allocator behind the
// aligned and untracked allocation hooks. Every host function is an export of the process's main module, looked up
// by name.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FString.h>
#include <FireWorks/FIFile.h>
#include <FireWorks/FILogFile.h>
#include <FireWorks/FMemHooks.h>
#include <FireWorks/FSTLBlockAllocator.h>

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
//---------------------------------------------------------------------------------------------------------------------
// Looking up host exports

// The address of an export of the main module, or NULL. The result is cached in `cache`; two threads making the
// first call at the same time both store the same address, so the race is harmless.
void* FindHostExport(void* volatile* cache, const char* szName)
{
	void* p = *cache;
	if(p == NULL)
	{
		HMODULE hHost = GetModuleHandleW(NULL);
		p = hHost != NULL ? reinterpret_cast<void*>(GetProcAddress(hHost, szName)) : NULL;
		if(p != NULL)
			InterlockedExchangePointer(cache, p);
	}
	return p;
}

// Product rule (SPEC.md 7.3): a missing host export the library cannot do without ends the process with a message.
void MissingHostExport(const char* szName)
{
	char szMessage[256];
	_snprintf_s(szMessage, sizeof(szMessage), _TRUNCATE,
				"FireWorks: the host executable does not export %s; cannot continue.\n", szName);
	fputs(szMessage, stderr);
	fflush(stderr);
	OutputDebugStringA(szMessage);
	abort();
}

void* RequireHostExport(void* volatile* cache, const char* szName)
{
	void* p = FindHostExport(cache, szName);
	if(p == NULL)
		MissingHostExport(szName);
	return p;
}

typedef void* (__cdecl* PointerGetter)();

void* volatile s_pGetFileSystemMgr = NULL;
void* volatile s_pGetLogFileMgr = NULL;
void* volatile s_pGetStringAInit = NULL;
void* volatile s_pGetStringWInit = NULL;

void* CallPointerGetter(void* volatile* cache, const char* szName)
{
	PointerGetter pfn = reinterpret_cast<PointerGetter>(RequireHostExport(cache, szName));
	return pfn();
}

//---------------------------------------------------------------------------------------------------------------------
// The host's small-block allocator

typedef void* (__cdecl* GetAllocatorFn)(bool);
typedef void* (__cdecl* AllocateFn)(size_t);
typedef bool (__cdecl* DeallocateFn)(void*);

enum BindingState
{
	BINDING_UNKNOWN = 0,	// the exports were not looked up yet
	BINDING_HOST = 1,		// all nine exports exist
	BINDING_RUNTIME = 2,	// at least one is missing: the C runtime only, for the rest of the process
};

volatile LONG s_eBinding = BINDING_UNKNOWN;
GetAllocatorFn s_pfnGetAllocator = NULL;
AllocateFn s_pfnAllocate = NULL;
DeallocateFn s_pfnDeallocate = NULL;
// Set once GetSmallObjectAllocator(false) has answered with an allocator; it is not asked again afterwards.
volatile LONG s_bAllocatorExists = 0;

void BindAllocator()
{
	static const char* const aszNames[] = {
		"GetSmallObjectAllocator", "FSBAAllocate", "FSBADeallocate", "FSBADisable", "FSBAIsDisabled",
		"FSBAIsSmallBlock", "FSBAHasAllocatorForSize", "FSBAGetMaxAllocatorSize", "FSBAPreventCreation",
	};
	HMODULE hHost = GetModuleHandleW(NULL);
	bool bAll = hHost != NULL;
	void* apfn[9] = {};
	for(int i = 0; i < 9 && bAll; ++i)
	{
		apfn[i] = reinterpret_cast<void*>(GetProcAddress(hHost, aszNames[i]));
		bAll = apfn[i] != NULL;
	}
	if(bAll)
	{
		s_pfnGetAllocator = reinterpret_cast<GetAllocatorFn>(apfn[0]);
		s_pfnAllocate = reinterpret_cast<AllocateFn>(apfn[1]);
		s_pfnDeallocate = reinterpret_cast<DeallocateFn>(apfn[2]);
		MemoryBarrier();
	}
	InterlockedExchange(&s_eBinding, bAll ? BINDING_HOST : BINDING_RUNTIME);
}

// True when the host's allocator is to be used for this call.
bool HostAllocatorAvailable()
{
	if(s_eBinding == BINDING_UNKNOWN)
		BindAllocator();
	if(s_eBinding != BINDING_HOST)
		return false;
	if(s_bAllocatorExists)
		return true;
	if(s_pfnGetAllocator(false) == NULL)
		return false;
	InterlockedExchange(&s_bAllocatorExists, 1);
	return true;
}

bool IsPowerOfTwo(size_t n)
{
	return n != 0 && (n & (n - 1)) == 0;
}

// An alignment the C runtime accepts: 0 becomes 1, anything else not a power of two the next power of two.
size_t UsableAlignment(size_t nAlignment)
{
	if(IsPowerOfTwo(nAlignment))
		return nAlignment;
	size_t n = 1;
	while(n < nAlignment && n < (size_t(1) << (sizeof(size_t) * 8 - 1)))
		n <<= 1;
	return n;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
// The host's objects

FIFileSystem& FIFileSystem::GetInstance()
{
	return *static_cast<FIFileSystem*>(CallPointerGetter(&s_pGetFileSystemMgr, "GetFileSystemMgr"));
}

FILogFileMgr& FILogFileMgr::GetInstance()
{
	return *static_cast<FILogFileMgr*>(CallPointerGetter(&s_pGetLogFileMgr, "GetLogFileMgr"));
}

FStringA::FStringAData* FStringA_GetStringInitData()
{
	return static_cast<FStringA::FStringAData*>(CallPointerGetter(&s_pGetStringAInit, "FStringA_GetStringInitData"));
}

FStringW::FStringWData* FStringW_GetStringInitData()
{
	return static_cast<FStringW::FStringWData*>(CallPointerGetter(&s_pGetStringWInit, "FStringW_GetStringInitData"));
}

//---------------------------------------------------------------------------------------------------------------------
// The allocation hooks

void* FireMallocAlignedNoTracking(size_t nSize, size_t nAlignment, const char* /*szFile*/, int /*nLine*/)
{
	const size_t nAlign = UsableAlignment(nAlignment);
	if(HostAllocatorAvailable())
	{
		const size_t nRounded = (nSize + nAlign - 1) & ~(nAlign - 1);
		void* p = s_pfnAllocate(nRounded);
		if(p != NULL)
			return p;
	}
	return _aligned_malloc(nSize, nAlign);
}

void FireFreeAlignedNoTracking(void* pBlock)
{
	if(pBlock == NULL)
		return;
	if(HostAllocatorAvailable() && s_pfnDeallocate(pBlock))
		return;
	_aligned_free(pBlock);
}

void* FireMallocNoTracking(size_t nSize, const char* /*szFile*/, int /*nLine*/)
{
	if(HostAllocatorAvailable())
	{
		void* p = s_pfnAllocate(nSize);
		if(p != NULL)
			return p;
	}
	return malloc(nSize);
}

void FireFreeNoTracking(void* pBlock)
{
	if(pBlock == NULL)
		return;
	if(HostAllocatorAvailable() && s_pfnDeallocate(pBlock))
		return;
	free(pBlock);
}
