// vp_build_origin.h - ticket 0953 (D338): where the pack's x64 DLL was built, as the pack's manifest.json says, in one
// line for the reports: "DLL build: official" or "DLL build: local (<origin>)". Hand-written.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Why: collaborators may build the x64 DLL themselves (with the release's .profdata) and lay it into an installed pack
// (BUILDING.md, "Local builds of the x64 DLL"). Such a pack marks itself in manifest.json with an optional string
// built.origin, e.g. "local: <who> <version>". A report from that install must say so, or a fault of the local build is
// read as one of the release. tools/release/pack.py never writes built.origin: a pack without it is the release's own.
// The callers:
//   proxy/src/proxy_pack.cpp             ParseManifest reads built.origin with its own JSON reader (Manifest::origin) and
//                                        the boot's pack line names it (Text below)
//   proxy/src/proxy_report.cpp           the error report's [system] (the EXE's process): the manifest copy it attaches
//   proxy/helper/vp64helper.cpp          the diagnostic report's [system]: <x64 dir>\manifest.json
//   server/src/remote/srv_exe_crash.cpp  the server's exe-crash and dll-fatal reports' [system]: manifest.json beside
//                                        server.exe
//
// Header only, included by relative path (no builder's include path changes). C++ of the helper's and the proxy's
// toolchain: VC9's headers, no C++11 library. kernel32 only. The origin is the collaborator's own text: one line (control
// characters become spaces), at most kMaxOrigin bytes (cut at a UTF-8 character's start, then "..."). The reports scrub
// every line as before (the profile folder, user and computer names).
#pragma once

#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <string>

namespace VpBuildOrigin
{
const size_t kMaxOrigin = 120;
const size_t kMaxManifest = 64 * 1024;  // as proxy_pack.cpp: a larger manifest.json is refused by the boot too

enum State
{
	kOfficial = 0,  // manifest read, no built.origin (or an empty one)
	kLocal,         // built.origin is a non-empty string
	kNotString,     // built.origin is there but is not a string
	kNotJson,       // manifest.json is not a JSON object (the boot refuses such a pack)
	kNotRead        // no manifest.json, or it could not be read
};

namespace detail
{
// A small JSON scanner, enough to find "built": {"origin": ...} at the top level of the manifest. First key wins (the
// boot's reader refuses duplicate keys, so a manifest that passes the boot has one of each).
class Scan
{
public:
	Scan(const std::string& s) : m_s(s), m_i(0) {}
	// 1 found a string (*out = its UTF-8 text), 2 found but not a string, 0 not there, -1 not a JSON object
	int Find(std::string* out)
	{
		Ws();
		if (m_i >= m_s.size() || m_s[m_i] != '{') return -1;
		int found = 0;
		++m_i;
		Ws();
		if (Peek('}')) return End(found);
		for (;;)
		{
			std::string key;
			Ws();
			if (!String(&key)) return -1;
			Ws();
			if (!Peek(':')) return -1;
			Ws();
			if (key == "built" && found == 0 && m_i < m_s.size() && m_s[m_i] == '{')
			{
				int r = Built(out);
				if (r < 0) return -1;
				found = r;
			}
			else if (!Skip(0))
				return -1;
			Ws();
			if (Peek(',')) continue;
			if (Peek('}')) return End(found);
			return -1;
		}
	}

private:
	const std::string& m_s;
	size_t m_i;

	int End(int found)
	{
		Ws();
		return m_i == m_s.size() ? found : -1;
	}
	void Ws()
	{
		while (m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\r' || m_s[m_i] == '\n')) ++m_i;
	}
	bool Peek(char c)
	{
		if (m_i < m_s.size() && m_s[m_i] == c)
		{
			++m_i;
			return true;
		}
		return false;
	}
	static void Utf8(unsigned cp, std::string* out)
	{
		if (cp < 0x80)
			*out += (char)cp;
		else if (cp < 0x800)
		{
			*out += (char)(0xC0 | (cp >> 6));
			*out += (char)(0x80 | (cp & 0x3F));
		}
		else if (cp < 0x10000)
		{
			*out += (char)(0xE0 | (cp >> 12));
			*out += (char)(0x80 | ((cp >> 6) & 0x3F));
			*out += (char)(0x80 | (cp & 0x3F));
		}
		else
		{
			*out += (char)(0xF0 | (cp >> 18));
			*out += (char)(0x80 | ((cp >> 12) & 0x3F));
			*out += (char)(0x80 | ((cp >> 6) & 0x3F));
			*out += (char)(0x80 | (cp & 0x3F));
		}
	}
	bool Hex4(unsigned* v)
	{
		if (m_i + 4 > m_s.size()) return false;
		unsigned r = 0;
		for (int k = 0; k < 4; ++k)
		{
			const char c = m_s[m_i++];
			r <<= 4;
			if (c >= '0' && c <= '9')
				r |= (unsigned)(c - '0');
			else if (c >= 'a' && c <= 'f')
				r |= (unsigned)(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F')
				r |= (unsigned)(c - 'A' + 10);
			else
				return false;
		}
		*v = r;
		return true;
	}
	// a JSON string at m_i; out may be NULL (skip)
	bool String(std::string* out)
	{
		if (!Peek('"')) return false;
		while (m_i < m_s.size())
		{
			const char c = m_s[m_i++];
			if (c == '"') return true;
			if ((unsigned char)c < 0x20) return false;
			if (c != '\\')
			{
				if (out) *out += c;
				continue;
			}
			if (m_i >= m_s.size()) return false;
			const char e = m_s[m_i++];
			unsigned cp = 0;
			switch (e)
			{
			case '"': cp = '"'; break;
			case '\\': cp = '\\'; break;
			case '/': cp = '/'; break;
			case 'b': cp = 8; break;
			case 'f': cp = 12; break;
			case 'n': cp = 10; break;
			case 'r': cp = 13; break;
			case 't': cp = 9; break;
			case 'u':
				if (!Hex4(&cp)) return false;
				if (cp >= 0xD800 && cp < 0xDC00 && m_i + 6 <= m_s.size() && m_s[m_i] == '\\' && m_s[m_i + 1] == 'u')
				{
					const size_t keep = m_i;
					unsigned lo = 0;
					m_i += 2;
					if (Hex4(&lo) && lo >= 0xDC00 && lo < 0xE000)
						cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					else
						m_i = keep;
				}
				if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;  // a lone surrogate
				break;
			default: return false;
			}
			if (out) Utf8(cp, out);
		}
		return false;
	}
	// any JSON value at m_i
	bool Skip(int depth)
	{
		if (depth > 32 || m_i >= m_s.size()) return false;
		const char c = m_s[m_i];
		if (c == '"') return String(NULL);
		if (c == '{' || c == '[')
		{
			const char close = c == '{' ? '}' : ']';
			++m_i;
			Ws();
			if (Peek(close)) return true;
			for (;;)
			{
				Ws();
				if (c == '{')
				{
					if (!String(NULL)) return false;
					Ws();
					if (!Peek(':')) return false;
					Ws();
				}
				if (!Skip(depth + 1)) return false;
				Ws();
				if (Peek(',')) continue;
				return Peek(close);
			}
		}
		// a number, true, false, null: the run of their characters
		const size_t b = m_i;
		while (m_i < m_s.size() && (isalnum((unsigned char)m_s[m_i]) || m_s[m_i] == '-' || m_s[m_i] == '+' ||
		                            m_s[m_i] == '.'))
			++m_i;
		if (m_i == b) return false;
		const std::string w = m_s.substr(b, m_i - b);
		if (w == "true" || w == "false" || w == "null") return true;
		return w[0] == '-' || (w[0] >= '0' && w[0] <= '9');
	}
	// the object of "built" at m_i: 1 origin a string, 2 origin not a string, 0 none, -1 malformed
	int Built(std::string* out)
	{
		int found = 0;
		++m_i;  // '{'
		Ws();
		if (Peek('}')) return 0;
		for (;;)
		{
			std::string key;
			Ws();
			if (!String(&key)) return -1;
			Ws();
			if (!Peek(':')) return -1;
			Ws();
			if (key == "origin" && found == 0)
			{
				if (m_i < m_s.size() && m_s[m_i] == '"')
				{
					std::string v;
					if (!String(&v)) return -1;
					if (out) *out = v;
					found = 1;
				}
				else
				{
					if (!Skip(1)) return -1;
					found = 2;
				}
			}
			else if (!Skip(1))
				return -1;
			Ws();
			if (Peek(',')) continue;
			if (Peek('}')) return found;
			return -1;
		}
	}
};
}  // namespace detail

// The origin as a report shows it: one line, control characters (and DEL) as spaces, leading and trailing spaces
// dropped, at most kMaxOrigin bytes (cut before a UTF-8 continuation byte, then "...").
inline std::string Clean(const std::string& raw)
{
	std::string s;
	for (size_t i = 0; i < raw.size(); ++i)
	{
		const unsigned char c = (unsigned char)raw[i];
		s += (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
	}
	size_t b = 0, e = s.size();
	while (b < e && s[b] == ' ') ++b;
	while (e > b && s[e - 1] == ' ') --e;
	s = s.substr(b, e - b);
	if (s.size() > kMaxOrigin)
	{
		size_t n = kMaxOrigin;
		while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) --n;
		s = s.substr(0, n) + "...";
	}
	return s;
}

// The state of a manifest's text and, for kLocal, the cleaned origin.
inline State FromText(const std::string& json, std::string* origin)
{
	std::string raw;
	detail::Scan sc(json);
	const int r = sc.Find(&raw);
	if (origin) origin->clear();
	if (r < 0) return kNotJson;
	if (r == 2) return kNotString;
	if (r == 0) return kOfficial;
	const std::string c = Clean(raw);
	if (c.empty()) return kOfficial;
	if (origin) *origin = c;
	return kLocal;
}

// The report line, with its line end. why: for kNotRead, what was missing (e.g. "no manifest.json beside server.exe").
inline std::string Line(State st, const std::string& origin, const std::string& why)
{
	switch (st)
	{
	case kOfficial: return "DLL build: official\n";
	case kLocal: return "DLL build: local (" + origin + ")\n";
	case kNotString: return "DLL build: not known (manifest.json's built.origin is not a string)\n";
	case kNotJson: return "DLL build: not known (manifest.json is not a JSON object)\n";
	default: return "DLL build: not known (" + (why.empty() ? std::string("no manifest.json read") : why) + ")\n";
	}
}

// The short form the boot's pack line carries: "official" or "local (<origin>)" (no line end).
inline std::string Text(const std::string& cleanedOrigin)
{
	return cleanedOrigin.empty() ? std::string("official") : "local (" + cleanedOrigin + ")";
}

// The report line for a manifest file (read whole, at most kMaxManifest bytes; any share mode, so a pack held open by
// the proxy is read too). The line names no path.
inline std::string FileLine(const std::wstring& path)
{
	if (path.empty()) return Line(kNotRead, std::string(), "no pack folder known, so no manifest.json read");
	HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
	{
		const DWORD e = GetLastError();
		char b[96];
		_snprintf_s(b, sizeof(b), _TRUNCATE, e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND
		                                         ? "no manifest.json in the pack folder"
		                                         : "manifest.json cannot be opened, error %lu",
		            (unsigned long)e);
		return Line(kNotRead, std::string(), b);
	}
	LARGE_INTEGER sz;
	std::string text;
	bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart <= (LONGLONG)kMaxManifest;
	if (ok && sz.QuadPart > 0)
	{
		text.resize((size_t)sz.QuadPart);
		DWORD got = 0;
		ok = ReadFile(h, &text[0], (DWORD)sz.QuadPart, &got, NULL) && got == (DWORD)sz.QuadPart;
	}
	CloseHandle(h);
	if (!ok) return Line(kNotRead, std::string(), "manifest.json cannot be read or is larger than 64 KiB");
	std::string origin;
	const State st = FromText(text, &origin);
	return Line(st, origin, std::string());
}
}  // namespace VpBuildOrigin
