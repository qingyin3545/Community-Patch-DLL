// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Library lifetime, logging, languages and the free functions of the API (SPEC 4 and 5).
#include "loc_dictionary.h"

namespace Localization
{
namespace Impl
{
namespace
{
// Types longer than this are not kept by Language::GetType (SPEC 5.3: up to 10 bytes kept, 34 not; the range in
// between is free).
const size_t kMaxStoredTypeLength = 31;

struct LibraryState
{
	LibraryState() : logger(NULL), initialized(false), dict(NULL), current(NULL) {}
	ILocalizationLogger* logger;
	bool initialized;
	Dictionary* dict;
	std::vector<LanguageImpl*> languages;  // every Language object made with the current dictionary
	LanguageImpl* current;
	FormatterState sharedFormatter;        // used while there is no current language
};

LibraryState g_state;
std::recursive_mutex g_lock;

// While a language switch rebuilds the dictionary cache, the plural rule SPEC 5.2 names for the texts it loads.
thread_local bool t_inSwitch = false;
thread_local IPluralityRule* t_switchRule = NULL;

bool IcuFileUsable(const wchar_t* path)
{
	HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
	                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER size;
	const bool ok = GetFileSizeEx(h, &size) != 0 && size.QuadPart > 0;
	CloseHandle(h);
	return ok;
}

void DeleteRule(IPluralityRule* rule)
{
	// IPluralityRule has no virtual destructor; the rule objects hold no resources, so only their memory is freed.
	if (rule)
		::operator delete(static_cast<void*>(rule));
}

LanguageImpl& NoLanguage()
{
	static LanguageImpl s_none("", NULL);
	return s_none;
}
}  // namespace

FormatterState::FormatterState()
    : noticeNumber(false), noticeRoman(false), noticeSpellout(false), noticeOrdinal(false),
      currentPattern(kDefaultNumberPattern)
{
}

LanguageImpl::LanguageImpl(const char* t, IPluralityRule* r) : Language(t, r), rule(r)
{
	const size_t len = t ? strlen(t) : 0;
	if (t && len <= kMaxStoredTypeLength)
		type.assign(t, len);
}

LanguageImpl::~LanguageImpl()
{
	DeleteRule(rule);
}

void Log(int type, const std::string& message)
{
	ILocalizationLogger* logger = g_state.logger;
	if (logger)
		logger->Log(message.c_str(), (ILocalizationLogger::LogTypes)type);
}

LanguageImpl* CurrentLanguage()
{
	return g_state.current;
}

IPluralityRule* DefaultRule()
{
	if (t_inSwitch)
		return t_switchRule;
	return g_state.current ? g_state.current->rule : NULL;
}

FormatterState& CurrentFormatterState()
{
	return g_state.current ? g_state.current->formatter : g_state.sharedFormatter;
}

std::string CurrentLanguageType()
{
	return g_state.current ? g_state.current->type : std::string();
}

Dictionary* CurrentDictionary()
{
	return g_state.dict;
}

bool DictTryLookupCurrent(const char* key, size_t len, String& out)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (!g_state.dict)
		return false;
	return g_state.dict->TryLookupIn(key, len, g_state.dict->CurrentIndex(), out);
}

String DictLookupCurrent(const char* key, size_t len)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (!g_state.dict)
	{
		if (!key || len == 0)
			return String();
		return String(key, (unsigned)len);
	}
	return g_state.dict->LookupIn(key, len, g_state.dict->CurrentIndex());
}

std::string IntToString(long long v)
{
	char buf[32];
	sprintf_s(buf, "%lld", v);
	return buf;
}
}  // namespace Impl

using namespace Impl;

// ---- ParameterTransforms (only so that Language::GetParameterTransforms has an object to return) -----------------
ParameterTransforms::ParameterTransforms(const char*) {}
ParameterTransforms::~ParameterTransforms() {}

// ---- Language ----------------------------------------------------------------------------------------------------
Language::Language(const char*, IPluralityRule*) {}
Language::~Language() {}

const char* Language::GetType() const
{
	return static_cast<const LanguageImpl*>(this)->type.c_str();
}

unsigned int Language::GetPluralForm(int nElements) const
{
	const IPluralityRule* rule = static_cast<const LanguageImpl*>(this)->rule;
	return rule ? rule->GetPluralForm(nElements) : 0;
}

IPluralityRule* Language::GetPluralityRule() const
{
	return static_cast<const LanguageImpl*>(this)->rule;
}

void Language::SetPluralityRule(IPluralityRule* pkPluralityRule)
{
	LanguageImpl* self = static_cast<LanguageImpl*>(this);
	if (self->rule == pkPluralityRule)
		return;
	DeleteRule(self->rule);
	self->rule = pkPluralityRule;
}

bool Language::Compare(const char* szString1, size_t lenString1, const char* szString2, size_t lenString2,
                       int& result) const
{
	// A locale-aware comparison for this language (SPEC 13: free; nothing calls it).
	std::wstring locale;
	const std::string& type = static_cast<const LanguageImpl*>(this)->type;
	for (size_t i = 0; i < type.size(); ++i)
		locale += (wchar_t)(type[i] == '_' ? '-' : (unsigned char)type[i]);
	if (!IsValidLocaleName(locale.c_str()))
		locale.clear();
	std::wstring a, b;
	if (szString1 && lenString1)
	{
		int n = MultiByteToWideChar(CP_UTF8, 0, szString1, (int)lenString1, NULL, 0);
		a.resize((size_t)n);
		if (n > 0)
			MultiByteToWideChar(CP_UTF8, 0, szString1, (int)lenString1, &a[0], n);
	}
	if (szString2 && lenString2)
	{
		int n = MultiByteToWideChar(CP_UTF8, 0, szString2, (int)lenString2, NULL, 0);
		b.resize((size_t)n);
		if (n > 0)
			MultiByteToWideChar(CP_UTF8, 0, szString2, (int)lenString2, &b[0], n);
	}
	const int r = CompareStringEx(locale.c_str(), 0, a.c_str(), (int)a.size(), b.c_str(), (int)b.size(), NULL, NULL, 0);
	if (r == 0)
	{
		result = a.compare(b);
		return true;
	}
	result = r - CSTR_EQUAL;
	return true;
}

const ParameterTransforms& Language::GetParameterTransforms() const
{
	static ParameterTransforms s_transforms("");
	return s_transforms;
}

// ---- Initialization ----------------------------------------------------------------------------------------------
bool Initialize(const wchar_t* wszIcuDatFile, Database::Connection& db, const char* szLanguagesTableName,
                const char* szLanguageType, bool bDisableFallbackLanguageSupport)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (g_state.initialized || !wszIcuDatFile || !IcuFileUsable(wszIcuDatFile))
		return false;
	g_state.initialized = true;
	return InitializeDictionary(db, szLanguagesTableName, szLanguageType, bDisableFallbackLanguageSupport);
}

bool Shutdown()
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	SetLogger(NULL);
	ShutdownDictionary();
	g_state.initialized = false;
	g_state.sharedFormatter = FormatterState();
	return true;
}

bool SetCurrentLanguage(const char* szType)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (!szType || !g_state.dict)
		return false;

	LanguageImpl* target = NULL;
	for (size_t i = 0; i < g_state.languages.size(); ++i)
	{
		if (g_state.languages[i]->type == szType)
		{
			target = g_state.languages[i];
			break;
		}
	}
	bool created = false;
	if (!target)
	{
		const int row = g_state.dict->FindLanguage(szType);
		if (row >= 0)
		{
			target = new LanguageImpl(szType, CreatePluralRule(g_state.dict->Row((size_t)row).pluralRule));
			created = true;
		}
	}

	// SPEC 5.2: the texts loaded by this switch use the rule of the language current so far, else the target's own.
	t_inSwitch = true;
	t_switchRule = g_state.current ? g_state.current->rule : (target ? target->rule : NULL);
	const bool switched = g_state.dict->SetCurrentLanguage(szType);
	t_inSwitch = false;
	t_switchRule = NULL;

	if (switched && target)
	{
		if (created)
			g_state.languages.push_back(target);
		g_state.current = target;
		return true;
	}
	if (created)
		delete target;
	LogErr(std::string("Could not set language to ") + szType + ".  No table exists for it in the dictionary.");
	return false;
}

const Language& GetCurrentLanguage()
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (g_state.current)
		return *g_state.current;
	return NoLanguage();
}

const StringDictionary& GetStringDictionary()
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (g_state.dict)
		return *g_state.dict;
	// No dictionary (SPEC 13: free): an empty one.
	static Dictionary s_empty;
	return s_empty;
}

String Lookup(const char* textKey)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (!g_state.dict)
		return String(textKey);  // SPEC 12.4
	return g_state.dict->Lookup(textKey);
}

bool ShutdownDictionary()
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	for (size_t i = 0; i < g_state.languages.size(); ++i)
		delete g_state.languages[i];
	g_state.languages.clear();
	g_state.current = NULL;
	delete g_state.dict;
	g_state.dict = NULL;
	return true;
}

bool InitializeDictionary(Database::Connection& db, const char* szLanguagesTableName, const char* szLanguageType,
                          bool bDisableFallbackLanguageSupport)
{
	std::lock_guard<std::recursive_mutex> guard(g_lock);
	if (g_state.dict)
	{
		LogWarning("Trying to initialize the string dictionary when it already exists o_0!");
		return false;
	}
	g_state.dict = new Dictionary(&db, szLanguagesTableName, bDisableFallbackLanguageSupport);
	if (SetCurrentLanguage(szLanguageType))
		return true;
	if (g_state.dict->Count() == 0)
	{
		LogWarning("No languages in string dictionary.");
		return false;
	}
	LogWarning("Falling back to an existing language.");
	const std::string first = g_state.dict->Row(0).type;
	return SetCurrentLanguage(first.c_str());
}

// ---- Logging -----------------------------------------------------------------------------------------------------
void SetLogger(ILocalizationLogger* pkLogger)
{
	ILocalizationLogger* old = g_state.logger;
	g_state.logger = pkLogger;
	if (old && old != pkLogger)
		delete old;
}

ILocalizationLogger* GetLogger()
{
	return g_state.logger;
}

void LogMessage(const char* szMessage)
{
	if (g_state.logger && szMessage)
		g_state.logger->Log(szMessage, ILocalizationLogger::TYPE_MESSAGE);
}

void LogWarning(const char* szWarning)
{
	if (g_state.logger && szWarning)
		g_state.logger->Log(szWarning, ILocalizationLogger::TYPE_WARNING);
}

void LogError(const char* szError)
{
	if (g_state.logger && szError)
		g_state.logger->Log(szError, ILocalizationLogger::TYPE_ERROR);
}
}  // namespace Localization
