// srv_prefetch.cpp - the server's modules read ahead at start (ticket 0922). What and why: srv_prefetch.h.
// Written 2026-11-29 for this repository (GPL-3.0-or-later).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "srv_prefetch.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <atomic>
#include <mutex>

namespace {

// ntdll's documented DLL load notification (LdrRegisterDllNotification, Windows Vista and later); own names so that no
// winternl.h type clashes with another header.
struct PfUnicodeString
{
	USHORT Length;
	USHORT MaximumLength;
	PWSTR Buffer;
};
struct PfDllLoaded
{
	ULONG Flags;
	const PfUnicodeString* FullDllName;
	const PfUnicodeString* BaseDllName;
	PVOID DllBase;
	ULONG SizeOfImage;
};
const ULONG kPfReasonLoaded = 1;
typedef VOID(CALLBACK* PfNotify)(ULONG reason, const PfDllLoaded* data, PVOID ctx);
typedef LONG(NTAPI* PfRegister)(ULONG flags, PfNotify fn, PVOID ctx, PVOID* cookie);
typedef LONG(NTAPI* PfUnregister)(PVOID cookie);
typedef BOOL(WINAPI* PfPrefetch)(HANDLE, ULONG_PTR, PWIN32_MEMORY_RANGE_ENTRY, ULONG);

const char* const kNames[] = {"lua51_x64.dll", "CvLocalization_x64.dll", "CvGameDatabase_x64.dll", "CvGameCore_Expansion2_x64.dll"};
const int kMaxNames = 12;
const int kMaxQueue = 16;
static_assert(kMaxNames + 1 <= kMaxQueue, "every name once plus server.exe");
const DWORD kWaitForLoadsMs = 600000;

struct Item
{
	PVOID base;
	SIZE_T size;
	char name[64];
};

struct State
{
	PfPrefetch prefetch = nullptr;
	PfUnregister unregister = nullptr;
	PVOID cookie = nullptr;
	SrvPrefetchLog log = nullptr;
	char names[kMaxNames][64] = {};
	std::atomic<bool> done[kMaxNames];   // set once: by the loader's callback or by the start's look-up, whichever is first
	int nameCount = 0;
	// the loader's callback and the start fill (under qlock), the thread drains
	SRWLOCK qlock = SRWLOCK_INIT;
	Item queue[kMaxQueue] = {};
	std::atomic<int> queued{0};
	std::atomic<int> taken{0};
	HANDLE wake = nullptr;   // auto-reset: something queued
	HANDLE idle = nullptr;   // manual-reset: set while the queue is empty and nothing is being read
	std::mutex mu;           // summary
	std::string summary;
	std::atomic<bool> started{false};
};

State& S()
{
	static State s;
	return s;
}

void Log(const char* fmt, ...)
{
	State& s = S();
	if(!s.log)
		return;
	char line[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	s.log(line);
}

// ASCII case-insensitive compare of a UTF-16 base name with an ASCII name (the loader's callback: no CRT locale calls).
bool SameName(const wchar_t* w, size_t wlen, const char* a)
{
	size_t i = 0;
	for(; i < wlen && a[i]; ++i)
	{
		wchar_t c = w[i];
		char d = a[i];
		if(c >= L'A' && c <= L'Z')
			c = (wchar_t)(c - L'A' + L'a');
		if(d >= 'A' && d <= 'Z')
			d = (char)(d - 'A' + 'a');
		if(c != (wchar_t)(unsigned char)d)
			return false;
	}
	return i == wlen && !a[i];
}

int NameIndex(const wchar_t* w, size_t wlen)
{
	State& s = S();
	for(int i = 0; i < s.nameCount; ++i)
		if(SameName(w, wlen, s.names[i]))
			return i;
	return -1;
}

void Enqueue(PVOID base, SIZE_T size, const char* name)
{
	State& s = S();
	AcquireSRWLockExclusive(&s.qlock);   // the loader's callback holds the loader lock here; nothing under qlock loads
	const int n = s.queued.load();
	if(n < kMaxQueue)   // each name once and server.exe: kMaxNames + 1 <= kMaxQueue
	{
		Item& it = s.queue[n];
		it.base = base;
		it.size = size;
		strncpy_s(it.name, name, _TRUNCATE);
		ResetEvent(s.idle);
		s.queued.store(n + 1);   // publishes the item
	}
	ReleaseSRWLockExclusive(&s.qlock);
	SetEvent(s.wake);
}

VOID CALLBACK OnDll(ULONG reason, const PfDllLoaded* d, PVOID)
{
	// under the loader lock: compare, copy, signal; nothing else
	if(reason != kPfReasonLoaded || !d || !d->BaseDllName || !d->BaseDllName->Buffer)
		return;
	const int i = NameIndex(d->BaseDllName->Buffer, d->BaseDllName->Length / sizeof(wchar_t));
	State& s = S();
	if(i < 0 || s.done[i].exchange(true))
		return;
	Enqueue(d->DllBase, d->SizeOfImage, s.names[i]);
}

SIZE_T ImageSize(HMODULE m)
{
	const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)m;
	if(!m || dos->e_magic != IMAGE_DOS_SIGNATURE)
		return 0;
	const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)((const char*)m + dos->e_lfanew);
	return nt->Signature == IMAGE_NT_SIGNATURE ? (SIZE_T)nt->OptionalHeader.SizeOfImage : 0;
}

void Read(const Item& it)
{
	State& s = S();
	LARGE_INTEGER f, a, b;
	QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&a);
	WIN32_MEMORY_RANGE_ENTRY r;
	r.VirtualAddress = it.base;
	r.NumberOfBytes = it.size;
	const BOOL ok = s.prefetch(GetCurrentProcess(), 1, &r, 0);
	const DWORD err = ok ? 0 : GetLastError();
	QueryPerformanceCounter(&b);
	const double ms = (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)f.QuadPart;
	const double mb = (double)it.size / 1048576.0;
	if(ok)
		Log("prefetch: %s %.1f MB in %.1f ms (ticket 0922)", it.name, mb, ms);
	else
		Log("LOUD: prefetch: %s %.1f MB: PrefetchVirtualMemory failed (error %lu) after %.1f ms; its pages load on first use as "
		    "before (ticket 0922)", it.name, mb, err, ms);
	char part[128];
	sprintf_s(part, "%s %.1f MB %.0f ms%s", it.name, mb, ms, ok ? "" : " FAILED");
	std::lock_guard<std::mutex> lk(s.mu);
	if(!s.summary.empty())
		s.summary += "; ";
	s.summary += part;
}

DWORD WINAPI ThreadMain(void*)
{
	State& s = S();
	typedef HRESULT(WINAPI * SetDesc)(HANDLE, PCWSTR);
	if(SetDesc f = (SetDesc)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetThreadDescription"))
		f(GetCurrentThread(), L"vp-prefetch");
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
	const ULONGLONG t0 = GetTickCount64();
	for(;;)
	{
		while(s.taken.load() < s.queued.load())
		{
			Read(s.queue[s.taken.load()]);
			s.taken.fetch_add(1);
		}
		bool all = true;
		for(int i = 0; i < s.nameCount; ++i)
			all = all && s.done[i];
		if(s.taken.load() == s.queued.load())
			SetEvent(s.idle);
		if(all && s.taken.load() == s.queued.load())
			break;
		const ULONGLONG gone = GetTickCount64() - t0;
		if(gone >= kWaitForLoadsMs)
		{
			std::string missing;
			for(int i = 0; i < s.nameCount; ++i)
				if(!s.done[i])
					missing += std::string(missing.empty() ? "" : ", ") + s.names[i];
			Log("prefetch: not loaded within %lu s, not prefetched: %s (ticket 0922)", kWaitForLoadsMs / 1000, missing.c_str());
			break;
		}
		WaitForSingleObject(s.wake, (DWORD)(kWaitForLoadsMs - gone));
	}
	if(s.cookie && s.unregister)
		s.unregister(s.cookie);
	s.cookie = nullptr;
	// a load between the last drain and the unregister is read here
	while(s.taken.load() < s.queued.load())
	{
		Read(s.queue[s.taken.load()]);
		s.taken.fetch_add(1);
	}
	SetEvent(s.idle);
	return 0;
}

}  // namespace

bool SrvPrefetchStart(const std::vector<std::string>& extraNames, SrvPrefetchLog log, std::string& why)
{
	State& s = S();
	if(s.started.exchange(true))
	{
		why = "already started";
		return true;
	}
	s.log = log;
	HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
	HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	s.prefetch = k32 ? (PfPrefetch)(void*)GetProcAddress(k32, "PrefetchVirtualMemory") : nullptr;
	if(!s.prefetch)
	{
		why = "no PrefetchVirtualMemory on this Windows (8 and later have it): the modules load on first use as before";
		return false;
	}
	for(int i = 0; i < kMaxNames; ++i)
		s.done[i].store(false);
	for(const char* n : kNames)
		strncpy_s(s.names[s.nameCount++], n, _TRUNCATE);
	for(const std::string& e : extraNames)
	{
		if(e.empty() || s.nameCount >= kMaxNames)
			continue;
		bool dup = false;
		for(int i = 0; i < s.nameCount; ++i)
			dup = dup || _stricmp(s.names[i], e.c_str()) == 0;
		if(!dup)
			strncpy_s(s.names[s.nameCount++], e.c_str(), _TRUNCATE);
	}
	s.wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	s.idle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if(!s.wake || !s.idle)
	{
		why = "no event (error " + std::to_string(GetLastError()) + ")";
		return false;
	}
	// server.exe itself first, then the listed modules already loaded; the rest as the loader maps them
	{
		HMODULE self = GetModuleHandleW(nullptr);
		wchar_t path[MAX_PATH];
		char name[64] = "server.exe";
		const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
		if(n && n < MAX_PATH)
		{
			const wchar_t* b = wcsrchr(path, L'\\');
			WideCharToMultiByte(CP_ACP, 0, b ? b + 1 : path, -1, name, sizeof(name), nullptr, nullptr);
		}
		const SIZE_T sz = ImageSize(self);
		if(sz)
			Enqueue(self, sz, name);
	}
	PfRegister reg = nt ? (PfRegister)(void*)GetProcAddress(nt, "LdrRegisterDllNotification") : nullptr;
	s.unregister = nt ? (PfUnregister)(void*)GetProcAddress(nt, "LdrUnregisterDllNotification") : nullptr;
	// register before the look-up below: a module loading in between is then seen by one of the two, and done[]'s
	// exchange keeps it once
	if(!reg || reg(0, &OnDll, nullptr, &s.cookie) != 0)
	{
		s.cookie = nullptr;
		Log("LOUD: prefetch: no DLL load notification: only the modules loaded now are prefetched (ticket 0922)");
	}
	for(int i = 0; i < s.nameCount; ++i)
	{
		wchar_t w[64];
		MultiByteToWideChar(CP_ACP, 0, s.names[i], -1, w, 64);
		HMODULE m = GetModuleHandleW(w);
		if(m && !s.done[i].exchange(true))
			Enqueue(m, ImageSize(m), s.names[i]);
	}
	HANDLE h = CreateThread(nullptr, 64 * 1024, &ThreadMain, nullptr, 0, nullptr);
	if(!h)
	{
		why = "prefetch thread not started (error " + std::to_string(GetLastError()) + ")";
		if(s.cookie && s.unregister)
			s.unregister(s.cookie);
		s.cookie = nullptr;
		return false;
	}
	CloseHandle(h);
	why = "a low-priority thread reads the program's own image now and " + std::to_string(s.nameCount) +
	      " DLLs as they load in one PrefetchVirtualMemory call each (ticket 0922)";
	return true;
}

bool SrvPrefetchWaitIdle(unsigned long ms)
{
	State& s = S();
	return s.idle && WaitForSingleObject(s.idle, ms) == WAIT_OBJECT_0;
}

std::string SrvPrefetchSummary()
{
	State& s = S();
	std::lock_guard<std::mutex> lk(s.mu);
	return s.summary.empty() ? std::string("prefetch: nothing read") : "prefetch: " + s.summary;
}
