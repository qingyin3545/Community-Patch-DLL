// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The string dictionary (SPEC 6): the languages table, the lookup of a text key in a language with or without the
// fallback through LanguagePriorities (SPEC 3.3), and the cache of the current language's texts.
#include "loc_dictionary.h"

namespace Localization
{
namespace Impl
{
namespace
{
const char* const kLookupWithFallback =
    "SELECT LocalizedText.Text, LocalizedText.Gender, LocalizedText.Plurality FROM LocalizedText "
    "LEFT OUTER JOIN LanguagePriorities ON LanguagePriorities.LanguageSet = ? "
    "AND LanguagePriorities.Language = LocalizedText.Language "
    "WHERE LocalizedText.Tag = ? ORDER BY LanguagePriorities.Priority DESC LIMIT 1";

const char* const kLookupNoFallback =
    "SELECT Text, Gender, Plurality FROM LocalizedText WHERE Language = ? AND Tag = ?";

// Every row with its priority in the language set (the cache rebuild with fallback).
const char* const kAllRowsWithPriority =
    "SELECT LocalizedText.Tag, LocalizedText.Text, LocalizedText.Gender, LocalizedText.Plurality, "
    "LanguagePriorities.Priority FROM LocalizedText "
    "LEFT OUTER JOIN LanguagePriorities ON LanguagePriorities.LanguageSet = ? "
    "AND LanguagePriorities.Language = LocalizedText.Language";

const char* const kAllTags = "SELECT DISTINCT Tag FROM LocalizedText";

const char* const kRowsOfLanguage =
    "SELECT Tag, Text, Gender, Plurality FROM LocalizedText WHERE Language = ?";

std::string TextOrEmpty(const char* s) { return s ? std::string(s) : std::string(); }

// A LocalizedText row kept while the cache is rebuilt.
struct PendingRow
{
	PendingRow() : hasPriority(false), priority(0), textNull(true), genderNull(true), pluralityNull(true) {}
	bool hasPriority;
	int priority;
	bool textNull, genderNull, pluralityNull;
	std::string text, gender, plurality;
};

void Fill(PendingRow& row, const char* text, const char* gender, const char* plurality)
{
	row.textNull = text == NULL;
	row.genderNull = gender == NULL;
	row.pluralityNull = plurality == NULL;
	row.text = TextOrEmpty(text);
	row.gender = TextOrEmpty(gender);
	row.plurality = TextOrEmpty(plurality);
}

String StringFromPending(const PendingRow& row)
{
	return StringFromRow(row.textNull ? NULL : row.text.c_str(), row.genderNull ? NULL : row.gender.c_str(),
	                     row.pluralityNull ? NULL : row.plurality.c_str());
}
}  // namespace

String StringFromRow(const char* text, const char* gender, const char* plurality)
{
	String result(text);
	if (plurality)
		result.SetPlurality(plurality, strlen(plurality));
	if (gender)
		result.SetGender(gender, strlen(gender));
	return result;
}

Dictionary::Dictionary(Database::Connection* db, const char* table, bool disableFallback)
    : m_db(db), m_fallback(!disableFallback), m_current(0), m_lookup(NULL)
{
	const char* tableName = table ? table : "";
	if (m_db->Count(tableName) <= 0)
	{
		const char* err = m_db->ErrorMessage();
		LogErr(std::string("Languages table not found or is empty. ") + (err ? err : ""));
	}
	else
	{
		Database::Results rows;
		if (!m_db->SelectAll(rows, tableName))
		{
			const char* err = m_db->ErrorMessage();
			LogErr(std::string("Failed to enumerate languages table (") + tableName + "). " + (err ? err : ""));
		}
		else
		{
			while (rows.Step())
			{
				DictLanguage* lang = new DictLanguage();
				lang->type = TextOrEmpty(rows.GetText("Type"));
				lang->name = TextOrEmpty(rows.GetText("Name"));
				lang->pluralRule = rows.GetText("PluralRule") ? rows.GetInt("PluralRule") : 0;
				m_languages.push_back(lang);
			}
		}
	}

	Database::Results* lookup = new Database::Results();
	if (m_db->Execute(*lookup, m_fallback ? kLookupWithFallback : kLookupNoFallback))
		m_lookup = lookup;
	else
	{
		delete lookup;
		LogErr("Failed to generate Localized Text Lookup query.");
	}
}

Dictionary::Dictionary() : m_db(NULL), m_fallback(false), m_current(0), m_lookup(NULL) {}

Dictionary::~Dictionary()
{
	if (m_lookup)
	{
		m_lookup->Release();
		delete m_lookup;
	}
	for (size_t i = 0; i < m_languages.size(); ++i)
		delete m_languages[i];
}

int Dictionary::FindLanguage(const char* type) const
{
	if (!type)
		return -1;
	for (size_t i = 0; i < m_languages.size(); ++i)
	{
		if (m_languages[i]->type == type)
			return (int)i;
	}
	return -1;
}

bool Dictionary::QueryLookup(const char* key, size_t len, unsigned langIndex, String& out) const
{
	std::lock_guard<std::recursive_mutex> guard(m_lock);
	if (!key || langIndex >= m_languages.size() || !m_lookup)
		return false;
	// Both queries take the language type first and the tag second.
	const std::string& type = m_languages[langIndex]->type;
	m_lookup->Reset();
	m_lookup->Bind(1, type.c_str(), (int)type.size());
	m_lookup->Bind(2, key, (int)len);
	bool found = false;
	if (m_lookup->Step())
	{
		PendingRow row;
		Fill(row, m_lookup->GetText(0), m_lookup->GetText(1), m_lookup->GetText(2));
		m_lookup->Reset();
		out = StringFromPending(row);
		found = true;
	}
	else
		m_lookup->Reset();
	return found;
}

bool Dictionary::TryLookupIn(const char* key, size_t len, unsigned langIndex, String& out) const
{
	std::lock_guard<std::recursive_mutex> guard(m_lock);
	if (!key)
		return false;
	if (langIndex == m_current && !m_cache.empty())
	{
		std::unordered_map<std::string, String>::const_iterator it = m_cache.find(std::string(key, len));
		if (it == m_cache.end())
			return false;
		out = it->second;
		return true;
	}
	return QueryLookup(key, len, langIndex, out);
}

String Dictionary::LookupIn(const char* key, size_t len, unsigned langIndex) const
{
	if (!key || len == 0)
		return String();
	String found;
	if (TryLookupIn(key, len, langIndex, found))
		return found;
	return String(key, (unsigned)len);
}

bool Dictionary::SwitchTo(unsigned langIndex)
{
	std::lock_guard<std::recursive_mutex> guard(m_lock);
	if (langIndex >= m_languages.size())
		return false;
	m_current = langIndex;
	Rebuild();
	return true;
}

void Dictionary::Rebuild() const
{
	std::lock_guard<std::recursive_mutex> guard(m_lock);
	m_cache.clear();
	if (!m_db || m_current >= m_languages.size())
		return;
	const std::string& type = m_languages[m_current]->type;

	// The chosen row of every tag (empty when the tag has no row in this language and fallback is off).
	std::unordered_map<std::string, PendingRow> chosen;
	std::vector<std::string> order;  // tags in first-seen order
	std::unordered_map<std::string, bool> seen;

	if (m_fallback)
	{
		Database::Results rows;
		if (m_db->Execute(rows, kAllRowsWithPriority))
		{
			rows.Bind(1, type.c_str(), (int)type.size());
			while (rows.Step())
			{
				const std::string tag = TextOrEmpty(rows.GetText(0));
				const char* prio = rows.GetText(4);
				const bool hasPrio = prio != NULL;
				const int priority = hasPrio ? rows.GetInt(4) : 0;
				std::unordered_map<std::string, PendingRow>::iterator it = chosen.find(tag);
				if (it == chosen.end())
				{
					PendingRow& row = chosen[tag];
					row.hasPriority = hasPrio;
					row.priority = priority;
					Fill(row, rows.GetText(1), rows.GetText(2), rows.GetText(3));
					order.push_back(tag);
				}
				else
				{
					PendingRow& row = it->second;
					const bool better = hasPrio && (!row.hasPriority || priority > row.priority);
					if (better)
					{
						row.hasPriority = true;
						row.priority = priority;
						Fill(row, rows.GetText(1), rows.GetText(2), rows.GetText(3));
					}
				}
			}
			rows.Release();
		}
		for (size_t i = 0; i < order.size(); ++i)
			m_cache[order[i]] = StringFromPending(chosen[order[i]]);
	}
	else
	{
		{
			Database::Results rows;
			if (m_db->Execute(rows, kRowsOfLanguage))
			{
				rows.Bind(1, type.c_str(), (int)type.size());
				while (rows.Step())
				{
					const std::string tag = TextOrEmpty(rows.GetText(0));
					if (chosen.find(tag) != chosen.end())
						continue;
					PendingRow& row = chosen[tag];
					Fill(row, rows.GetText(1), rows.GetText(2), rows.GetText(3));
				}
				rows.Release();
			}
		}
		Database::Results tags;
		if (m_db->Execute(tags, kAllTags))
		{
			while (tags.Step())
			{
				const std::string tag = TextOrEmpty(tags.GetText(0));
				if (m_cache.find(tag) != m_cache.end())
					continue;
				std::unordered_map<std::string, PendingRow>::const_iterator it = chosen.find(tag);
				if (it != chosen.end())
					m_cache[tag] = StringFromPending(it->second);
				else
					m_cache[tag] = String(tag.c_str(), (unsigned)tag.size());
			}
			tags.Release();
		}
	}
}

// ---- the published members ---------------------------------------------------------------------------------------
namespace
{
const Dictionary& Self(const StringDictionary* d) { return *static_cast<const Dictionary*>(d); }
Dictionary& SelfMutable(const StringDictionary* d)
{
	return const_cast<Dictionary&>(*static_cast<const Dictionary*>(d));
}
}  // namespace
}  // namespace Impl

using Impl::Self;
using Impl::SelfMutable;

const char* StringDictionary::Language::GetType() const
{
	return static_cast<const Impl::DictLanguage*>(this)->type.c_str();
}

const char* StringDictionary::Language::GetDisplayName() const
{
	return static_cast<const Impl::DictLanguage*>(this)->name.c_str();
}

int StringDictionary::Language::GetPluralityRule() const
{
	return static_cast<const Impl::DictLanguage*>(this)->pluralRule;
}

String StringDictionary::Lookup(const char* szTextKey) const
{
	if (!szTextKey)
		return String();
	return Self(this).LookupIn(szTextKey, strlen(szTextKey), Self(this).CurrentIndex());
}

String StringDictionary::Lookup(const char* szTextKey, unsigned int lenTextKey) const
{
	return Self(this).LookupIn(szTextKey, lenTextKey, Self(this).CurrentIndex());
}

bool StringDictionary::TryLookup(const char* szTextKey, unsigned int lenTextKey, String& output) const
{
	return Self(this).TryLookupIn(szTextKey, lenTextKey, Self(this).CurrentIndex(), output);
}

String StringDictionary::LookupLanguage(const char* szTextKey, unsigned int uiLanguageIndex) const
{
	if (!szTextKey)
		return String();
	return Self(this).LookupIn(szTextKey, strlen(szTextKey), uiLanguageIndex);
}

String StringDictionary::LookupLanguage(const char* szTextKey, unsigned int lenTextKey, unsigned int uiLanguageIndex) const
{
	return Self(this).LookupIn(szTextKey, lenTextKey, uiLanguageIndex);
}

bool StringDictionary::TryLookupLanguage(const char* szTextKey, unsigned int lenTextKey, unsigned int uiLanguageIndex,
                                         String& output) const
{
	return Self(this).TryLookupIn(szTextKey, lenTextKey, uiLanguageIndex, output);
}

bool StringDictionary::HasKey(const char* szTextKey, unsigned int lenTextKey) const
{
	return HasKey(szTextKey, lenTextKey, Self(this).CurrentIndex());
}

bool StringDictionary::HasKey(const char* szTextKey, unsigned int lenTextKey, unsigned int uiLanguageIndex) const
{
	String found;
	return Self(this).QueryLookup(szTextKey, lenTextKey, uiLanguageIndex, found);
}

unsigned int StringDictionary::GetCurrentLanguageIndex() const
{
	return Self(this).CurrentIndex();
}

bool StringDictionary::SetCurrentLanguage(unsigned int idx)
{
	return SelfMutable(this).SwitchTo(idx);
}

bool StringDictionary::SetCurrentLanguage(const char* szLanguageType)
{
	const int idx = Self(this).FindLanguage(szLanguageType);
	if (idx < 0)
		return false;
	return SelfMutable(this).SwitchTo((unsigned)idx);
}

size_t StringDictionary::GetLanguageCount() const
{
	return Self(this).Count();
}

const char* StringDictionary::GetLanguageType(unsigned int idx) const
{
	if (idx >= Self(this).Count())
		return "";
	return Self(this).Row(idx).type.c_str();
}

const char* StringDictionary::GetLanguageDisplayName(unsigned int idx) const
{
	if (idx >= Self(this).Count())
		return "";
	return Self(this).Row(idx).name.c_str();
}

const StringDictionary::Language& StringDictionary::GetLanguage(unsigned int idx) const
{
	static Impl::DictLanguage s_none;
	if (idx >= Self(this).Count())
		return s_none;
	return Self(this).Row(idx);
}

void StringDictionary::NotifyDatabaseUpdated() const
{
	Self(this).Rebuild();
}
}  // namespace Localization
