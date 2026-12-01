// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Case mapping for the `upper` and `lower` transforms (SPEC 10.4) and the date and time helpers (SPEC 13).
#include "loc_internal.h"

namespace Localization
{
namespace Impl
{
namespace
{
std::wstring Widen(const std::string& text)
{
	std::wstring out;
	if (text.empty())
		return out;
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), NULL, 0);
	if (n <= 0)
		return out;
	out.resize((size_t)n);
	MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], n);
	return out;
}

std::string Narrow(const std::wstring& text)
{
	std::string out;
	if (text.empty())
		return out;
	const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), NULL, 0, NULL, NULL);
	if (n <= 0)
		return out;
	out.resize((size_t)n);
	WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], n, NULL, NULL);
	return out;
}

// The locale name of a language type: '_' replaced by '-'; "" (invariant) when that is no valid locale name.
std::wstring LocaleName(const std::string& type)
{
	std::wstring name;
	for (size_t i = 0; i < type.size(); ++i)
		name += (wchar_t)(type[i] == '_' ? L'-' : (wchar_t)(unsigned char)type[i]);
	if (name.empty() || !IsValidLocaleName(name.c_str()))
		return std::wstring();
	return name;
}

String DateTimeString(SYSTEMTIME& utc, const char* dateFormat, const char* timeFormat, bool withDate, bool withTime)
{
	SYSTEMTIME local;
	if (!SystemTimeToTzSpecificLocalTime(NULL, &utc, &local))
		local = utc;
	std::string out;
	char buf[256];
	if (withDate)
	{
		if (GetDateFormatA(LOCALE_USER_DEFAULT, dateFormat ? 0 : DATE_SHORTDATE, &local, dateFormat, buf, sizeof(buf)) > 0)
			out += buf;
	}
	if (withTime)
	{
		if (GetTimeFormatA(LOCALE_USER_DEFAULT, 0, &local, timeFormat, buf, sizeof(buf)) > 0)
		{
			if (!out.empty())
				out += " ";
			out += buf;
		}
	}
	return String(out.c_str());
}
}  // namespace

std::string MapCase(const std::string& text, bool upper)
{
	const std::wstring wide = Widen(text);
	if (wide.empty())
		return text.empty() ? std::string() : text;
	const std::wstring locale = LocaleName(CurrentLanguageType());
	const DWORD flags = (upper ? LCMAP_UPPERCASE : LCMAP_LOWERCASE) | LCMAP_LINGUISTIC_CASING;
	const int n = LCMapStringEx(locale.c_str(), flags, wide.data(), (int)wide.size(), NULL, 0, NULL, NULL, 0);
	if (n <= 0)
		return text;
	std::wstring mapped((size_t)n, L'\0');
	LCMapStringEx(locale.c_str(), flags, wide.data(), (int)wide.size(), &mapped[0], n, NULL, NULL, 0);
	return Narrow(mapped);
}
}  // namespace Impl

String ConvertUTCDatetoLocalTZDate(SYSTEMTIME& stUniversalTime, const char* szDTFormat)
{
	return Impl::DateTimeString(stUniversalTime, szDTFormat, NULL, true, false);
}

String ConvertUTCTimetoLocalTZTime(SYSTEMTIME& stUniversalTime, const char* szTimeFormat)
{
	return Impl::DateTimeString(stUniversalTime, NULL, szTimeFormat, false, true);
}

String ConvertUTCDateTimetoLocalTZDateTime(SYSTEMTIME& stUniversalTime, const char* szDateFormat,
                                           const char* szTimeFormat)
{
	return Impl::DateTimeString(stUniversalTime, szDateFormat, szTimeFormat, true, true);
}
}  // namespace Localization
