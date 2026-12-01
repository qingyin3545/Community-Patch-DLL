// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The text syntax (SPEC 8) and the composition of a form with its arguments (SPEC 9 and 10).
#include "loc_internal.h"

namespace Localization
{
namespace Impl
{
namespace
{
typedef std::vector<ParameterArgument> Args;

// Compositions in progress on this thread (SPEC 9.1, 12.3).
thread_local int t_depth = 0;
const int kMaxDepth = 64;

const char* const kNoticeRootLocale = "A resource bundle lookup returned a result from the root locale (not an error).";
const char* const kNoticeFallback = "ICU: A resource bundle lookup returned a fallback result (not an error)";

bool IsWs(char c) { return c == ' ' || c == '\t' || c == '\n'; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
bool IsIdentChar(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || IsDigit(c) || c == '_';
}

// ---- the parse tree ------------------------------------------------------------------------------------------------
struct Param;
typedef std::shared_ptr<Param> ParamPtr;

struct Value
{
	enum Kind
	{
		NONE,
		PARAM,
		LITERAL,
		NUMBER,
	};
	Value() : kind(NONE), integer(false) {}
	Kind kind;
	std::string text;   // the literal's bytes or the number's text
	bool integer;       // a number without '.'
	ParamPtr param;
};

struct Param
{
	Param() : begin(0), end(0), at(false), isIndex(false), index(0), hasTransform(false) {}
	size_t begin, end;  // offsets of '{' and one past the closing '}'
	bool at;
	bool isIndex;
	unsigned long long index;
	std::string ident;  // the key of a key parameter
	Value form;         // [v]
	Value plural;       // *v
	Value gender;       // ^v
	std::vector<ParamPtr> injected;
	bool hasTransform;
	std::string transform;
	std::string style;

	bool IsPlainIndex() const
	{
		return isIndex && !at && form.kind == Value::NONE && plural.kind == Value::NONE && gender.kind == Value::NONE &&
		       injected.empty() && !hasTransform;
	}
};

// ---- the parser (SPEC 8) ---------------------------------------------------------------------------------------
class Parser
{
public:
	Parser(const char* text, size_t len) : m_s(text), m_n(len), m_pos(0) {}

	// Every top-level parameter of the form; false (with the error logged) on a syntax error.
	bool ParseForm(std::vector<ParamPtr>& params)
	{
		m_pos = 0;
		while (m_pos < m_n)
		{
			if (m_s[m_pos] == '{')
			{
				ParamPtr p(new Param());
				if (!ParseParam(*p))
					return false;
				params.push_back(p);
			}
			else
				++m_pos;
		}
		return true;
	}

private:
	bool AtEnd() const { return m_pos >= m_n; }
	char Peek() const { return m_pos < m_n ? m_s[m_pos] : '\0'; }
	void SkipWs()
	{
		while (m_pos < m_n && IsWs(m_s[m_pos]))
			++m_pos;
	}
	std::string Form() const { return std::string(m_s, m_n); }
	bool Fail(const char* message)
	{
		LogErr(message);
		return false;
	}
	bool FailWithForm(const char* message)
	{
		LogErr(std::string(message) + " " + Form());
		return false;
	}
	bool EndOfString() { return FailWithForm("End of string met while parsing."); }

	std::string ReadIdent()
	{
		const size_t start = m_pos;
		while (m_pos < m_n && IsIdentChar(m_s[m_pos]))
			++m_pos;
		return std::string(m_s + start, m_pos - start);
	}

	bool ParseValue(Value& v, const char* expected)
	{
		const char c = Peek();
		if (c == '{')
		{
			v.kind = Value::PARAM;
			v.param.reset(new Param());
			return ParseParam(*v.param);
		}
		if (c == '\'')
		{
			++m_pos;
			const size_t start = m_pos;
			while (m_pos < m_n && m_s[m_pos] != '\'')
				++m_pos;
			if (AtEnd())
				return EndOfString();
			v.kind = Value::LITERAL;
			v.text.assign(m_s + start, m_pos - start);
			++m_pos;
			return true;
		}
		if (IsDigit(c))
		{
			const size_t start = m_pos;
			while (m_pos < m_n && (IsDigit(m_s[m_pos]) || m_s[m_pos] == '.' || m_s[m_pos] == '-'))
				++m_pos;
			v.text.assign(m_s + start, m_pos - start);
			if (v.text.size() >= 15)
				return Fail("Numbers should be under 16 digits long.");
			size_t dots = 0;
			for (size_t i = 0; i < v.text.size(); ++i)
			{
				if (v.text[i] == '-')
					return Fail("Expected number.");
				if (v.text[i] == '.')
					++dots;
			}
			if (dots > 1)
				return Fail("Expected number.");
			v.kind = Value::NUMBER;
			v.integer = dots == 0;
			return true;
		}
		return Fail(expected);
	}

	bool ParseParam(Param& p)
	{
		p.begin = m_pos;
		++m_pos;  // '{'
		if (AtEnd())
			return EndOfString();
		SkipWs();
		if (Peek() == '@')
		{
			p.at = true;
			++m_pos;
		}
		char c = Peek();
		if (c == '0')
			return FailWithForm("Parameters start with index 1 and not 0.");
		if (c >= '1' && c <= '9')
		{
			const size_t start = m_pos;
			while (m_pos < m_n && IsDigit(m_s[m_pos]))
				++m_pos;
			if (m_pos - start >= 15)
				return Fail("Numbers should be under 16 digits long.");
			if (AtEnd())
				return EndOfString();
			p.isIndex = true;
			p.index = _strtoui64(std::string(m_s + start, m_pos - start).c_str(), NULL, 10);
			SkipWs();
			if (IsIdentChar(Peek()))
				ReadIdent();  // a comment
		}
		else if (IsIdentChar(c))
			p.ident = ReadIdent();
		else
			return FailWithForm("Parameter must start with index or identifier.");

		SkipWs();
		c = Peek();
		if (c == '[')
		{
			++m_pos;
			if (AtEnd())
				return EndOfString();
			SkipWs();
			if (!ParseValue(p.form, "Expected number, literal, or parameter for form specifier."))
				return false;
			if (AtEnd())
				return EndOfString();
			SkipWs();
			if (Peek() != ']')
				return FailWithForm("Expected ']'.");
			++m_pos;
		}
		else if (c == '^' || c == '*')
		{
			if (!ParseSpec(p, c))
				return false;
			if (AtEnd())
				return EndOfString();
			SkipWs();
			const char other = c == '^' ? '*' : '^';
			if (Peek() == other)
			{
				if (!ParseSpec(p, other))
					return false;
			}
		}

		SkipWs();
		while (Peek() == '<')
		{
			++m_pos;
			if (Peek() != '<')
				return FailWithForm("Expected '<<' got '<'.");
			++m_pos;
			if (AtEnd())
				return EndOfString();
			SkipWs();
			c = Peek();
			if (c == '\'')
				return FailWithForm("Injected literals are not supported in this release.");
			if (IsDigit(c))
				return FailWithForm("Injected numbers are not supported in this release.");
			if (c != '{')
				return FailWithForm("Expected <Parameter>, literal, or number.");
			ParamPtr injected(new Param());
			if (!ParseParam(*injected))
				return FailWithForm("Failed to parse injected parameter.");
			if (AtEnd())
				return EndOfString();
			p.injected.push_back(injected);
			SkipWs();
		}

		c = Peek();
		if (c == '}')
		{
			++m_pos;
			p.end = m_pos;
			return true;
		}
		if (c != ':')
			return FailWithForm("Expected ':' or '}'.");
		++m_pos;
		if (AtEnd())
			return EndOfString();
		SkipWs();
		if (!IsIdentChar(Peek()))
			return FailWithForm("Expected transform.");
		p.hasTransform = true;
		p.transform = ReadIdent();
		const size_t styleStart = m_pos;
		int depth = 0;
		for (;;)
		{
			if (AtEnd())
				return EndOfString();
			const char ch = m_s[m_pos];
			if (ch == '{')
				++depth;
			else if (ch == '}')
			{
				if (depth == 0)
					break;
				--depth;
			}
			++m_pos;
		}
		// The style: leading spaces and tabs removed, trailing spaces, tabs and line feeds removed (SPEC 10.1).
		size_t a = styleStart, b = m_pos;
		while (a < b && (m_s[a] == ' ' || m_s[a] == '\t'))
			++a;
		while (b > a && (m_s[b - 1] == ' ' || m_s[b - 1] == '\t' || m_s[b - 1] == '\n'))
			--b;
		p.style.assign(m_s + a, b - a);
		++m_pos;
		p.end = m_pos;
		return true;
	}

	// One plural ('*') or gender ('^') spec; the cursor is on its sign.
	bool ParseSpec(Param& p, char sign)
	{
		++m_pos;
		if (AtEnd())
			return EndOfString();
		SkipWs();
		if (sign == '^')
			return ParseValue(p.gender, "Expected number, literal, or parameter for gender form specifier.");
		return ParseValue(p.plural, "Expected number, literal, or parameter for plural form specifier.");
	}

	const char* m_s;
	size_t m_n;
	size_t m_pos;
};

// ---- evaluation (SPEC 9, 10) -------------------------------------------------------------------------------------

// What a parameter's evaluation carries (SPEC 9.4).
struct Result
{
	Result() : plurality(1), gender(GENDER_MASCULINE) {}
	std::string text;
	size_t plurality;
	int gender;
	std::vector<std::string> traits;
};

enum TransformOutcome
{
	TRANSFORM_OK,
	TRANSFORM_FAILED,    // the transform's own message is logged; the caller adds "Failed to transform argument."
	TRANSFORM_UNKNOWN,   // "Cannot find style." is logged
};

bool IsPrefix(const std::string& prefix, const std::string& text)
{
	return prefix.size() <= text.size() && text.compare(0, prefix.size(), prefix) == 0;
}

// The position of the first ';' at or after `from` that is outside braces, or npos.
size_t FindEntryEnd(const std::string& style, size_t from)
{
	int depth = 0;
	for (size_t i = from; i < style.size(); ++i)
	{
		const char c = style[i];
		if (c == '{')
			++depth;
		else if (c == '}')
			--depth;
		else if (c == ';' && depth <= 0)
			return i;
	}
	return std::string::npos;
}

// Text of form f of a copy of s whose arguments are s's own plus `extra` (SPEC 9.6); "" when the composition fails.
std::string ComposeStringForm(const String& s, int f, const Args* extra)
{
	String copy(s);
	if (extra)
		copy.m_arguments.insert(copy.m_arguments.end(), extra->begin(), extra->end());
	size_t bytes = 0;
	const char* text = copy.toUTF8(bytes, f);
	return std::string(text, bytes);
}

void Notice(bool& flag, const char* message)
{
	if (flag)
		return;
	flag = true;
	Log(ILocalizationLogger::TYPE_WARNING, message);
}

// The pattern given by a `number` style (SPEC 11.1); false when the style gives none.
bool PatternFromStyle(const std::string& style, std::string& pattern)
{
	if (style.empty())
		return false;
	const size_t firstQuote = style.find('"');
	if (firstQuote == std::string::npos)
		pattern = style;
	else
	{
		const size_t lastQuote = style.rfind('"');
		if (firstQuote == 0 && lastQuote == style.size() - 1 && lastQuote > 0)
			pattern = style.substr(1, lastQuote - 1);
		else if (firstQuote == 1 && lastQuote > firstQuote)
			pattern = style.substr(2, lastQuote - 1);
		else
			pattern = style;  // not in the corpus (SPEC 13): the style as it stands
	}
	return !pattern.empty();
}

class Evaluator
{
public:
	Evaluator(const char* form, size_t len) : m_form(form, len) {}

	// Evaluates P with the outer argument list A (SPEC 9.2, 9.3).
	bool Evaluate(const Param& p, const Args& A, Result& out)
	{
		Args L;
		L.reserve(A.size() + p.injected.size());
		for (size_t i = 0; i < p.injected.size(); ++i)
		{
			const Param& inj = *p.injected[i];
			if (inj.IsPlainIndex())
			{
				if (inj.index > A.size())
				{
					MissingArgument(inj.index);
					LogErr("Failed to evaluated injected parameter.");
					return false;
				}
				L.push_back(A[(size_t)inj.index - 1]);
			}
			else
			{
				Result r;
				if (!Evaluate(inj, A, r))
				{
					LogErr("Failed to evaluated injected parameter.");
					return false;
				}
				L.push_back(ParameterArgument(MakeSingleFormString(r.text, r.plurality, r.gender, r.traits)));
			}
		}
		for (size_t i = p.injected.size(); i < A.size(); ++i)
			L.push_back(A[i]);
		return EvaluateWithList(p, L, A, out);
	}

private:
	void MissingArgument(unsigned long long index)
	{
		LogErr("Missing argument " + IntToString((long long)index) + ". (" + m_form + ")");
	}

	bool EvaluateWithList(const Param& p, const Args& L, const Args& A, Result& out)
	{
		if (!p.isIndex)
		{
			const String x = DictLookupCurrent(p.ident.data(), p.ident.size());
			return StringArgument(p, x, L, A, out);
		}
		if (p.index > L.size())
		{
			MissingArgument(p.index);
			return false;
		}
		const ParameterArgument& arg = L[(size_t)p.index - 1];
		if (arg.m_type == ParameterArgument::ARGTYPE_STRING)
		{
			String s = arg.m_str ? *arg.m_str : String();
			size_t baseLen = 0;
			const char* base = s.GetBaseString(baseLen);
			String looked;
			if (base && baseLen && DictTryLookupCurrent(base, baseLen, looked))
				s = looked;
			return StringArgument(p, s, L, A, out);
		}
		if (p.at)
		{
			LogErr("Expected argument(" + IntToString((long long)p.index) +
			       ") to be of type 'string' for dictionary lookup. (" + m_form + ")");
			return false;
		}
		return NumberArgument(p, arg, L, out);
	}

	bool NumberArgument(const Param& p, const ParameterArgument& x, const Args& L, Result& out)
	{
		out = Result();
		if (!p.hasTransform)
		{
			FormatterState& state = CurrentFormatterState();
			Notice(state.noticeNumber, kNoticeRootLocale);
			out.text = FormatWithPattern(x, state.currentPattern);
			return true;
		}
		return Transform(p, &x, NULL, L, out.text);
	}

	bool StringArgument(const Param& p, const String& s, const Args& L, const Args& A, Result& out)
	{
		int chosen = 0;
		if (!SelectForm(p, s, A, chosen))
			return false;
		const int f = (chosen != 0 && s.m_Forms.size() != 1) ? chosen : 1;
		out = Result();
		if (p.hasTransform)
			return Transform(p, NULL, &s, L, out.text);
		out.text = ComposeStringForm(s, f, &L);
		if (f >= 1 && (size_t)f <= s.m_Forms.size())
		{
			const SingleFormString& form = s.m_Forms[(size_t)f - 1];
			out.plurality = form.m_Plurality;
			out.gender = form.m_Gender;
			out.traits = form.m_Traits;
		}
		return true;
	}

	// Form selection (SPEC 9.5): `chosen` is the form number, 0 for none.
	bool SelectForm(const Param& p, const String& s, const Args& A, int& chosen)
	{
		chosen = 0;
		if (p.form.kind != Value::NONE)
		{
			const Value& v = p.form;
			if (v.kind == Value::NUMBER && v.integer)
			{
				chosen = atoi(v.text.c_str());
				return true;
			}
			if (v.kind != Value::PARAM)
				return Error("Form Specifier must evaluate to an integer value.");
			const Param& q = *v.param;
			if (!q.isIndex)
				return Error("Lookup parameters are not supported as explicit form specifiers.");
			if (q.index > A.size())
				return Error("Explicit Form Parameter specifies argument index that doesn't exist.");
			const ParameterArgument& arg = A[(size_t)q.index - 1];
			if (arg.m_type != ParameterArgument::ARGTYPE_INT)
				return Error("Form specifier must evaluate to an integer value.");
			chosen = arg.m_value.i;
			return true;
		}

		const bool hasPlural = p.plural.kind != Value::NONE;
		const bool hasGender = p.gender.kind != Value::NONE;
		if (!hasPlural && !hasGender)
			return true;
		size_t plurality = 0;
		GenderSpec gender;
		bool ok = true;
		if (hasPlural && !PluralSpec(p.plural, s, A, plurality))
			ok = false;
		if (hasGender && !GenderSpecValue(p.gender, A, gender))
			ok = false;
		if (!ok)
			return false;

		const std::vector<SingleFormString>& forms = s.m_Forms;
		if (hasPlural && hasGender)
		{
			for (size_t i = 0; i < forms.size(); ++i)
			{
				if (forms[i].m_Plurality == plurality && FormMatchesGender(forms[i], gender, true))
				{
					chosen = (int)i + 1;
					return true;
				}
			}
			return Error("Could not deduce form based on gender and plurality.");
		}
		if (hasGender)
		{
			for (size_t i = 0; i < forms.size(); ++i)
			{
				if (FormMatchesGender(forms[i], gender, true))
				{
					chosen = (int)i + 1;
					return true;
				}
			}
			for (size_t i = 0; i < forms.size(); ++i)
			{
				if (FormMatchesGender(forms[i], gender, false))
				{
					chosen = (int)i + 1;
					return true;
				}
			}
			return Error("Could not deduce form based on gender.");
		}
		for (size_t i = 0; i < forms.size(); ++i)
		{
			if (forms[i].m_Plurality == plurality)
			{
				chosen = (int)i + 1;
				return true;
			}
		}
		return Error("Could not deduce form based on plurality.");
	}

	static unsigned RuleForm(const String& s, int n)
	{
		const IPluralityRule* rule = RuleForString(s);
		return rule ? rule->GetPluralForm(n) : 0;
	}

	bool PluralSpec(const Value& v, const String& s, const Args& A, size_t& plurality)
	{
		if (v.kind == Value::NUMBER)
		{
			plurality = RuleForm(s, (int)strtod(v.text.c_str(), NULL));
			return true;
		}
		if (v.kind == Value::LITERAL)
			return Error("Form Specifier must evaluate to an integer value.");
		const Param& q = *v.param;
		if (!q.isIndex)
			return Error("Lookup parameters are not supported as plurality form specifiers.");
		if (q.index > A.size())
			return Error("Plurality form parameter specifies argument index that doesn't exist.");
		const ParameterArgument& arg = A[(size_t)q.index - 1];
		if (arg.m_type != ParameterArgument::ARGTYPE_STRING)
		{
			plurality = RuleForm(s, ArgumentToInt(arg));
			return true;
		}
		Result r;
		if (!Evaluate(q, A, r))
			return Error("Failed to evaluate plurality specifier parameter");
		plurality = r.plurality;
		return true;
	}

	bool GenderSpecValue(const Value& v, const Args& A, GenderSpec& spec)
	{
		if (v.kind == Value::LITERAL)
		{
			const size_t bar = v.text.find('|');
			const std::string first = bar == std::string::npos ? v.text : v.text.substr(0, bar);
			spec = ParseGenderSpec(first.data(), first.size());
			if (!spec.valid)
				return Error("Failed to parse gender and traits.");
			return true;
		}
		if (v.kind == Value::NUMBER)
			return Error("Form Specifier must evaluate to an string value.");
		Result r;
		if (!Evaluate(*v.param, A, r))
			return Error("Failed to evaluate gender specifier parameter");
		spec = GenderSpec();
		spec.valid = true;
		spec.gender = r.gender;
		spec.traits = r.traits;
		return true;
	}

	static bool Error(const char* message)
	{
		LogErr(message);
		return false;
	}

	// The transform of the parameter (SPEC 10); `num` or `str` is the argument.
	bool Transform(const Param& p, const ParameterArgument* num, const String* str, const Args& L, std::string& out)
	{
		const TransformOutcome outcome = ApplyTransform(p, num, str, L, out);
		if (outcome == TRANSFORM_OK)
			return true;
		if (outcome == TRANSFORM_FAILED)
			LogErr("Failed to transform argument. " + m_form);
		out.clear();
		return false;
	}

	TransformOutcome ApplyTransform(const Param& p, const ParameterArgument* num, const String* str, const Args& L,
	                                std::string& out)
	{
		const std::string& name = p.transform;
		FormatterState& state = CurrentFormatterState();
		if (name == "number")
		{
			Notice(state.noticeNumber, kNoticeRootLocale);
			std::string pattern;
			const bool given = PatternFromStyle(p.style, pattern);
			if (given)
			{
				if (!IsValidNumberPattern(pattern))
					return TRANSFORM_FAILED;
				state.currentPattern = pattern;
			}
			if (!num)
				return Fail("FormatNumber: Unsupported, must be numeric argument");
			out = FormatWithPattern(*num, state.currentPattern);
			if (given)
				state.currentPattern = kDefaultNumberPattern;
			return TRANSFORM_OK;
		}
		if (name == "currency")
		{
			if (!num)
				return Fail("FormatCurrency: Unsupported, must be number argument");
			out = FormatCurrencyValue(*num);
			return TRANSFORM_OK;
		}
		if (name == "percent")
		{
			if (!num)
				return Fail("FormatPercent: Unsupported, must be numer argument");
			out = FormatPercentValue(*num);
			return TRANSFORM_OK;
		}
		if (name == "roman")
		{
			Notice(state.noticeRoman, kNoticeRootLocale);
			if (!num)
				return Fail("FormatRoman: Unsupported, must be numer argument");
			out = FormatRomanValue(*num);
			return TRANSFORM_OK;
		}
		if (name == "spellout")
		{
			Notice(state.noticeSpellout, kNoticeFallback);
			if (!num)
				return Fail("FormatSpellout: Unsupported, must be number argument");
			out = FormatSpelloutValue(*num);
			return TRANSFORM_OK;
		}
		if (name == "ordinal")
		{
			Notice(state.noticeOrdinal, kNoticeFallback);
			if (!num)
				return Fail("FormatOrdinal: Unsupported, must be number argument");
			out = FormatOrdinalValue(*num);
			return TRANSFORM_OK;
		}
		if (name == "upper" || name == "lower")
		{
			if (!str)
				return Fail(name == "upper" ? "FormatUppercase: Unsupported argument, must be string."
				                            : "FormatLowercase: Unsupported argument, must be string.");
			out = MapCase(ComposeStringForm(*str, 1, NULL), name == "upper");
			return TRANSFORM_OK;
		}
		if (name == "title")
		{
			if (!str)
				return Fail("FormatTitlecase: Unsupported argument, must be string.");
			out.clear();
			return TRANSFORM_OK;
		}
		if (name == "textkey")
		{
			if (!str)
				return Fail("FormatTextkey: Unsupported argument, must be string.");
			const std::string t = ComposeStringForm(*str, 1, NULL);
			const String looked = DictLookupCurrent(t.data(), t.size());
			const std::string text = ComposeStringForm(looked, 1, NULL);
			out = text.empty() ? t : text;
			return TRANSFORM_OK;
		}
		if (name == "gender")
		{
			if (!str)
				return Fail("'gender' transform: Unsupported argument, must be string.");
			return Choice(true, p.style, NULL, str, L, out);
		}
		if (name == "plural")
			return Choice(false, p.style, num, str, L, out);
		LogErr("Cannot find style. (" + m_form + ") (" + name + ")");
		return TRANSFORM_UNKNOWN;
	}

	static TransformOutcome Fail(const char* message)
	{
		LogErr(message);
		return TRANSFORM_FAILED;
	}

	// The choice transforms `gender` and `plural` (SPEC 10.5).
	TransformOutcome Choice(bool isGender, const std::string& style, const ParameterArgument* num, const String* str,
	                        const Args& L, std::string& out)
	{
		if (style.empty())
			return Fail("conditional transform requires arguments.");
		std::string pluralText;
		if (!isGender)
		{
			unsigned v = 0;
			if (num)
			{
				const IPluralityRule* rule = DefaultRule();
				v = rule ? rule->GetPluralForm(ArgumentToInt(*num)) : 0;
			}
			else
				v = str->m_Forms.empty() ? 0 : (unsigned)str->m_Forms[0].m_Plurality;
			pluralText = IntToString((long long)v);
		}
		static const std::string kOther("other");
		size_t pos = 0;
		while (pos < style.size())
		{
			const size_t question = style.find('?', pos);
			const std::string key =
			    question == std::string::npos ? style.substr(pos) : style.substr(pos, question - pos);
			bool match = IsPrefix(key, kOther);
			if (!match)
			{
				if (isGender)
					match = str->GetFormByGender(key.data(), key.size(), 0) == 1;
				else
					match = IsPrefix(key, pluralText);
			}
			const size_t valueStart = question == std::string::npos ? style.size() : question + 1;
			const size_t entryEnd = FindEntryEnd(style, valueStart);
			if (entryEnd == std::string::npos)
				return Fail("conditional transform: End of string while searching for ';'.");
			if (match)
			{
				const std::string value = style.substr(valueStart, entryEnd - valueStart);
				const String valueString(value.data(), (unsigned)value.size());
				out = ComposeStringForm(valueString, 1, &L);
				return TRANSFORM_OK;
			}
			pos = entryEnd + 1;
			while (pos < style.size() && (style[pos] == ' ' || style[pos] == '\t'))
				++pos;
		}
		out.clear();
		return TRANSFORM_OK;
	}

	std::string m_form;
};
}  // namespace

bool ParseOnly(const char* form, size_t len)
{
	if (!memchr(form, '{', len))
		return true;
	std::vector<ParamPtr> params;
	Parser parser(form, len);
	return parser.ParseForm(params);
}

bool ComposeForm(const char* form, size_t len, const Args& args, std::string& out)
{
	out.clear();
	if (!memchr(form, '{', len))
	{
		out.assign(form, len);
		return true;
	}
	std::vector<ParamPtr> params;
	Parser parser(form, len);
	if (!parser.ParseForm(params))
		return false;
	if (t_depth >= kMaxDepth)
	{
		LogErr("Composition nested too deeply (cyclic text key?). " + std::string(form, len));
		return false;
	}
	++t_depth;
	Evaluator evaluator(form, len);
	bool ok = true;
	size_t literalStart = 0;
	for (size_t k = 0; k < params.size(); ++k)
	{
		const Param& p = *params[k];
		out.append(form + literalStart, p.begin - literalStart);
		Result r;
		if (!evaluator.Evaluate(p, args, r))
		{
			LogErr("Failed to evaluate parameter " + IntToString((long long)k + 1) + ". " + std::string(form, len));
			ok = false;
			break;
		}
		out += r.text;
		literalStart = p.end;
	}
	if (ok)
		out.append(form + literalStart, len - literalStart);
	else
		out.clear();
	--t_depth;
	return ok;
}
}  // namespace Impl
}  // namespace Localization
