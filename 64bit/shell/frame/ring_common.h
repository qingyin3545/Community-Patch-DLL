// ring_common.h - helpers shared by the ring sink (x64, server) and the ring source (x86, composite) of the frame
// hand-over (issue 3302, epic 3300; contract shell/common/vp_frame.h). Header-only, no globals, no dependency on the
// server's or the composite's code. Both sides compile it as C++14.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "vp_frame.h"

namespace vpframe {
namespace ring {

// Log sink the owner installs (the server's log, the composite's log, a stand-in's file). nullptr = silent.
typedef void (*LogFn)(void* user, const char* line);

struct Logger
{
	LogFn fn = nullptr;
	void* user = nullptr;
	void operator()(const char* fmt, ...) const
	{
		if (!fn) return;
		char b[512];
		va_list a; va_start(a, fmt); _vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, a); va_end(a);
		fn(user, b);
	}
};

// Wine (and so Proton) exports wine_get_version from its ntdll; Windows never does.
inline bool UnderWine()
{
	HMODULE nt = GetModuleHandleW(L"ntdll.dll");
	return nt && GetProcAddress(nt, "wine_get_version") != nullptr;
}

inline int64_t Qpc() { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart; }
inline int64_t QpcFreq() { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }

// "<base><suffix>" into out; false when it does not fit.
inline bool Name(wchar_t* out, size_t n, const wchar_t* base, const wchar_t* suffix)
{
	return base && *base && _snwprintf_s(out, n, _TRUNCATE, L"%ls%ls", base, suffix) > 0;
}

inline bool TexName(wchar_t* out, size_t n, const wchar_t* base, uint32_t pid, uint32_t gen, uint32_t slot, wchar_t kind)
{
	return base && *base && _snwprintf_s(out, n, _TRUNCATE, VPFRAME_RING_TEX_FMT, base, pid, gen, slot, kind) > 0;
}

// The section <base>.Frame, created or opened (both sides may come first). A fresh mapping is zero-filled.
inline void* MapSection(const wchar_t* base, HANDLE& mapping)
{
	wchar_t n[256];
	mapping = nullptr;
	if (!Name(n, 256, base, VPFRAME_SECTION_SUFFIX)) return nullptr;
	mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, VPFRAME_SECTION_BYTES, n);
	if (!mapping) return nullptr;
	void* p = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, VPFRAME_SECTION_BYTES);
	if (!p) { CloseHandle(mapping); mapping = nullptr; }
	return p;
}

inline HANDLE OpenEvent_(const wchar_t* base, const wchar_t* suffix)
{
	wchar_t n[256];
	if (!Name(n, 256, base, suffix)) return nullptr;
	return CreateEventW(nullptr, FALSE, FALSE, n);   // auto-reset, created or opened (vp_frame.h)
}

// A consistent copy of a slot record (the server's per-slot seqlock). False when the server was writing it.
inline bool ReadSlot(const VPFrameSlot* s, VPFrameSlot& out, uint32_t& seqOut)
{
	for (int tries = 0; tries < 4; ++tries)
	{
		uint32_t a = s->seq;
		MemoryBarrier();
		if (a & 1) continue;
		memcpy(&out, (const void*)s, sizeof(out));
		MemoryBarrier();
		if (s->seq == a) { seqOut = a; return true; }
	}
	return false;
}

// A consistent copy of the ring block's seqlocked part, plus its seq. False when the server was writing it.
inline bool ReadRing(const VPFrameRing* r, VPFrameRing& out, uint32_t& seqOut)
{
	for (int tries = 0; tries < 4; ++tries)
	{
		uint32_t a = r->seq;
		MemoryBarrier();
		if (a & 1) continue;
		memcpy(&out, (const void*)r, sizeof(out));
		MemoryBarrier();
		if (r->seq == a) { seqOut = a; return true; }
	}
	return false;
}

template <class T> inline void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

// Ticket 0875: VPFrameSyncWhy (vp_frame.h) as the failing step, for the LOUD lines and the reports. "" for NONE.
inline const char* SyncWhyText(uint32_t why)
{
	switch (why)
	{
	case VPSYNCW_NONE: return "";
	case VPSYNCW_CONFIG: return "CPU sync configured (ring_sync=cpu or render_sync=cpu)";
	case VPSYNCW_EXE_NO_CTX4: return "the EXE's device has no ID3D11Device5/ID3D11DeviceContext4";
	case VPSYNCW_EXE_WINE: return "the EXE runs under Wine/Proton, which cannot open a fence shared by another process";
	case VPSYNCW_EXE_OPEN_FENCE: return "the EXE's OpenSharedFence refused the server's fence";
	case VPSYNCW_SRV_NO_CTX4: return "the server's device has no ID3D11Device5/ID3D11DeviceContext4";
	case VPSYNCW_SRV_CREATE_FENCE: return "the server's CreateFence(D3D11_FENCE_FLAG_SHARED) refused";
	case VPSYNCW_SRV_SHARED_HANDLE: return "the server's ID3D11Fence::CreateSharedHandle refused";
	case VPSYNCW_SRV_DUPLICATE: return "the server could not duplicate the fence handle into the EXE (OpenProcess/DuplicateHandle)";
	case VPSYNCW_SRV_NO_EXE_PID: return "the request named no EXE process for the fence handle";
	default: return "an unknown reason";
	}
}

// The same as one token (the k=v lines: "pacing totals:" ring_sync_why=, perf/pacing/pacing_report.py).
inline const char* SyncWhyToken(uint32_t why)
{
	static const char* const k[VPSYNCW_COUNT] = { "none", "config", "exe_no_ctx4", "exe_wine", "exe_open_fence", "srv_no_ctx4",
		"srv_create_fence", "srv_shared_handle", "srv_duplicate", "srv_no_exe_pid" };
	return why < VPSYNCW_COUNT ? k[why] : "unknown";
}

// A fallback: the fence was wanted, CPU sync is in force (each costs about 2.8 ms a frame on NVIDIA, research/08
// frame-rate-phase2.md 4.1 item 3). VPSYNCW_CONFIG is a choice, not a fallback.
inline bool SyncWhyIsFallback(uint32_t why) { return why >= VPSYNCW_EXE_NO_CTX4; }

// "code" kind of a reason's value: the server's DuplicateHandle step carries GetLastError, the rest an HRESULT.
inline const char* SyncWhyCodeName(uint32_t why) { return why == VPSYNCW_SRV_DUPLICATE ? "error" : "hr"; }

}  // namespace ring
}  // namespace vpframe
