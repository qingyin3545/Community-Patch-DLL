// vp_adapters.h - ticket 0942 (fork issue #14's hybrid-graphics case, 0940/0941): the DXGI adapters of this machine and
// the adapter each of the two processes renders on, for the [system] section of the three reports. Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: on a hybrid-graphics laptop the EXE drew on the integrated GPU and the server on the discrete one; every shared
// texture open failed 0x80070057 (research/05-graphics-composition/hooks-overlays-and-ceg.md section 8). The reports named
// the displays (EnumDisplayDevices) but not the DXGI adapters, nor which adapter each process used, so the next such
// report could not show the cause directly. Callers:
//   proxy/src/proxy_report.cpp     the error report (in the EXE)
//   proxy/helper/vp64helper.cpp    the diagnostic report (`vp64helper report`, after the game)
//   server/src/remote/srv_exe_crash.cpp  the server's report (server-report.txt, in server.exe)
//
// What a process renders on comes from the logs every report already reads, so each report names both processes:
//   the EXE's composite device: shell_composite.log, the compositor's line "host adapter '<name>' LUID <16 hex>"
//                               (shell/composite/shell_composite.cpp, at the device's adoption);
//   the server's device:        server.log of the run folder, the render host's line "using adapter '<name>' LUID
//                               <16 hex> (...)" (server/src/render/srv_render_host.cpp PickAdapter; written again after
//                               a follow of the composite's adapter or a re-created device: the last one counts).
// The LUID is printed as the logs print it: (HighPart << 32 | LowPart) in 16 upper-case hex digits.
//
// Privacy (D119/D122, reports go to public issues): adapter names, LUIDs, memory sizes and output device names
// (\\.\DISPLAYn) only. No vendor or device id, no serial, no path.
//
// Header only, included by relative path (no builder's include path changes). C++ of the helper's and the proxy's
// toolchain: VC9's headers and the Windows SDK v6.0A's dxgi.h (DXGI 1.0 types only: DXGI_ADAPTER_DESC, not ..._DESC1),
// no C++11 library. dxgi.dll and user32.dll by name: no import changes (the helper's imports stay kernel32, user32, gdi32,
// shell32). Not for DllMain (CreateDXGIFactory loads modules).
#pragma once

#include <windows.h>
#include <dxgi.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace VpAdapters
{
typedef unsigned __int64 Luid64;

struct Adapter
{
	std::string name;                  // DXGI_ADAPTER_DESC::Description, UTF-8
	Luid64 luid;                       // HighPart << 32 | LowPart
	unsigned __int64 dedicatedVideo;   // bytes
	std::vector<std::string> outputs;  // "\\.\DISPLAY1 (display 0, on the desktop)"
	Adapter() : luid(0), dedicatedVideo(0) {}
};

struct List
{
	bool ok;          // the factory was made (zero adapters is still ok)
	bool bits32;      // read by a 32-bit process: DXGI caps DedicatedVideoMemory (SIZE_T) at 3072 MB [L, 2026-11-29: an
	                  // RTX 4080's 16048 MB read as 3072 MB by the 32-bit build, as 16048 MB by the 64-bit one]
	std::string why;  // when !ok: what failed
	std::vector<Adapter> adapters;
	List() : ok(false), bits32(sizeof(void*) == 4) {}
};

static const unsigned __int64 kCap32 = 3072ull << 20;   // the cap a 32-bit process sees

// What a log says a process renders on.
struct Use
{
	bool found;
	std::string name;  // as the log wrote it
	Luid64 luid;
	std::string why;   // when !found: why not
	Use() : found(false), luid(0) {}
};

// The log lines (see the top of this file) and where they come from.
static const char kCompositeMarker[] = "host adapter '";
static const char kServerMarker[] = "using adapter '";

inline std::string Fmt(const char* fmt, ...)
{
	char b[1024];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap);
	va_end(ap);
	return b;
}

inline std::string Utf8(const wchar_t* w)
{
	if (!w || !*w) return std::string();
	char b[512];
	const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, (int)sizeof(b), NULL, NULL);
	if (n <= 0) return "?";
	b[sizeof(b) - 1] = 0;
	return b;
}

// "0000000000012A3F": the logs' form. Pure.
inline std::string LuidText(Luid64 l)
{
	return Fmt("%08lX%08lX", (unsigned long)(l >> 32), (unsigned long)(l & 0xFFFFFFFFu));
}

// ---- the enumeration -------------------------------------------------------------------------------------------------
typedef HRESULT(WINAPI* CreateFactoryFn)(REFIID, void**);
typedef BOOL(WINAPI* EnumDisplayDevicesFn)(LPCSTR, DWORD, PDISPLAY_DEVICEA, DWORD);

// IDXGIFactory1 {770aae78-f26f-4dba-a829-253c83d1b387}: v6.0A's dxgi.h has no DXGI 1.1. Only IDXGIFactory's own methods
// (its first slots, the same in IDXGIFactory1) are called on it.
static const GUID kIidFactory1 = {0x770aae78, 0xf26f, 0x4dba, {0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87}};
// IDXGIFactory {7b7166ec-21c7-44ae-b21a-c9ae321ae369}
static const GUID kIidFactory = {0x7b7166ec, 0x21c7, 0x44ae, {0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a, 0xe3, 0x69}};

// The display index of an output device name: the index i of EnumDisplayDevicesA(NULL, i) whose DeviceName it is, as the
// reports' "display <i>" lines count; -1 when not found.
inline int DisplayIndex(EnumDisplayDevicesFn enumDd, const std::string& device)
{
	if (!enumDd) return -1;
	for (DWORD i = 0; i < 32; ++i)
	{
		DISPLAY_DEVICEA dd;
		memset(&dd, 0, sizeof(dd));
		dd.cb = sizeof(dd);
		if (!enumDd(NULL, i, &dd, 0)) break;
		if (_stricmp(dd.DeviceName, device.c_str()) == 0) return (int)i;
	}
	return -1;
}

// The adapters as DXGI lists them now. create: the factory function (a test's fake); NULL = dxgi.dll by name,
// CreateDXGIFactory1, else CreateDXGIFactory.
inline List Enumerate(CreateFactoryFn create = NULL, const GUID* iid = NULL)
{
	List out;
	if (!create)
	{
		HMODULE dx = GetModuleHandleW(L"dxgi.dll");
		if (!dx) dx = LoadLibraryW(L"dxgi.dll");
		if (!dx)
		{
			out.why = Fmt("dxgi.dll could not be loaded (error %lu)", GetLastError());
			return out;
		}
		create = (CreateFactoryFn)(void*)GetProcAddress(dx, "CreateDXGIFactory1");
		iid = &kIidFactory1;
		if (!create)
		{
			create = (CreateFactoryFn)(void*)GetProcAddress(dx, "CreateDXGIFactory");
			iid = &kIidFactory;
		}
		if (!create)
		{
			out.why = "dxgi.dll has no CreateDXGIFactory";
			return out;
		}
	}
	if (!iid) iid = &kIidFactory1;
	IDXGIFactory* f = NULL;
	const HRESULT hr = create(*iid, (void**)&f);
	if (FAILED(hr) || !f)
	{
		out.why = Fmt("CreateDXGIFactory failed 0x%08lX", (unsigned long)hr);
		return out;
	}
	out.ok = true;
	HMODULE u = GetModuleHandleW(L"user32.dll");
	if (!u) u = LoadLibraryW(L"user32.dll");
	EnumDisplayDevicesFn enumDd = u ? (EnumDisplayDevicesFn)(void*)GetProcAddress(u, "EnumDisplayDevicesA") : NULL;
	for (UINT i = 0; i < 16; ++i)
	{
		IDXGIAdapter* a = NULL;
		const HRESULT ha = f->EnumAdapters(i, &a);
		if (ha == DXGI_ERROR_NOT_FOUND) break;
		Adapter ad;
		DXGI_ADAPTER_DESC d;
		memset(&d, 0, sizeof(d));
		const HRESULT hd = FAILED(ha) || !a ? (FAILED(ha) ? ha : E_POINTER) : a->GetDesc(&d);
		if (FAILED(hd))
		{
			ad.name = Fmt("(not readable: 0x%08lX)", (unsigned long)hd);
			out.adapters.push_back(ad);
			if (a) a->Release();
			if (FAILED(ha)) break;
			continue;
		}
		d.Description[127] = 0;
		ad.name = Utf8(d.Description);
		ad.luid = ((Luid64)(unsigned long)d.AdapterLuid.HighPart << 32) | d.AdapterLuid.LowPart;
		ad.dedicatedVideo = d.DedicatedVideoMemory;
		for (UINT j = 0; j < 16; ++j)
		{
			IDXGIOutput* o = NULL;
			if (FAILED(a->EnumOutputs(j, &o)) || !o) break;   // DXGI_ERROR_NOT_FOUND ends the list
			DXGI_OUTPUT_DESC od;
			memset(&od, 0, sizeof(od));
			if (SUCCEEDED(o->GetDesc(&od)))
			{
				od.DeviceName[31] = 0;
				const std::string dev = Utf8(od.DeviceName);
				const int di = DisplayIndex(enumDd, dev);
				ad.outputs.push_back(dev + " (" + (di >= 0 ? Fmt("display %d, ", di) : std::string()) +
				                     (od.AttachedToDesktop ? "on the desktop" : "not on the desktop") + ")");
			}
			o->Release();
		}
		a->Release();
		out.adapters.push_back(ad);
	}
	f->Release();
	return out;
}

// ---- the logs ----------------------------------------------------------------------------------------------------------
// The last line of `text` with `marker` ("... <marker><name>' LUID <16 hex>..."): found, name, LUID. Pure.
inline Use FindInText(const std::string& text, const char* marker)
{
	Use u;
	const size_t ml = strlen(marker);
	for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + ml))
	{
		const size_t nameAt = at + ml;
		const size_t eol = text.find('\n', nameAt);
		const size_t end = eol == std::string::npos ? text.size() : eol;
		const size_t q = text.find("' LUID ", nameAt);
		if (q == std::string::npos || q > end) continue;
		Luid64 l = 0;
		size_t k = q + 7, digits = 0;
		for (; k < end && digits < 16; ++k, ++digits)
		{
			const char c = text[k];
			const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
			if (v < 0) break;
			l = (l << 4) | (Luid64)v;
		}
		if (digits == 0) continue;
		u.found = true;
		u.name = text.substr(nameAt, q - nameAt);
		if (!u.name.empty() && u.name[u.name.size() - 1] == '\r') u.name.erase(u.name.size() - 1);
		u.luid = l;
	}
	if (!u.found) u.why = std::string("no \"") + marker + "...' LUID\" line in it";
	return u;
}

// The same over a file, read in pieces (a log of any size, constant memory; shared with its writer). At most `cap` bytes
// are read. The last whole line with the marker wins.
inline Use FindInFile(const std::wstring& path, const char* marker, unsigned __int64 cap = 512ull << 20)
{
	Use u;
	if (path.empty()) return u;   // no file: why stays empty (the caller's source text says why)
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		u.why = Fmt("cannot be read (error %lu)", GetLastError());
		return u;
	}
	std::string carry;  // the unfinished last line of the piece before
	std::vector<char> buf(64 * 1024);
	unsigned __int64 total = 0;
	bool capped = false;
	for (;;)
	{
		DWORD got = 0;
		if (!ReadFile(h, &buf[0], (DWORD)buf.size(), &got, NULL) || got == 0) break;
		total += got;
		std::string piece = carry;
		piece.append(&buf[0], got);
		const size_t lastNl = piece.rfind('\n');
		if (lastNl == std::string::npos)
		{
			carry.swap(piece);
			if (carry.size() > 64 * 1024) carry.erase(0, carry.size() - 4096);   // a line that long is not ours
		}
		else
		{
			carry = piece.substr(lastNl + 1);
			piece.erase(lastNl + 1);
			if (piece.find(marker) != std::string::npos)
			{
				const Use p = FindInText(piece, marker);
				if (p.found) u = p;
			}
		}
		if (total >= cap)
		{
			capped = true;
			break;
		}
	}
	CloseHandle(h);
	if (!carry.empty() && carry.find(marker) != std::string::npos)
	{
		const Use p = FindInText(carry, marker);
		if (p.found) u = p;
	}
	if (!u.found)
		u.why = std::string("no \"") + marker + "...' LUID\" line in it" +
		        (capped ? Fmt(" (only its first %lu MB read)", (unsigned long)(cap >> 20)) : std::string());
	return u;
}

// ---- the lines ---------------------------------------------------------------------------------------------------------
// "dxgi adapters: <n> (...)" and one "dxgi adapter <i>: ..." line each. Pure.
inline std::string ListLines(const List& l)
{
	if (!l.ok) return "dxgi adapters: not readable (" + l.why + ")\n";
	std::string s = Fmt("dxgi adapters: %u (as DXGI lists them when this report was made; a LUID is new at each start of "
	                    "Windows)\n", (unsigned)l.adapters.size());
	for (size_t i = 0; i < l.adapters.size(); ++i)
	{
		const Adapter& a = l.adapters[i];
		std::string outs;
		for (size_t j = 0; j < a.outputs.size(); ++j) outs += (j ? ", " : "") + a.outputs[j];
		const bool capped = l.bits32 && a.dedicatedVideo >= kCap32;
		s += Fmt("dxgi adapter %u: ", (unsigned)i) + a.name + "; LUID " + LuidText(a.luid) +
		     Fmt("; dedicated video memory %lu MB", (unsigned long)(a.dedicatedVideo >> 20)) +
		     (capped ? " or more (the most a 32-bit process is told)" : "") + "; display outputs: " + (outs.empty() ? std::string("none") : outs) + "\n";
	}
	return s;
}

// The index in `l` of the adapter with LUID `luid`, or -1. Pure.
inline int IndexOf(const List& l, Luid64 luid)
{
	for (size_t i = 0; i < l.adapters.size(); ++i)
		if (l.adapters[i].luid == luid) return (int)i;
	return -1;
}

// "renders on, <who>: dxgi adapter <i>, <name>, LUID <hex> (from <source>)". Pure.
inline std::string UseLine(const char* who, const char* source, const Use& u, const List& l)
{
	std::string s = std::string("renders on, ") + who + ": ";
	if (!u.found) return s + "not known (" + source + (u.why.empty() ? std::string() : ": " + u.why) + ")\n";
	const int i = l.ok ? IndexOf(l, u.luid) : -1;
	if (i >= 0) return s + Fmt("dxgi adapter %d, ", i) + u.name + ", LUID " + LuidText(u.luid) + " (from " + source + ")\n";
	return s + u.name + ", LUID " + LuidText(u.luid) + " (from " + source +
	       "; not among the adapters above: Windows has started again since that log, or the adapter is gone)\n";
}

// The comparison of the two. Pure.
inline std::string VerdictLine(const Use& exe, const Use& srv)
{
	if (!exe.found || !srv.found) return "rendering adapters: not compared (not both known)\n";
	if (exe.luid == srv.luid) return "rendering adapters: the EXE and the server draw on the same adapter\n";
	return "rendering adapters: DIFFERENT: the EXE draws on " + exe.name + " (LUID " + LuidText(exe.luid) +
	       "), the server on " + srv.name + " (LUID " + LuidText(srv.luid) +
	       "); shared textures cannot cross adapters (the world stays grey or the game ends, render-fog), unless the server "
	       "follows the EXE's adapter\n";
}

// The whole block for a [system] section: the list, the two processes, the comparison. compositeLog / serverLog: the
// files to read; "" = none known to this report, and noComposite / noServer then stand in the line as the reason.
inline std::string Lines(const List& l, const std::wstring& compositeLog, const std::wstring& serverLog,
                         const char* noComposite = "no shell_composite.log known to this report",
                         const char* noServer = "no run folder, so no server.log")
{
	const Use exe = FindInFile(compositeLog, kCompositeMarker);
	const Use srv = FindInFile(serverLog, kServerMarker);
	return ListLines(l) +
	       UseLine("the EXE (its composite device)",
	               compositeLog.empty() ? noComposite : "shell_composite.log's \"host adapter\" line", exe, l) +
	       UseLine("the server (its device)", serverLog.empty() ? noServer : "server.log's \"using adapter\" line", srv, l) +
	       VerdictLine(exe, srv);
}

inline std::string Lines(const std::wstring& compositeLog, const std::wstring& serverLog,
                         const char* noComposite = "no shell_composite.log known to this report",
                         const char* noServer = "no run folder, so no server.log")
{
	return Lines(Enumerate(), compositeLog, serverLog, noComposite, noServer);
}
}  // namespace VpAdapters
