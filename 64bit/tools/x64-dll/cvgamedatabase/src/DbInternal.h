// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Helpers shared by the library's source files. Nothing here is exported.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>

#include "CvGameDatabase.h"
#include "sqlite3.h"

namespace DbInternal
{
// Initialises SQLite once per process (the build omits SQLite's automatic initialisation).
void EnsureSqliteInitialized();

// A NULL-safe view of a C string: NULL becomes "".
inline const char* Text(const char* s)
{
	return s ? s : "";
}

// Finalizes a statement that a result held. When the statement's last run failed (and it was not reset since),
// SQLite reports that error from sqlite3_finalize; the connection then logs the message once as an error.
void FinishHeldStatement(const Database::Connection* pConnection, sqlite3_stmt* pStmt);

// Per-connection lock that serialises Count, ClearCountCache and Close (SPEC section 6). The Connection class has no
// room for it, so the locks live in a table keyed by the connection's address.
void RegisterConnection(const Database::Connection* pConnection);
void UnregisterConnection(const Database::Connection* pConnection);

class ConnectionGuard
{
public:
	explicit ConnectionGuard(const Database::Connection* pConnection);
	~ConnectionGuard();

private:
	ConnectionGuard(const ConnectionGuard&);
	ConnectionGuard& operator=(const ConnectionGuard&);

	CRITICAL_SECTION* m_pLock;
};
}  // namespace DbInternal
