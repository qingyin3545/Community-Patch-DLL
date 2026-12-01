// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Process-wide helpers: SQLite start-up, releasing held statements, and the per-connection locks.
#include "DbInternal.h"

#include <unordered_map>

namespace DbInternal
{
namespace
{
int InitializeSqliteOnce()
{
	return sqlite3_initialize();
}

// The lock table. It is allocated once and never freed, so it outlives every Connection, including ones that are
// destroyed while the process shuts down.
SRWLOCK g_tableLock = SRWLOCK_INIT;
std::unordered_map<const Database::Connection*, CRITICAL_SECTION*>* g_pLockTable = NULL;

CRITICAL_SECTION* FindLock(const Database::Connection* pConnection)
{
	CRITICAL_SECTION* pLock = NULL;
	AcquireSRWLockShared(&g_tableLock);
	if (g_pLockTable)
	{
		std::unordered_map<const Database::Connection*, CRITICAL_SECTION*>::const_iterator it =
		    g_pLockTable->find(pConnection);
		if (it != g_pLockTable->end())
			pLock = it->second;
	}
	ReleaseSRWLockShared(&g_tableLock);
	return pLock;
}
}  // namespace

void EnsureSqliteInitialized()
{
	// A function-local static is initialised exactly once, also when several threads arrive together.
	static const int s_iResult = InitializeSqliteOnce();
	(void)s_iResult;
}

void FinishHeldStatement(const Database::Connection* pConnection, sqlite3_stmt* pStmt)
{
	if (!pStmt)
		return;
	sqlite3* pDb = sqlite3_db_handle(pStmt);
	const int rc = sqlite3_finalize(pStmt);
	if (rc != SQLITE_OK && pConnection)
		pConnection->LogError(sqlite3_errmsg(pDb));
}

void RegisterConnection(const Database::Connection* pConnection)
{
	AcquireSRWLockExclusive(&g_tableLock);
	if (!g_pLockTable)
		g_pLockTable = new std::unordered_map<const Database::Connection*, CRITICAL_SECTION*>();
	CRITICAL_SECTION*& pLock = (*g_pLockTable)[pConnection];
	if (!pLock)
	{
		pLock = new CRITICAL_SECTION;
		InitializeCriticalSection(pLock);
	}
	ReleaseSRWLockExclusive(&g_tableLock);
}

void UnregisterConnection(const Database::Connection* pConnection)
{
	CRITICAL_SECTION* pLock = NULL;
	AcquireSRWLockExclusive(&g_tableLock);
	if (g_pLockTable)
	{
		std::unordered_map<const Database::Connection*, CRITICAL_SECTION*>::iterator it =
		    g_pLockTable->find(pConnection);
		if (it != g_pLockTable->end())
		{
			pLock = it->second;
			g_pLockTable->erase(it);
		}
	}
	ReleaseSRWLockExclusive(&g_tableLock);
	if (pLock)
	{
		DeleteCriticalSection(pLock);
		delete pLock;
	}
}

ConnectionGuard::ConnectionGuard(const Database::Connection* pConnection) : m_pLock(FindLock(pConnection))
{
	if (m_pLock)
		EnterCriticalSection(m_pLock);
}

ConnectionGuard::~ConnectionGuard()
{
	if (m_pLock)
		LeaveCriticalSection(m_pLock);
}
}  // namespace DbInternal
