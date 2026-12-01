// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The string dictionary over the localization database (SPEC 6). StringDictionary declares no data members, so the
// object the library hands out is this derived class, which carries the state (SPEC 2.3).
#pragma once

#include "loc_internal.h"

namespace Localization
{
namespace Impl
{
// One row of the languages table.
class DictLanguage : public StringDictionary::Language
{
public:
	std::string type;
	std::string name;
	int pluralRule;
};

class Dictionary : public StringDictionary
{
public:
	// Reads the languages table and prepares the lookup query (SPEC 6.1); logs its errors.
	Dictionary(Database::Connection* db, const char* table, bool disableFallback);
	// An empty dictionary with no languages and no database.
	Dictionary();
	~Dictionary();

	// Index of the first languages row with this Type, or -1.
	int FindLanguage(const char* type) const;
	size_t Count() const { return m_languages.size(); }
	const DictLanguage& Row(size_t i) const { return *m_languages[i]; }

	// SPEC 6.3: the query lookup in language index i. Found: true and `out` set.
	bool QueryLookup(const char* key, size_t len, unsigned langIndex, String& out) const;
	// SPEC 6.5 TryLookupLanguage.
	bool TryLookupIn(const char* key, size_t len, unsigned langIndex, String& out) const;
	// SPEC 6.5 LookupLanguage(k, len, i).
	String LookupIn(const char* key, size_t len, unsigned langIndex) const;
	// SPEC 6.4: switch the current index and rebuild the cache.
	bool SwitchTo(unsigned langIndex);
	void Rebuild() const;

	unsigned CurrentIndex() const { return m_current; }

private:
	Dictionary(const Dictionary&);
	Dictionary& operator=(const Dictionary&);

	Database::Connection* m_db;
	bool m_fallback;
	std::vector<DictLanguage*> m_languages;
	unsigned m_current;
	Database::Results* m_lookup;  // the prepared per-key lookup, or NULL

	mutable std::unordered_map<std::string, String> m_cache;
	mutable std::recursive_mutex m_lock;
};

// Builds the String of one LocalizedText row (SPEC 6.3).
String StringFromRow(const char* text, const char* gender, const char* plurality);
}  // namespace Impl
}  // namespace Localization
