// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Number formatting (SPEC 11): decimal patterns, the language symbols, spell-out, ordinals and Roman numerals.
#include "loc_internal.h"

#include <math.h>

namespace Localization
{
namespace Impl
{
const char* const kDefaultNumberPattern = "#,##0.###";

namespace
{
const char* const kNbsp = "\xC2\xA0";
const char* const kCurrencySign = "\xC2\xA4";  // U+00A4
const char* const kMinusSign = "\xE2\x88\x92";  // U+2212

// ---- decimal digits of a value (SPEC 11.1) ---------------------------------------------------------------------

// value = (negative ? -1 : 1) * 0.d1d2d3... * 10^point; no leading or trailing zeros in `digits`; zero has none.
struct Decimal
{
	Decimal() : negative(false), point(0), special(0) {}
	bool negative;
	std::string digits;
	int point;
	int special;  // 0 finite, 1 infinity, 2 not a number
};

void Trim(Decimal& d)
{
	size_t lead = 0;
	while (lead < d.digits.size() && d.digits[lead] == '0')
		++lead;
	if (lead)
	{
		d.digits.erase(0, lead);
		d.point -= (int)lead;
	}
	while (!d.digits.empty() && d.digits[d.digits.size() - 1] == '0')
		d.digits.erase(d.digits.size() - 1);
	if (d.digits.empty())
		d.point = 0;
}

Decimal FromInteger(long long v)
{
	Decimal d;
	d.negative = v < 0;
	const unsigned long long magnitude = d.negative ? 0ULL - (unsigned long long)v : (unsigned long long)v;
	char buf[32];
	sprintf_s(buf, "%llu", magnitude);
	d.digits = buf;
	d.point = (int)d.digits.size();
	Trim(d);
	if (d.digits.empty())
		d.point = 0;
	return d;
}

// A double reduced to 15 significant digits (as printed by %.14e, trailing zeros dropped).
Decimal FromDouble(double v)
{
	Decimal d;
	d.negative = signbit(v) != 0;
	if (isnan(v))
	{
		d.special = 2;
		d.negative = false;
		return d;
	}
	if (isinf(v))
	{
		d.special = 1;
		return d;
	}
	if (v == 0)
		return d;
	char buf[64];
	sprintf_s(buf, "%.14e", fabs(v));
	// d.dddddddddddddde+XX
	std::string mantissa;
	const char* p = buf;
	for (; *p && *p != 'e'; ++p)
	{
		if (*p >= '0' && *p <= '9')
			mantissa += *p;
	}
	const int exponent = *p == 'e' ? atoi(p + 1) : 0;
	d.digits = mantissa;
	d.point = exponent + 1;
	Trim(d);
	return d;
}

Decimal FromArgument(const ParameterArgument& a, int multiplier)
{
	switch (a.m_type)
	{
	case ParameterArgument::ARGTYPE_INT:
		return FromInteger((long long)a.m_value.i * multiplier);
	case ParameterArgument::ARGTYPE_INT64:
	{
		const long long v = a.m_value.i64;
		if (multiplier != 1 && (v > LLONG_MAX / multiplier || v < LLONG_MIN / multiplier))
			return FromDouble((double)v * multiplier);
		return FromInteger(v * multiplier);
	}
	case ParameterArgument::ARGTYPE_FLOAT:
		return FromDouble((double)a.m_value.f * multiplier);
	case ParameterArgument::ARGTYPE_DOUBLE:
		return FromDouble(a.m_value.d * multiplier);
	default:
		return Decimal();
	}
}

// Rounds half-even to `maxFrac` fraction digits.
void Round(Decimal& d, int maxFrac)
{
	if (d.special || d.digits.empty())
		return;
	const long long keep = (long long)d.point + maxFrac;  // digits kept
	if (keep >= (long long)d.digits.size())
		return;
	if (keep < 0)
	{
		d.digits.clear();
		d.point = 0;
		return;
	}
	const char dropped = d.digits[(size_t)keep];
	const bool restNonZero = (size_t)keep + 1 < d.digits.size();  // trailing zeros are trimmed
	const char lastKept = keep > 0 ? d.digits[(size_t)keep - 1] : '0';
	const bool up = dropped > '5' || (dropped == '5' && (restNonZero || ((lastKept - '0') % 2) == 1));
	d.digits.erase((size_t)keep);
	if (up)
	{
		int i = (int)d.digits.size() - 1;
		while (i >= 0 && d.digits[(size_t)i] == '9')
		{
			d.digits[(size_t)i] = '0';
			--i;
		}
		if (i >= 0)
			d.digits[(size_t)i] = (char)(d.digits[(size_t)i] + 1);
		else
		{
			d.digits.insert(d.digits.begin(), '1');
			d.point += 1;
		}
	}
	Trim(d);
}

std::string IntegerDigits(const Decimal& d)
{
	if (d.digits.empty() || d.point <= 0)
		return std::string();
	std::string s = d.digits.substr(0, std::min((size_t)d.point, d.digits.size()));
	if ((size_t)d.point > d.digits.size())
		s.append((size_t)d.point - d.digits.size(), '0');
	return s;
}

std::string FractionDigits(const Decimal& d)
{
	if (d.digits.empty())
		return std::string();
	if (d.point < 0)
		return std::string((size_t)(-d.point), '0') + d.digits;
	if ((size_t)d.point >= d.digits.size())
		return std::string();
	return d.digits.substr((size_t)d.point);
}

std::string Group(const std::string& digits, size_t size, const std::string& separator)
{
	if (size == 0 || digits.size() <= size)
		return digits;
	std::string out;
	const size_t first = digits.size() % size;
	for (size_t i = 0; i < digits.size(); ++i)
	{
		if (i > 0 && i >= first && (i - first) % size == 0)
			out += separator;
		out += digits[i];
	}
	return out;
}

// ---- language symbols (SPEC 11.3) ----------------------------------------------------------------------------------
struct Symbols
{
	std::string decimal;
	std::string group;
	std::string percentPattern;
	std::string currencyPattern;
	std::string currencySymbol;
};

Symbols CurrentSymbols()
{
	const std::string type = CurrentLanguageType();
	const std::string lang = type.substr(0, type.find('_'));
	Symbols s;
	if (lang == "en")
	{
		s.decimal = ".";
		s.group = ",";
		s.percentPattern = "#,##0%";
		s.currencyPattern = std::string(kCurrencySign) + "#,##0.00;(" + kCurrencySign + "#,##0.00)";
		s.currencySymbol = "$";
	}
	else if (lang == "de" || lang == "es" || lang == "it" || lang == "fr" || lang == "ru" || lang == "pl")
	{
		s.decimal = ",";
		s.group = (lang == "de" || lang == "es" || lang == "it") ? "." : kNbsp;
		s.percentPattern = std::string("#,##0") + kNbsp + "%";
		s.currencyPattern = std::string("#,##0.00") + kNbsp + kCurrencySign;
		s.currencySymbol = lang == "ru" ? "RUB" : (lang == "pl" ? "PLN" : "\xE2\x82\xAC");
	}
	else
	{
		s.decimal = ".";
		s.group = ",";
		s.percentPattern = "#,##0%";
		s.currencyPattern = std::string(kCurrencySign) + kNbsp + "#,##0.00";
		s.currencySymbol = kCurrencySign;
	}
	return s;
}

// ---- patterns (SPEC 11.2) --------------------------------------------------------------------------------------------
struct NumberPattern
{
	NumberPattern()
	    : hasNegative(false), percent(false), minInt(1), maxFrac(0), minFrac(0), groupSize(0), showPoint(false)
	{
	}
	std::string posPrefix, posSuffix, negPrefix, negSuffix;
	bool hasNegative;
	bool percent;
	int minInt, maxFrac, minFrac, groupSize;
	bool showPoint;
};

bool IsNumberChar(char c)
{
	return c == '#' || c == ',' || c == '.' || (c >= '0' && c <= '9');
}

// Reads an affix from `pos` up to the number part (prefix) or to ';'/end (suffix).
bool ParseAffix(const std::string& p, size_t& pos, bool isPrefix, bool inNegative, const Symbols& sym,
                std::string& out, bool& percent)
{
	while (pos < p.size())
	{
		const char c = p[pos];
		if (c == '\'')
		{
			if (pos + 1 < p.size() && p[pos + 1] == '\'')
			{
				out += '\'';
				pos += 2;
				continue;
			}
			++pos;
			bool closed = false;
			while (pos < p.size())
			{
				if (p[pos] == '\'')
				{
					if (pos + 1 < p.size() && p[pos + 1] == '\'')
					{
						out += '\'';
						pos += 2;
						continue;
					}
					closed = true;
					++pos;
					break;
				}
				out += p[pos];
				++pos;
			}
			if (!closed)
				return false;
			continue;
		}
		if (IsNumberChar(c))
		{
			if (isPrefix)
				return true;
			return false;  // a number character in the suffix
		}
		if (c == ';')
		{
			if (isPrefix || inNegative)
				return false;
			return true;  // the end of the positive suffix
		}
		if (c == '%')
		{
			out += '%';
			percent = true;
			++pos;
			continue;
		}
		if (p.compare(pos, 2, kCurrencySign) == 0)
		{
			out += sym.currencySymbol;
			pos += 2;
			continue;
		}
		out += c;
		++pos;
	}
	return true;
}

struct NumberPart
{
	int minInt, maxFrac, minFrac, groupSize;
	bool showPoint;
};

bool ParseNumberPart(const std::string& p, size_t& pos, NumberPart& out)
{
	int digitLeft = 0, zeros = 0, digitRight = 0, decimalPos = -1, grouping = -1;
	while (pos < p.size() && IsNumberChar(p[pos]))
	{
		const char c = p[pos++];
		if (c == '#')
		{
			if (zeros > 0)
				++digitRight;
			else
				++digitLeft;
			if (grouping >= 0 && decimalPos < 0)
				++grouping;
		}
		else if (c >= '0' && c <= '9')
		{
			if (digitRight > 0)
				return false;
			++zeros;
			if (grouping >= 0 && decimalPos < 0)
				++grouping;
		}
		else if (c == ',')
		{
			if (decimalPos >= 0)
				return false;
			grouping = 0;
		}
		else  // '.'
		{
			if (decimalPos >= 0)
				return false;
			decimalPos = digitLeft + zeros + digitRight;
		}
	}
	if (zeros == 0 && digitLeft > 0 && decimalPos >= 0)
	{
		// "#.##" reads as "0.##", ".##" as "0.##" with the point always shown.
		int n = decimalPos;
		if (n == 0)
			++n;
		digitRight = digitLeft - n;
		digitLeft = n - 1;
		zeros = 1;
	}
	if ((decimalPos < 0 && digitRight > 0) ||
	    (decimalPos >= 0 && (decimalPos < digitLeft || decimalPos > digitLeft + zeros)) || grouping == 0)
		return false;
	const int total = digitLeft + zeros + digitRight;
	const int effectiveDecimal = decimalPos >= 0 ? decimalPos : total;
	out.minInt = effectiveDecimal - digitLeft;
	out.maxFrac = decimalPos >= 0 ? total - decimalPos : 0;
	out.minFrac = decimalPos >= 0 ? digitLeft + zeros - decimalPos : 0;
	out.groupSize = grouping > 0 ? grouping : 0;
	out.showPoint = decimalPos == 0 || decimalPos == total;
	return true;
}

bool ParsePattern(const std::string& p, const Symbols& sym, NumberPattern& out)
{
	size_t pos = 0;
	bool percent = false;
	if (!ParseAffix(p, pos, true, false, sym, out.posPrefix, percent))
		return false;
	NumberPart part;
	if (!ParseNumberPart(p, pos, part))
		return false;
	if (!ParseAffix(p, pos, false, false, sym, out.posSuffix, percent))
		return false;
	out.percent = percent;
	out.minInt = part.minInt;
	out.maxFrac = part.maxFrac;
	out.minFrac = part.minFrac;
	out.groupSize = part.groupSize;
	out.showPoint = part.showPoint;
	if (pos < p.size() && p[pos] == ';')
	{
		++pos;
		bool negPercent = false;
		if (!ParseAffix(p, pos, true, true, sym, out.negPrefix, negPercent))
			return false;
		NumberPart negPart;
		if (!ParseNumberPart(p, pos, negPart))
			return false;
		if (!ParseAffix(p, pos, false, true, sym, out.negSuffix, negPercent))
			return false;
		out.hasNegative = true;
	}
	if (!out.hasNegative)
	{
		out.negPrefix = "-" + out.posPrefix;
		out.negSuffix = out.posSuffix;
	}
	return true;
}

std::string FormatDecimal(Decimal d, const NumberPattern& pat, const Symbols& sym)
{
	std::string body;
	if (d.special == 2)
		body = "NaN";
	else if (d.special == 1)
		body = "\xE2\x88\x9E";
	else
	{
		Round(d, pat.maxFrac);
		std::string intDigits = IntegerDigits(d);
		std::string frac = FractionDigits(d);
		if ((int)intDigits.size() < pat.minInt)
			intDigits.insert(0, (size_t)(pat.minInt - (int)intDigits.size()), '0');
		if ((int)frac.size() < pat.minFrac)
			frac.append((size_t)(pat.minFrac - (int)frac.size()), '0');
		if (intDigits.empty() && frac.empty())
			intDigits = "0";
		body = Group(intDigits, (size_t)pat.groupSize, sym.group);
		if (!frac.empty() || pat.showPoint)
			body += sym.decimal + frac;
	}
	if (d.negative)
		return pat.negPrefix + body + pat.negSuffix;
	return pat.posPrefix + body + pat.posSuffix;
}

std::string FormatArgument(const ParameterArgument& arg, const std::string& patternText)
{
	const Symbols sym = CurrentSymbols();
	NumberPattern pat;
	if (!ParsePattern(patternText, sym, pat))
		ParsePattern(kDefaultNumberPattern, sym, pat);
	return FormatDecimal(FromArgument(arg, pat.percent ? 100 : 1), pat, sym);
}

// ---- spell-out, ordinal, Roman (SPEC 11.4 - 11.6) ----------------------------------------------------------------
const char* const kOnes[20] = {"zero",    "one",     "two",       "three",    "four",     "five",    "six",
                               "seven",   "eight",   "nine",      "ten",      "eleven",   "twelve",  "thirteen",
                               "fourteen", "fifteen", "sixteen",  "seventeen", "eighteen", "nineteen"};
const char* const kTens[10] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};

std::string SpellBelowThousand(unsigned n)
{
	if (n < 20)
		return kOnes[n];
	if (n < 100)
	{
		std::string s = kTens[n / 10];
		if (n % 10)
			s += std::string("-") + kOnes[n % 10];
		return s;
	}
	std::string s = std::string(kOnes[n / 100]) + " hundred";
	if (n % 100)
		s += " " + SpellBelowThousand(n % 100);
	return s;
}

std::string SpellInteger(unsigned long long n)
{
	if (n == 0)
		return "zero";
	static const struct
	{
		unsigned long long value;
		const char* name;
	} kScales[] = {{1000000000000000ULL, "quadrillion"},
	               {1000000000000ULL, "trillion"},
	               {1000000000ULL, "billion"},
	               {1000000ULL, "million"},
	               {1000ULL, "thousand"}};
	std::string out;
	for (size_t i = 0; i < sizeof(kScales) / sizeof(kScales[0]); ++i)
	{
		if (n >= kScales[i].value)
		{
			if (!out.empty())
				out += " ";
			out += SpellBelowThousand((unsigned)(n / kScales[i].value)) + " " + kScales[i].name;
			n %= kScales[i].value;
		}
	}
	if (n)
	{
		if (!out.empty())
			out += " ";
		out += SpellBelowThousand((unsigned)n);
	}
	return out;
}

// The integer digits of a rounded value as a number (at most 19 digits) and as text.
bool SmallInteger(const std::string& digits, unsigned long long& value)
{
	if (digits.size() > 19)
		return false;
	value = digits.empty() ? 0 : _strtoui64(digits.c_str(), NULL, 10);
	return true;
}

const char* OrdinalSuffix(const std::string& digits)
{
	const size_t n = digits.size();
	const int last = n ? digits[n - 1] - '0' : 0;
	const int tens = n >= 2 ? digits[n - 2] - '0' : 0;
	if (tens == 1)
		return "\xE1\xB5\x97\xCA\xB0";  // th
	switch (last)
	{
	case 1:
		return "\xCB\xA2\xE1\xB5\x97";  // st
	case 2:
		return "\xE2\x81\xBF\xE1\xB5\x88";  // nd
	case 3:
		return "\xCA\xB3\xE1\xB5\x88";  // rd
	default:
		return "\xE1\xB5\x97\xCA\xB0";  // th
	}
}

std::string Roman(unsigned n)
{
	static const struct
	{
		unsigned value;
		const char* text;
	} kParts[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"},
	              {40, "XL"},  {10, "X"},   {9, "IX"},  {5, "V"},    {4, "IV"},  {1, "I"}};
	std::string out;
	for (size_t i = 0; i < sizeof(kParts) / sizeof(kParts[0]); ++i)
	{
		while (n >= kParts[i].value)
		{
			out += kParts[i].text;
			n -= kParts[i].value;
		}
	}
	return out;
}
}  // namespace

bool IsValidNumberPattern(const std::string& pattern)
{
	NumberPattern pat;
	return ParsePattern(pattern, CurrentSymbols(), pat);
}

std::string FormatWithPattern(const ParameterArgument& arg, const std::string& pattern)
{
	return FormatArgument(arg, pattern.empty() ? std::string(kDefaultNumberPattern) : pattern);
}

std::string FormatCurrencyValue(const ParameterArgument& arg)
{
	return FormatArgument(arg, CurrentSymbols().currencyPattern);
}

std::string FormatPercentValue(const ParameterArgument& arg)
{
	return FormatArgument(arg, CurrentSymbols().percentPattern);
}

std::string FormatSpelloutValue(const ParameterArgument& arg)
{
	const Decimal d = FromArgument(arg, 1);
	if (d.special == 2)
		return "NaN";
	std::string out = d.negative ? "minus " : "";
	if (d.special == 1)
		return out + "infinity";
	const std::string intDigits = IntegerDigits(d);
	unsigned long long value = 0;
	if (intDigits.size() >= 19 || !SmallInteger(intDigits, value))
		out += Group(intDigits, 3, ",");
	else
		out += SpellInteger(value);
	const std::string frac = FractionDigits(d);
	if (!frac.empty())
	{
		out += " point";
		for (size_t i = 0; i < frac.size(); ++i)
			out += std::string(" ") + kOnes[frac[i] - '0'];
	}
	return out;
}

std::string FormatOrdinalValue(const ParameterArgument& arg)
{
	Decimal d = FromArgument(arg, 1);
	if (d.special)
		return d.special == 2 ? "NaN" : "\xE2\x88\x9E";
	Round(d, 0);
	std::string digits = IntegerDigits(d);
	if (digits.empty())
		digits = "0";
	std::string out;
	if (d.negative && !d.digits.empty())
		out = kMinusSign;
	return out + Group(digits, 3, ",") + OrdinalSuffix(digits);
}

std::string FormatRomanValue(const ParameterArgument& arg)
{
	Decimal d = FromArgument(arg, 1);
	if (d.special)
		return d.special == 2 ? "NaN" : "\xE2\x88\x9E";
	Round(d, 0);
	const std::string digits = IntegerDigits(d);
	std::string out;
	if (d.negative && !d.digits.empty())
		out = kMinusSign;
	unsigned long long value = 0;
	if (digits.empty())
		return "N";
	if (!SmallInteger(digits, value) || value >= 5000)
		return out + Group(digits, 3, ",");
	return out + Roman((unsigned)value);
}

int ArgumentToInt(const ParameterArgument& arg)
{
	switch (arg.m_type)
	{
	case ParameterArgument::ARGTYPE_INT:
		return arg.m_value.i;
	case ParameterArgument::ARGTYPE_INT64:
		return (int)arg.m_value.i64;
	case ParameterArgument::ARGTYPE_FLOAT:
		return (int)arg.m_value.f;
	case ParameterArgument::ARGTYPE_DOUBLE:
		return (int)arg.m_value.d;
	default:
		return 0;
	}
}
}  // namespace Impl
}  // namespace Localization
