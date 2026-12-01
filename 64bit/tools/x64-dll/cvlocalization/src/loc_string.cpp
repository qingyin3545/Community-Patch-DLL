// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// SharedString, the argument records and Localization::String: forms, plurality, gender and traits (SPEC 2.6, 2.7, 7).
#include "loc_internal.h"

namespace Localization
{
namespace Impl
{
namespace
{
struct ArrayDelete
{
	void operator()(char* p) const { delete[] p; }
};

char AsciiLower(char c)
{
	return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// The word matches a prefix of `name` case-insensitively over the word's own length.
bool IsPrefixOf(const char* word, size_t len, const char* name)
{
	const size_t nameLen = strlen(name);
	if (len > nameLen)
		return false;
	for (size_t i = 0; i < len; ++i)
	{
		if (AsciiLower(word[i]) != name[i])
			return false;
	}
	return true;
}

// The forms of a base text: one per '|'-separated part (SPEC 7.1).
void SplitForms(const SharedString& base, std::vector<SingleFormString>& forms)
{
	forms.clear();
	size_t len = 0;
	const char* text = base.GetString(len);
	if (!text || len == 0)
		return;
	size_t start = 0;
	for (size_t i = 0; i <= len; ++i)
	{
		if (i == len || text[i] == '|')
		{
			SharedString slice(base);
			slice.SetOffsetAndLength(base.GetOffset() + start, i - start);
			forms.push_back(SingleFormString(slice, 1, GENDER_MASCULINE));
			start = i + 1;
		}
	}
}

int ParseInt(const char* text, size_t len)
{
	std::string copy(text, len);
	return atoi(copy.c_str());
}

// Splits text at '|' into parts.
std::vector<std::string> SplitPipes(const char* text, size_t len)
{
	std::vector<std::string> parts;
	size_t start = 0;
	for (size_t i = 0; i <= len; ++i)
	{
		if (i == len || text[i] == '|')
		{
			parts.push_back(std::string(text + start, i - start));
			start = i + 1;
		}
	}
	return parts;
}

void ApplyGenderSpec(SingleFormString& form, const GenderSpec& spec)
{
	if (!spec.valid)
	{
		form.m_Gender = GENDER_NEUTER;
		return;
	}
	if (!spec.any)
		form.m_Gender = spec.gender;
	for (size_t i = 0; i < spec.traits.size(); ++i)
	{
		if (!FormHasTrait(form, spec.traits[i]))
			form.m_Traits.push_back(spec.traits[i]);
	}
}
}  // namespace

GenderSpec ParseGenderSpec(const char* spec, size_t len)
{
	GenderSpec out;
	if (!spec)
		spec = "", len = 0;
	if (memchr(spec, '|', len))
		return out;
	const char* colon = (const char*)memchr(spec, ':', len);
	const size_t wordLen = colon ? (size_t)(colon - spec) : len;
	if (wordLen == 1 && spec[0] == '*')
		out.any = true;
	else if (IsPrefixOf(spec, wordLen, "masculine"))
		out.gender = GENDER_MASCULINE;
	else if (IsPrefixOf(spec, wordLen, "feminine"))
		out.gender = GENDER_FEMININE;
	else if (IsPrefixOf(spec, wordLen, "neuter"))
		out.gender = GENDER_NEUTER;
	else
		return out;
	out.valid = true;
	if (colon)
	{
		const char* traits = colon + 1;
		const size_t traitsLen = len - wordLen - 1;
		if (traitsLen > 0 && traits[0] != '*')
		{
			for (size_t i = 0; i < traitsLen; ++i)
			{
				if (traits[i] == ',')
					out.traits.push_back(std::string(traits, i));
			}
			out.traits.push_back(std::string(traits, traitsLen));
		}
	}
	return out;
}

bool FormHasTrait(const SingleFormString& form, const std::string& trait)
{
	for (size_t i = 0; i < form.m_Traits.size(); ++i)
	{
		if (form.m_Traits[i] == trait)
			return true;
	}
	return false;
}

bool FormMatchesGender(const SingleFormString& form, const GenderSpec& spec, bool withTraits)
{
	if (!spec.any && form.m_Gender != spec.gender)
		return false;
	if (withTraits)
	{
		for (size_t i = 0; i < spec.traits.size(); ++i)
		{
			if (!FormHasTrait(form, spec.traits[i]))
				return false;
		}
	}
	return true;
}

const char* FormText(const SingleFormString& form, size_t& len)
{
	const char* text = form.m_BaseString.GetString(len);
	if (!text)
	{
		len = 0;
		return "";
	}
	return text;
}

IPluralityRule* RuleForString(const String& s)
{
	if (s.m_pkLanguage)
		return s.m_pkLanguage->GetPluralityRule();
	return DefaultRule();
}

String MakeSingleFormString(const std::string& text, size_t plurality, int gender,
                            const std::vector<std::string>& traits)
{
	String s;
	if (text.empty())
		return s;
	s.m_BaseString = SharedString(text.data(), text.size());
	SingleFormString form(s.m_BaseString, plurality, (Gender)gender);
	form.m_Traits = traits;
	s.m_Forms.push_back(form);
	return s;
}
}  // namespace Impl

using namespace Impl;

// ---- SharedString ------------------------------------------------------------------------------------------------
SharedString::SharedString() : m_BufferLength(0), m_offset(0), m_length(0) {}

SharedString::SharedString(const char* szString, size_t length) : m_BufferLength(length + 1), m_offset(0), m_length(length)
{
	char* buffer = new char[length + 1];
	if (szString && length)
		memcpy(buffer, szString, length);
	buffer[length] = 0;
	m_Buffer = std::tr1::shared_ptr<char>(buffer, ArrayDelete());
}

SharedString::SharedString(const SharedString& copy)
    : m_Buffer(copy.m_Buffer), m_BufferLength(copy.m_BufferLength), m_offset(copy.m_offset), m_length(copy.m_length)
{
}

SharedString& SharedString::operator=(const SharedString& other)
{
	if (this != &other)
	{
		m_Buffer = other.m_Buffer;
		m_BufferLength = other.m_BufferLength;
		m_offset = other.m_offset;
		m_length = other.m_length;
	}
	return *this;
}

const char* SharedString::GetBuffer(size_t& length) const
{
	length = m_BufferLength;
	return m_Buffer.get();
}

const char* SharedString::GetString(size_t& length) const
{
	length = m_length;
	return m_Buffer ? m_Buffer.get() + m_offset : NULL;
}

size_t SharedString::GetBufferLength() const
{
	return m_BufferLength;
}

size_t SharedString::GetOffset() const
{
	return m_offset;
}

size_t SharedString::GetLength() const
{
	return m_length;
}

bool SharedString::SetOffsetAndLength(size_t offset, size_t length)
{
	if (offset + length > m_BufferLength)
		return false;
	m_offset = offset;
	m_length = length;
	return true;
}

// ---- StringParameter ---------------------------------------------------------------------------------------------
StringParameter::StringParameter()
    : ArgumentIndex(0), uiTextKeyStart(0), lenTextKey(0), uiParameterStart(0), uiParameterEnd(0), uiTransformTagStart(0),
      uiTransformTagEnd(0)
{
}

StringParameter::StringParameter(const StringParameter& other)
    : ArgumentIndex(other.ArgumentIndex), uiTextKeyStart(other.uiTextKeyStart), lenTextKey(other.lenTextKey),
      uiParameterStart(other.uiParameterStart), uiParameterEnd(other.uiParameterEnd),
      uiTransformTagStart(other.uiTransformTagStart), uiTransformTagEnd(other.uiTransformTagEnd),
      m_injected_parameters(other.m_injected_parameters)
{
}

// ---- ParameterArgument -------------------------------------------------------------------------------------------
ParameterArgument::ParameterArgument(const ParameterArgument& other)
    : m_value(other.m_value), m_str(other.m_str), m_type(other.m_type)
{
}

ParameterArgument::ParameterArgument(const String& strText) : m_str(new String(strText)), m_type(ARGTYPE_STRING)
{
	m_value.i64 = 0;
}

ParameterArgument::ParameterArgument(const int val) : m_type(ARGTYPE_INT)
{
	m_value.i64 = 0;
	m_value.i = val;
}

ParameterArgument::ParameterArgument(const __int64 val) : m_type(ARGTYPE_INT64)
{
	m_value.i64 = val;
}

ParameterArgument::ParameterArgument(const float val) : m_type(ARGTYPE_FLOAT)
{
	m_value.i64 = 0;
	m_value.f = val;
}

ParameterArgument::ParameterArgument(const double val) : m_type(ARGTYPE_DOUBLE)
{
	m_value.d = val;
}

// ---- SingleFormString (not exported; the element type of String's form list) --------------------------------------
SingleFormString::SingleFormString()
    : m_Plurality(1), m_Gender(GENDER_MASCULINE), m_Composed(false), m_Parsed(false)
{
}

SingleFormString::SingleFormString(const SharedString& baseString, size_t plurality, Gender gender)
    : m_BaseString(baseString), m_Plurality(plurality), m_Gender(gender), m_Composed(false), m_Parsed(false)
{
}

SingleFormString::~SingleFormString() {}

SingleFormString& SingleFormString::operator=(const SingleFormString& other)
{
	if (this != &other)
	{
		m_BaseString = other.m_BaseString;
		m_ComposedString = other.m_ComposedString;
		m_Plurality = other.m_Plurality;
		m_Gender = other.m_Gender;
		m_Traits = other.m_Traits;
		m_Parameters = other.m_Parameters;
		m_Composed = other.m_Composed;
		m_Parsed = other.m_Parsed;
	}
	return *this;
}

// ---- String: construction ----------------------------------------------------------------------------------------
String String::Empty;

String::String() : m_pkLanguage(NULL) {}

String::String(const char* szString) : m_pkLanguage(NULL)
{
	const size_t len = szString ? strlen(szString) : 0;
	m_BaseString = SharedString(len ? szString : "", len);
	SplitForms(m_BaseString, m_Forms);
}

String::String(const char* szString, unsigned int uiLen) : m_pkLanguage(NULL)
{
	const size_t len = szString ? uiLen : 0;
	m_BaseString = SharedString(len ? szString : "", len);
	SplitForms(m_BaseString, m_Forms);
}

String::String(const String& other)
    : m_BaseString(other.m_BaseString), m_ComposedNullTerminated(other.m_ComposedNullTerminated),
      m_arguments(other.m_arguments), m_Forms(other.m_Forms), m_pkLanguage(other.m_pkLanguage)
{
}

String::~String() {}

bool String::IsEmpty() const
{
	return m_BaseString.GetLength() == 0;
}

String& String::operator=(const String& other)
{
	if (this != &other)
	{
		m_BaseString = other.m_BaseString;
		m_ComposedNullTerminated = other.m_ComposedNullTerminated;
		m_arguments = other.m_arguments;
		m_Forms = other.m_Forms;
		m_pkLanguage = other.m_pkLanguage;
	}
	return *this;
}

String& String::operator=(const char* szBaseString)
{
	// SPEC 7.1: the base and the forms are replaced; arguments, language and the cached form-1 text are kept.
	// NULL is treated as "" (SPEC 12.7).
	const size_t len = szBaseString ? strlen(szBaseString) : 0;
	m_BaseString = SharedString(len ? szBaseString : "", len);
	SplitForms(m_BaseString, m_Forms);
	return *this;
}

// ---- String: text ------------------------------------------------------------------------------------------------
const char* String::toUTF8()
{
	if (m_ComposedNullTerminated.GetLength() > 0)
	{
		size_t len = 0;
		return m_ComposedNullTerminated.GetString(len);
	}
	size_t bytes = 0;
	const char* text = toUTF8(bytes, 1);
	m_ComposedNullTerminated = SharedString(text, bytes);
	size_t len = 0;
	return m_ComposedNullTerminated.GetString(len);
}

const char* String::toUTF8(size_t& bytes, int nForm)
{
	bytes = 0;
	if (nForm < 1 || (size_t)nForm > m_Forms.size())
		return "";
	SingleFormString& form = m_Forms[(size_t)nForm - 1];
	size_t len = 0;
	const char* text = FormText(form, len);
	if (!memchr(text, '{', len))
	{
		bytes = len;
		return text;
	}
	std::string composed;
	if (!ComposeForm(text, len, m_arguments, composed))
		return "";
	form.m_ComposedString = SharedString(composed.data(), composed.size());
	form.m_Composed = true;
	size_t outLen = 0;
	const char* out = form.m_ComposedString.GetString(outLen);
	bytes = outLen;
	return out;
}

const char* String::GetBaseString(size_t& bytes) const
{
	const char* text = m_BaseString.GetString(bytes);
	if (!text)
	{
		bytes = 0;
		return "";
	}
	return text;
}

// ---- String: language and arguments ------------------------------------------------------------------------------
Language* String::GetLanguage() const
{
	return m_pkLanguage;
}

bool String::SetLanguage(Language* language)
{
	m_pkLanguage = language;
	return true;
}

size_t String::GetArgumentCount() const
{
	return m_arguments.size();
}

bool String::PushArgument(const char* szText)
{
	m_arguments.push_back(ParameterArgument(String(szText)));
	return true;
}

bool String::PushArgument(const char* szText, size_t length)
{
	m_arguments.push_back(ParameterArgument(String(szText, (unsigned int)length)));
	return true;
}

bool String::PushArgument(const int val)
{
	m_arguments.push_back(ParameterArgument(val));
	return true;
}

bool String::PushArgument(const __int64 val)
{
	m_arguments.push_back(ParameterArgument(val));
	return true;
}

bool String::PushArgument(const float val)
{
	m_arguments.push_back(ParameterArgument(val));
	return true;
}

bool String::PushArgument(const double val)
{
	m_arguments.push_back(ParameterArgument(val));
	return true;
}

bool String::PushArgument(const String& strText)
{
	m_arguments.push_back(ParameterArgument(strText));
	return true;
}

bool String::PushArgument(const ParameterArgument& argument)
{
	m_arguments.push_back(argument);
	return true;
}

// ---- String: forms -----------------------------------------------------------------------------------------------
size_t String::GetNumForms() const
{
	return m_Forms.size();
}

size_t String::GetFormByPlurality(int iPlurality, int nOffset) const
{
	if (nOffset < 0)
		return 0;
	int skip = nOffset;
	for (size_t i = 0; i < m_Forms.size(); ++i)
	{
		if (m_Forms[i].m_Plurality == (size_t)iPlurality)
		{
			if (skip == 0)
				return i + 1;
			--skip;
		}
	}
	return 0;
}

size_t String::GetFormByGender(const char* szGender, size_t lenGender, int) const
{
	const GenderSpec spec = ParseGenderSpec(szGender, lenGender);
	if (!spec.valid)
		return 0;
	for (size_t i = 0; i < m_Forms.size(); ++i)
	{
		if (FormMatchesGender(m_Forms[i], spec, true))
			return i + 1;
	}
	return 0;
}

size_t String::GetFormByPluralityAndGender(int iPlurality, const char* szGender, size_t lenGender, int) const
{
	const GenderSpec spec = ParseGenderSpec(szGender, lenGender);
	if (!spec.valid)
		return 0;
	for (size_t i = 0; i < m_Forms.size(); ++i)
	{
		if (m_Forms[i].m_Plurality == (size_t)iPlurality && FormMatchesGender(m_Forms[i], spec, true))
			return i + 1;
	}
	return 0;
}

bool String::HasForm(int nForm) const
{
	return nForm >= 1 && (size_t)nForm <= m_Forms.size();
}

bool String::HasFormByPlurality(int iPlurality, int nOffset) const
{
	return GetFormByPlurality(iPlurality, nOffset) != 0;
}

bool String::HasFormByGender(const char* szGender, size_t lenGender, int nOffset) const
{
	return GetFormByGender(szGender, lenGender, nOffset) != 0;
}

bool String::HasFormByPluralityAndGender(int iPlurality, const char* szGender, size_t lenGender, int nOffset) const
{
	return GetFormByPluralityAndGender(iPlurality, szGender, lenGender, nOffset) != 0;
}

// ---- String: gender ----------------------------------------------------------------------------------------------
bool String::SetGender(const char* szGender, size_t lenGender)
{
	if (!szGender)
		szGender = "", lenGender = 0;
	if (memchr(szGender, '|', lenGender))
	{
		const std::vector<std::string> parts = SplitPipes(szGender, lenGender);
		if (parts.size() != m_Forms.size())
			return false;
		for (size_t j = 0; j < parts.size(); ++j)
			SetGender(j + 1, parts[j].data(), parts[j].size());
		return true;
	}
	const GenderSpec spec = ParseGenderSpec(szGender, lenGender);
	for (size_t i = 0; i < m_Forms.size(); ++i)
		ApplyGenderSpec(m_Forms[i], spec);
	return true;
}

bool String::SetGender(size_t nForm, const char* szGender, size_t lenGender)
{
	if (nForm < 1 || nForm > m_Forms.size())
		return false;
	ApplyGenderSpec(m_Forms[nForm - 1], ParseGenderSpec(szGender, lenGender));
	return true;
}

bool String::SetGender(Gender gender)
{
	for (size_t i = 0; i < m_Forms.size(); ++i)
		m_Forms[i].m_Gender = gender;
	return true;
}

bool String::SetGender(size_t nForm, Gender gender)
{
	if (nForm >= 1 && nForm <= m_Forms.size() && (int)gender != -1)
		m_Forms[nForm - 1].m_Gender = gender;
	return false;
}

Gender String::GetGender(size_t nForm) const
{
	if (nForm < 1 || nForm > m_Forms.size())
		return GENDER_NEUTER;
	return (Gender)m_Forms[nForm - 1].m_Gender;
}

// ---- String: plurality -------------------------------------------------------------------------------------------
bool String::SetPlurality(const char* szPlurality, size_t lenPlurality)
{
	IPluralityRule* rule = RuleForString(*this);
	if (!rule)
		return false;
	if (!szPlurality)
		szPlurality = "", lenPlurality = 0;
	const size_t maxForms = rule->GetMaxPluralForms();

	if (!memchr(szPlurality, '|', lenPlurality) && lenPlurality < 8)
	{
		const int v = ParseInt(szPlurality, lenPlurality);
		if (v == 0)
		{
			LogErr("Plurality Starts at 1.");
			return false;
		}
		if (v >= 1 && (size_t)v <= maxForms)
		{
			for (size_t i = 0; i < m_Forms.size(); ++i)
				m_Forms[i].m_Plurality = (size_t)v;
			return true;
		}
	}

	const std::vector<std::string> parts = SplitPipes(szPlurality, lenPlurality);
	if (parts.size() != m_Forms.size())
		return false;
	for (size_t j = 0; j < parts.size(); ++j)
	{
		if (parts[j].size() > 7)
			return false;
		const int v = atoi(parts[j].c_str());
		if (v == 0)
		{
			LogErr("Plurality Starts at 1.");
			return false;
		}
		if (v < 0 || (size_t)v > maxForms)
			return false;
		m_Forms[j].m_Plurality = (size_t)v;
	}
	return true;
}

bool String::SetPlurality(size_t iPlurality)
{
	IPluralityRule* rule = RuleForString(*this);
	if (!rule)
		return false;
	if (iPlurality == 0)
	{
		LogErr("Plurality Starts at 1.");
		return false;
	}
	if (iPlurality >= rule->GetMaxPluralForms())
		return false;
	for (size_t i = 0; i < m_Forms.size(); ++i)
		m_Forms[i].m_Plurality = iPlurality;
	return true;
}

bool String::SetPlurality(size_t nForm, size_t iPlurality)
{
	if (nForm < 1 || nForm > m_Forms.size())
		return false;
	IPluralityRule* rule = RuleForString(*this);
	if (!rule)
		return false;
	if (iPlurality == 0)
	{
		LogErr("Plurality Starts at 1.");
		return false;
	}
	if (iPlurality >= rule->GetMaxPluralForms())
		return false;
	m_Forms[nForm - 1].m_Plurality = iPlurality;
	return true;
}

size_t String::GetPlurality(size_t nForm) const
{
	if (nForm < 1 || nForm > m_Forms.size())
		return 0;
	return m_Forms[nForm - 1].m_Plurality;
}

// ---- String: building --------------------------------------------------------------------------------------------
bool String::Compose(size_t nForm)
{
	if (nForm < 1 || nForm > m_Forms.size())
		return false;
	size_t len = 0;
	const char* text = FormText(m_Forms[nForm - 1], len);
	if (!memchr(text, '{', len))
		return true;
	std::string composed;
	if (!ComposeForm(text, len, m_arguments, composed))
		return false;
	m_Forms[nForm - 1].m_ComposedString = SharedString(composed.data(), composed.size());
	m_Forms[nForm - 1].m_Composed = true;
	return true;
}

bool String::Parse(size_t nForm)
{
	if (nForm < 1 || nForm > m_Forms.size())
		return false;
	size_t len = 0;
	const char* text = FormText(m_Forms[nForm - 1], len);
	const char* nul = (const char*)memchr(text, 0, len);
	if (nul)
		len = (size_t)(nul - text) + 1;
	return ParseOnly(text, len);
}
}  // namespace Localization
