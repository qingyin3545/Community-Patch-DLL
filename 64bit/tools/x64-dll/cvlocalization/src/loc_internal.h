// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Internal header of the new CvLocalization library. Every source file of the library includes this header (and
// only this one) to see the published API.
//
// The data members of Localization::String, SharedString and SingleFormString are private in the published header,
// and the header declares no friends. This library needs them from free functions (the composer, the dictionary), so
// the header is read here with `private` spelled as `public` (SPEC 2.2: the MSVC name mangling of member functions
// does not encode the access of data members, and the private sections of these classes hold data members only, so
// the exported names do not change). Every standard header the published header uses is included first, so the
// redefinition only touches the published header itself.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "CvGameDatabase.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#endif
#define private public
#include "CvLocalization.h"
#undef private
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace Localization
{
namespace Impl
{
// ---- logging (loc_core.cpp) -------------------------------------------------------------------------------------
void Log(int type, const std::string& message);
inline void LogErr(const std::string& message) { Log(ILocalizationLogger::TYPE_ERROR, message); }

// ---- language state (loc_core.cpp) ------------------------------------------------------------------------------

// Per-language state that the formatting code keeps: which formatter notices were logged, and the current number
// pattern (SPEC 10.2, 11.1).
struct FormatterState
{
	FormatterState();
	bool noticeNumber;
	bool noticeRoman;
	bool noticeSpellout;
	bool noticeOrdinal;
	std::string currentPattern;
};

// The Language objects the library hands out.
class LanguageImpl : public Language
{
public:
	LanguageImpl(const char* type, IPluralityRule* rule);
	virtual ~LanguageImpl();

	std::string type;       // the stored type (SPEC 5.3)
	IPluralityRule* rule;   // owned, may be NULL
	FormatterState formatter;
};

// The current language, or NULL.
LanguageImpl* CurrentLanguage();

// The plural rule that SetPlurality and plural form selection use when a String has no explicit language: the rule
// named by SPEC 5.2 while a language switch rebuilds the cache, else the current language's.
IPluralityRule* DefaultRule();

// The formatter state of the current language, or the shared one when there is none.
FormatterState& CurrentFormatterState();

// The type text of the current language ("" when there is none).
std::string CurrentLanguageType();

// Plural rules (loc_plural.cpp): a new rule object for PluralRule k, or NULL for an unsupported k.
IPluralityRule* CreatePluralRule(int k);

// ---- the dictionary (loc_dictionary.cpp) ------------------------------------------------------------------------
class Dictionary;
Dictionary* CurrentDictionary();  // NULL when there is none

// Lookup in the current language through the dictionary (SPEC 6.5): false when there is no dictionary.
bool DictTryLookupCurrent(const char* key, size_t len, String& out);
// LookupLanguage in the current language; with no dictionary String(key, len) (SPEC 12.4).
String DictLookupCurrent(const char* key, size_t len);

// ---- strings (loc_string.cpp) ------------------------------------------------------------------------------------
struct GenderSpec
{
	GenderSpec() : valid(false), any(false), gender(GENDER_MASCULINE) {}
	bool valid;
	bool any;                         // the word was "*"
	int gender;
	std::vector<std::string> traits;
};
GenderSpec ParseGenderSpec(const char* spec, size_t len);
bool FormMatchesGender(const SingleFormString& form, const GenderSpec& spec, bool withTraits);
bool FormHasTrait(const SingleFormString& form, const std::string& trait);

// The text of a form: pointer into the base buffer and length.
const char* FormText(const SingleFormString& form, size_t& len);

// The plural rule for a String: its explicit language's, else DefaultRule().
IPluralityRule* RuleForString(const String& s);

// Makes a String whose single form is `text` (not split at '|'), with the given plurality, gender and traits.
String MakeSingleFormString(const std::string& text, size_t plurality, int gender, const std::vector<std::string>& traits);

// ---- composition (loc_compose.cpp) ------------------------------------------------------------------------------
// Composes the form text with the argument list (SPEC 9.1). On success `out` holds the text.
bool ComposeForm(const char* form, size_t len, const std::vector<ParameterArgument>& args, std::string& out);
// The syntax check of SPEC 8 alone (String::Parse).
bool ParseOnly(const char* form, size_t len);

// ---- numbers (loc_numbers.cpp) ----------------------------------------------------------------------------------
// Validates a number pattern (SPEC 11.2).
bool IsValidNumberPattern(const std::string& pattern);
// Formats a number argument with the given pattern (empty: the default pattern) for the current language.
std::string FormatWithPattern(const ParameterArgument& arg, const std::string& pattern);
std::string FormatCurrencyValue(const ParameterArgument& arg);
std::string FormatPercentValue(const ParameterArgument& arg);
std::string FormatSpelloutValue(const ParameterArgument& arg);
std::string FormatOrdinalValue(const ParameterArgument& arg);
std::string FormatRomanValue(const ParameterArgument& arg);
// The number argument truncated toward zero to int (plural selection).
int ArgumentToInt(const ParameterArgument& arg);

extern const char* const kDefaultNumberPattern;

// ---- case mapping (loc_misc.cpp) --------------------------------------------------------------------------------
std::string MapCase(const std::string& text, bool upper);

// ---- small helpers -----------------------------------------------------------------------------------------------
std::string IntToString(long long v);
}  // namespace Impl
}  // namespace Localization
