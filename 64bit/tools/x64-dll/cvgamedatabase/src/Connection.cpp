// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Database::Connection: one SQLite database handle plus the row-count memory, the logger and the memory report.
#include "DbInternal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vector>

using DbInternal::Text;

namespace Database
{
namespace
{
// Longest SQL text the selection members form (SPEC 4.5): anything beyond is cut off.
const size_t kMaxFormedSql = 1023;

// Busy handler installed by Open (SPEC 4.2): logs a warning before each retry, gives up after the 31st message.
int WaitWhileBusy(void* pContext, int iAttempt)
{
	const Connection* pConnection = static_cast<const Connection*>(pContext);
	char szMessage[96];
	snprintf(szMessage, sizeof(szMessage), "Database is busy. Sleeping for 2 ms... (%d) attempt(s).", iAttempt);
	pConnection->LogWarning(szMessage);
	if (iAttempt >= 30)
		return 0;
	Sleep(2);
	return 1;
}

// Doubles every single quote: the form used for table names and text values in the selection members.
std::string DoubleQuotes(const char* s)
{
	std::string out;
	for (const char* p = Text(s); *p; ++p)
	{
		out += *p;
		if (*p == '\'')
			out += '\'';
	}
	return out;
}

// Wraps an identifier in double quotes for SQL the library writes itself.
std::string QuoteIdentifier(const std::string& name)
{
	std::string out = "\"";
	for (size_t i = 0; i < name.size(); ++i)
	{
		out += name[i];
		if (name[i] == '"')
			out += '"';
	}
	return out + "\"";
}

// Puts a text into single quotes for SQL the library writes itself.
std::string QuoteLiteral(const std::string& text)
{
	return "'" + DoubleQuotes(text.c_str()) + "'";
}

// Builds "select <cols> from <table'> <tail>", cut to kMaxFormedSql bytes.
std::string FormSelect(const Results& kResults, const char* szTable, const std::string& tail)
{
	std::string sql = "select ";
	sql += Text(kResults.GetColumns());
	sql += " from ";
	sql += DoubleQuotes(szTable);
	sql += " ";
	sql += tail;
	if (sql.size() > kMaxFormedSql)
		sql.resize(kMaxFormedSql);
	return sql;
}

const char* LimitClause(const Results& kResults)
{
	return kResults.SingleQuery() ? "LIMIT 1" : "";
}

int StatusCurrent(int op, int* pHighest)
{
	int iCurrent = 0;
	int iHighest = 0;
	sqlite3_status(op, &iCurrent, &iHighest, 0);
	if (pHighest)
		*pHighest = iHighest;
	return iCurrent;
}

// Figures in the memory report are plain non-negative integers.
long long Figure(int value)
{
	return value < 0 ? 0 : value;
}

// One foreign key column pair of a table, as PRAGMA foreign_key_list reports it.
struct ForeignKey
{
	std::string parentTable;
	std::string childColumn;
	std::string parentColumn;
	bool bParentColumnGiven;
};

// Reads all rows of a one-statement query into a list of text rows. Returns false when the query fails; the SQLite
// message is then the connection's current error.
bool ReadRows(sqlite3* pDb, const std::string& sql, std::vector<std::vector<std::string> >& rows,
              std::vector<std::vector<bool> >& nulls)
{
	sqlite3_stmt* pStmt = NULL;
	if (sqlite3_prepare_v2(pDb, sql.c_str(), -1, &pStmt, NULL) != SQLITE_OK)
		return false;
	if (!pStmt)
		return true;
	int rc;
	while ((rc = sqlite3_step(pStmt)) == SQLITE_ROW)
	{
		const int n = sqlite3_column_count(pStmt);
		std::vector<std::string> row;
		std::vector<bool> rowNulls;
		for (int i = 0; i < n; ++i)
		{
			const unsigned char* t = sqlite3_column_text(pStmt, i);
			row.push_back(t ? reinterpret_cast<const char*>(t) : "");
			rowNulls.push_back(t == NULL);
		}
		rows.push_back(row);
		nulls.push_back(rowNulls);
	}
	if (rc != SQLITE_DONE)
	{
		sqlite3_finalize(pStmt);
		return false;
	}
	return sqlite3_finalize(pStmt) == SQLITE_OK;
}

// The column a foreign key without an explicit parent column refers to: the parent's primary key.
std::string PrimaryKeyColumn(sqlite3* pDb, const std::string& parentTable)
{
	std::vector<std::vector<std::string> > rows;
	std::vector<std::vector<bool> > nulls;
	if (ReadRows(pDb, "PRAGMA table_info(" + QuoteLiteral(parentTable) + ")", rows, nulls))
	{
		// table_info columns: cid, name, type, notnull, dflt_value, pk
		for (size_t r = 0; r < rows.size(); ++r)
		{
			if (rows[r].size() > 5 && rows[r][5] == "1")
				return rows[r][1];
		}
	}
	return "rowid";
}
}  // namespace

// ---- construction, Open, Close -------------------------------------------------------------------------------

Connection::Connection() : m_db(NULL)
{
	DbInternal::EnsureSqliteInitialized();
	DbInternal::RegisterConnection(this);
}

Connection::Connection(const char* filename, int flags) : Connection()
{
	Open(filename, flags);
}

Connection::~Connection()
{
	Close();
	DbInternal::UnregisterConnection(this);
	// The logger is deleted by m_pkDatabaseLogger's destructor, after the database is closed.
}

bool Connection::Open(const char* filename, int flags)
{
	DbInternal::ConnectionGuard guard(this);
	// A connection that is already open is not closed first: the earlier handle stays open (SPEC 4.1).
	sqlite3* pDb = NULL;
	const int rc = sqlite3_open_v2(filename ? filename : ":memory:", &pDb, flags, NULL);
	// On failure SQLite may still hand back a handle that carries the error; it is kept until Close.
	m_db = pDb;
	if (rc != SQLITE_OK)
	{
		LogError(ErrorMessage());
		return false;
	}
	sqlite3_busy_handler(m_db, WaitWhileBusy, this);
	return true;
}

void Connection::Close()
{
	DbInternal::ConnectionGuard guard(this);
	if (!m_db)
		return;
	ClearCountCache();
	// Every statement still prepared on the connection goes, including those that live results hold.
	sqlite3_stmt* pStmt;
	while ((pStmt = sqlite3_next_stmt(m_db, NULL)) != NULL)
		sqlite3_finalize(pStmt);
	sqlite3_close(m_db);
	m_db = NULL;
}

// ---- transactions and savepoints -----------------------------------------------------------------------------

void Connection::BeginTransaction()
{
	Execute("SAVEPOINT _");
}

void Connection::EndTransaction()
{
	Execute("RELEASE _");
}

void Connection::RollbackTransaction()
{
	Execute("ROLLBACK");
}

void Connection::BeginDeferredTransaction()
{
	Execute("BEGIN DEFERRED");
}

void Connection::BeginImmediateTransaction()
{
	Execute("BEGIN IMMEDIATE");
}

void Connection::BeginExclusiveTransaction()
{
	Execute("BEGIN EXCLUSIVE");
}

void Connection::CommitTransaction()
{
	Execute("COMMIT");
}

bool Connection::SetSavePoint(const char* savePoint)
{
	const std::string sql = std::string("SAVEPOINT ") + Text(savePoint);
	return Execute(sql.c_str());
}

bool Connection::RollbackToSavePoint(const char* savePoint)
{
	const std::string sql = std::string("ROLLBACK TO ") + Text(savePoint);
	return Execute(sql.c_str());
}

// ---- row counts ------------------------------------------------------------------------------------------------

int Connection::Count(const char* tableName, bool bCache)
{
	DbInternal::ConnectionGuard guard(this);
	if (!m_db)
	{
		LogError(ErrorMessage());
		return -1;
	}
	const std::string key = Text(tableName);

	// A remembered value is used while the most recent change count is 0 (SPEC 4.3).
	std::tr1::unordered_map<std::string, int>::const_iterator remembered = m_hshCountValues.find(key);
	if (remembered != m_hshCountValues.end() && sqlite3_changes(m_db) == 0)
		return remembered->second;

	sqlite3_stmt* pStmt = NULL;
	bool bHeld = false;
	std::tr1::unordered_map<std::string, sqlite3_stmt*>::const_iterator held = m_hshCountStatements.find(key);
	if (held != m_hshCountStatements.end())
	{
		pStmt = held->second;
		bHeld = true;
	}
	else
	{
		const std::string sql = "select count(*) from " + key;
		if (sqlite3_prepare_v2(m_db, sql.c_str(), -1, &pStmt, NULL) != SQLITE_OK || !pStmt)
		{
			LogError(ErrorMessage());
			return -1;
		}
	}

	int iCount = -1;
	const int rc = sqlite3_step(pStmt);
	if (rc == SQLITE_ROW)
		iCount = sqlite3_column_int(pStmt, 0);
	else
		LogError(ErrorMessage());

	if (bHeld)
		sqlite3_reset(pStmt);
	else if (bCache && iCount >= 0)
	{
		sqlite3_reset(pStmt);
		m_hshCountStatements[key] = pStmt;
	}
	else
		sqlite3_finalize(pStmt);

	if (iCount >= 0)
		m_hshCountValues[key] = iCount;
	return iCount;
}

void Connection::ClearCountCache()
{
	DbInternal::ConnectionGuard guard(this);
	for (std::tr1::unordered_map<std::string, sqlite3_stmt*>::iterator it = m_hshCountStatements.begin();
	     it != m_hshCountStatements.end(); ++it)
	{
		sqlite3_finalize(it->second);
	}
	m_hshCountStatements.clear();
	m_hshCountValues.clear();
}

// ---- selection -------------------------------------------------------------------------------------------------

bool Connection::SelectAt(Results& kResults, const char* tableName, int rowID)
{
	char szTail[64];
	snprintf(szTail, sizeof(szTail), "where ROWID = %d LIMIT 1", rowID);
	const std::string sql = FormSelect(kResults, tableName, szTail);
	return Execute(kResults, sql.c_str());
}

bool Connection::SelectAt(Results& kResults, const char* tableName, const char* columnName, const char* value)
{
	const std::string quoted = value ? "'" + DoubleQuotes(value) + "'" : std::string("NULL");
	const std::string tail =
	    std::string("where ") + Text(columnName) + " = " + quoted + " " + LimitClause(kResults);
	const std::string sql = FormSelect(kResults, tableName, tail);
	return Execute(kResults, sql.c_str());
}

bool Connection::SelectAt(Results& kResults, const char* tableName, const char* columnName, int value)
{
	char szValue[32];
	snprintf(szValue, sizeof(szValue), "%d", value);
	const std::string tail =
	    std::string("where ") + Text(columnName) + " = " + szValue + " " + LimitClause(kResults);
	const std::string sql = FormSelect(kResults, tableName, tail);
	return Execute(kResults, sql.c_str());
}

bool Connection::SelectAt(Results& kResults, const char* tableName, const char* columnName, double value)
{
	// SQLite's own "%!.15g": 15 significant digits, always a decimal point or an exponent (SPEC 7, D1).
	char* szValue = sqlite3_mprintf("%!.15g", value);
	const std::string tail =
	    std::string("where ") + Text(columnName) + " = " + Text(szValue) + " " + LimitClause(kResults);
	sqlite3_free(szValue);
	const std::string sql = FormSelect(kResults, tableName, tail);
	return Execute(kResults, sql.c_str());
}

bool Connection::SelectAll(Results& kResults, const char* tableName)
{
	const std::string sql = FormSelect(kResults, tableName, LimitClause(kResults));
	return Execute(kResults, sql.c_str());
}

bool Connection::SelectWhere(Results& kResults, const char* tableName, const char* condition)
{
	const std::string tail = std::string("where ") + Text(condition) + " " + LimitClause(kResults);
	const std::string sql = FormSelect(kResults, tableName, tail);
	return Execute(kResults, sql.c_str());
}

// ---- running SQL -----------------------------------------------------------------------------------------------

bool Connection::Execute(Results& kResults, const char* szCommand, int lenCommand) const
{
	const std::string inQuery = std::string("In Query - ") + Text(szCommand);
	if (!m_db)
	{
		LogError(ErrorMessage());
		LogMessage(inQuery.c_str());
		return false;
	}
	sqlite3_stmt* pStmt = NULL;
	if (sqlite3_prepare_v2(m_db, szCommand, lenCommand, &pStmt, NULL) != SQLITE_OK)
	{
		LogError(ErrorMessage());
		LogMessage(inQuery.c_str());
		return false;
	}
	if (!pStmt)
	{
		// The text held no statement (empty, blanks, a comment): no SQLite error, only the query is reported.
		LogMessage(inQuery.c_str());
		return false;
	}
	Command command(this, pStmt);
	kResults.SetCommand(command);
	if (!kResults.SingleQuery())
		return true;
	return kResults.Step();
}

bool Connection::Execute(const char* szCommand, int lenCommand) const
{
	if (!m_db)
	{
		LogError(ErrorMessage());
		return false;
	}
	sqlite3_stmt* pStmt = NULL;
	if (sqlite3_prepare_v2(m_db, szCommand, lenCommand, &pStmt, NULL) != SQLITE_OK)
	{
		LogError(ErrorMessage());
		return false;
	}
	if (!pStmt)
		return false;
	int rc;
	while ((rc = sqlite3_step(pStmt)) == SQLITE_ROW)
	{
	}
	if (rc != SQLITE_DONE)
		LogError(ErrorMessage());
	// sqlite3_finalize reports the failure of the last run again: a run failure is logged twice (SPEC 3).
	const int rcFinal = sqlite3_finalize(pStmt);
	if (rcFinal != SQLITE_OK)
		LogError(ErrorMessage());
	return rc == SQLITE_DONE && rcFinal == SQLITE_OK;
}

bool Connection::ExecuteMultiple(const char* szCommands, int lenCommands) const
{
	if (!m_db)
	{
		LogError(ErrorMessage());
		return false;
	}
	const char* pNext = Text(szCommands);
	const char* const pEnd = lenCommands >= 0 ? pNext + lenCommands : NULL;
	for (;;)
	{
		int iRemaining = -1;
		if (pEnd)
		{
			if (pNext >= pEnd)
				return true;
			iRemaining = static_cast<int>(pEnd - pNext);
		}
		else if (*pNext == '\0')
			return true;

		sqlite3_stmt* pStmt = NULL;
		const char* pTail = NULL;
		if (sqlite3_prepare_v2(m_db, pNext, iRemaining, &pStmt, &pTail) != SQLITE_OK)
		{
			LogError(ErrorMessage());
			return false;
		}
		if (pStmt)
		{
			int rc;
			while ((rc = sqlite3_step(pStmt)) == SQLITE_ROW)
			{
			}
			if (rc != SQLITE_DONE)
				LogError(ErrorMessage());
			const int rcFinal = sqlite3_finalize(pStmt);
			if (rcFinal != SQLITE_OK)
				LogError(ErrorMessage());
			if (rc != SQLITE_DONE || rcFinal != SQLITE_OK)
				return false;
		}
		// Stop when SQLite consumed nothing more (only blanks or comments were left).
		if (!pTail || pTail <= pNext)
			return true;
		pNext = pTail;
	}
}

int Connection::TotalChanges() const
{
	// SQLite's "changes" of the most recent INSERT, UPDATE or DELETE, not the running total (SPEC 4.8).
	return m_db ? sqlite3_changes(m_db) : 0;
}

void Connection::Analyze() const
{
	if (!m_db)
		return;
	if (sqlite3_exec(m_db, "ANALYZE", NULL, NULL, NULL) != SQLITE_OK)
		LogError(ErrorMessage());
}

void Connection::Vacuum() const
{
	if (!m_db)
		return;
	if (sqlite3_exec(m_db, "VACUUM", NULL, NULL, NULL) != SQLITE_OK)
		LogError(ErrorMessage());
}

// ---- statement information -------------------------------------------------------------------------------------

int Connection::StatementCount() const
{
	if (!m_db)
		return 0;
	int n = 0;
	for (sqlite3_stmt* p = sqlite3_next_stmt(m_db, NULL); p; p = sqlite3_next_stmt(m_db, p))
		++n;
	return n;
}

bool Connection::SetBusyTimeout(int ms)
{
	if (!m_db)
		return false;
	return sqlite3_busy_timeout(m_db, ms) == SQLITE_OK;
}

const char* Connection::StatementSQL(int index) const
{
	if (!m_db || index < 0)
		return NULL;
	// SQLite lists the most recently prepared statement first, which is index 0.
	int i = 0;
	for (sqlite3_stmt* p = sqlite3_next_stmt(m_db, NULL); p; p = sqlite3_next_stmt(m_db, p), ++i)
	{
		if (i == index)
			return sqlite3_sql(p);
	}
	return NULL;
}

// ---- logging ---------------------------------------------------------------------------------------------------

void Connection::SetLogger(IDatabaseLogger* pkLogger)
{
	// The connection owns the logger; replacing it deletes the previous one.
	m_pkDatabaseLogger.reset(pkLogger);
}

void Connection::LogMessage(const char* szMessage) const
{
	if (m_pkDatabaseLogger.get())
		m_pkDatabaseLogger->Log(szMessage, IDatabaseLogger::TYPE_MESSAGE);
}

void Connection::LogWarning(const char* szWarning) const
{
	if (m_pkDatabaseLogger.get())
		m_pkDatabaseLogger->Log(szWarning, IDatabaseLogger::TYPE_WARNING);
}

void Connection::LogError(const char* szError) const
{
	if (m_pkDatabaseLogger.get())
		m_pkDatabaseLogger->Log(szError, IDatabaseLogger::TYPE_ERROR);
}

// ---- memory report ---------------------------------------------------------------------------------------------

const char* Connection::CalculateMemoryStats()
{
	int iMallocMax = 0, iPageMax = 0, iScratchMax = 0;
	const int iMalloc = StatusCurrent(SQLITE_STATUS_MEMORY_USED, &iMallocMax);
	const int iPage = StatusCurrent(SQLITE_STATUS_PAGECACHE_USED, &iPageMax);
	const int iScratch = StatusCurrent(SQLITE_STATUS_SCRATCH_USED, &iScratchMax);

	int iLookaside = 0, iLookasideMax = 0;
	if (m_db)
		sqlite3_db_status(m_db, SQLITE_DBSTATUS_LOOKASIDE_USED, &iLookaside, &iLookasideMax, 0);

	int iPageOverflowMax = 0, iScratchOverflowMax = 0;
	const int iPageOverflow = StatusCurrent(SQLITE_STATUS_PAGECACHE_OVERFLOW, &iPageOverflowMax);
	const int iScratchOverflow = StatusCurrent(SQLITE_STATUS_SCRATCH_OVERFLOW, &iScratchOverflowMax);

	int iLargestMalloc = 0, iLargestPage = 0, iLargestScratch = 0;
	StatusCurrent(SQLITE_STATUS_MALLOC_SIZE, &iLargestMalloc);
	StatusCurrent(SQLITE_STATUS_PAGECACHE_SIZE, &iLargestPage);
	StatusCurrent(SQLITE_STATUS_SCRATCH_SIZE, &iLargestScratch);

	const int iStatements = StatementCount();

	// The wording is this library's own; only the 16 figures and their order are fixed (SPEC 4.12). Labels must
	// not contain digits.
	char szReport[1024];
	snprintf(szReport, sizeof(szReport),
	         "\n[SQLite memory report]\n"
	         "heap bytes, now / peak: %lld / %lld\n"
	         "page cache, now / peak: %lld / %lld\n"
	         "lookaside slots of this connection, now / peak: %lld / %lld\n"
	         "scratch, now / peak: %lld / %lld\n"
	         "page cache spill, now / peak: %lld / %lld\n"
	         "scratch spill, now / peak: %lld / %lld\n"
	         "biggest request, heap: %lld\n"
	         "biggest request, page cache: %lld\n"
	         "biggest request, scratch: %lld\n"
	         "prepared statements held: %lld\n"
	         "[end of report]",
	         Figure(iMalloc), Figure(iMallocMax), Figure(iPage), Figure(iPageMax), Figure(iLookaside),
	         Figure(iLookasideMax), Figure(iScratch), Figure(iScratchMax), Figure(iPageOverflow),
	         Figure(iPageOverflowMax), Figure(iScratchOverflow), Figure(iScratchOverflowMax), Figure(iLargestMalloc),
	         Figure(iLargestPage), Figure(iLargestScratch), Figure(iStatements));
	m_strMemoryStats = szReport;
	LogMessage(m_strMemoryStats.c_str());
	return m_strMemoryStats.c_str();
}

// ---- foreign keys ----------------------------------------------------------------------------------------------

bool Connection::ValidateFKConstraints(bool bAllowNULL) const
{
	(void)bAllowNULL;  // has no effect (SPEC 4.13)
	LogMessage("Validating Foreign Key Constraints...");
	if (!m_db)
		return false;

	std::vector<std::vector<std::string> > tableRows;
	std::vector<std::vector<bool> > tableNulls;
	if (!ReadRows(m_db, "SELECT name FROM sqlite_master WHERE type = 'table' ORDER BY rowid", tableRows, tableNulls))
	{
		LogError(ErrorMessage());
		LogMessage("Failed Validation.");
		return false;
	}

	bool bPassed = true;
	for (size_t t = 0; t < tableRows.size(); ++t)
	{
		const std::string& table = tableRows[t][0];

		// PRAGMA foreign_key_list columns: id, seq, table, from, to, on_update, on_delete, match
		std::vector<std::vector<std::string> > keyRows;
		std::vector<std::vector<bool> > keyNulls;
		ReadRows(m_db, "PRAGMA foreign_key_list(" + QuoteLiteral(table) + ")", keyRows, keyNulls);
		std::vector<ForeignKey> keys;
		for (size_t k = 0; k < keyRows.size(); ++k)
		{
			if (keyRows[k].size() < 5)
				continue;
			ForeignKey key;
			key.parentTable = keyRows[k][2];
			key.childColumn = keyRows[k][3];
			key.parentColumn = keyRows[k][4];
			key.bParentColumnGiven = !keyNulls[k][4];
			keys.push_back(key);
		}

		for (size_t k = 0; k < keys.size(); ++k)
		{
			const ForeignKey& key = keys[k];
			const std::string parentColumn =
			    key.bParentColumnGiven ? key.parentColumn : PrimaryKeyColumn(m_db, key.parentTable);
			const std::string child = "c." + QuoteIdentifier(key.childColumn);
			const std::string parent = "p." + QuoteIdentifier(parentColumn);
			// Every non-NULL child value without an equal parent value, in the child table's row order.
			const std::string sql = "SELECT " + child + " FROM " + QuoteIdentifier(table) + " AS c LEFT JOIN " +
			                        QuoteIdentifier(key.parentTable) + " AS p ON " + child + " = " + parent +
			                        " WHERE " + child + " IS NOT NULL AND " + parent + " IS NULL ORDER BY c.rowid";

			sqlite3_stmt* pStmt = NULL;
			bool bChecked = sqlite3_prepare_v2(m_db, sql.c_str(), -1, &pStmt, NULL) == SQLITE_OK && pStmt;
			if (bChecked)
			{
				int rc;
				while ((rc = sqlite3_step(pStmt)) == SQLITE_ROW)
				{
					const unsigned char* value = sqlite3_column_text(pStmt, 0);
					const std::string message = "Invalid Reference on " + table + "." + key.childColumn + " - \"" +
					                            (value ? reinterpret_cast<const char*>(value) : "") +
					                            "\" does not exist in " + key.parentTable;
					LogError(message.c_str());
					bPassed = false;
				}
				bChecked = rc == SQLITE_DONE;
				if (!bChecked)
				{
					// Keep the step's message for the report below: finalize would only repeat it.
					const std::string error = Text(ErrorMessage());
					sqlite3_finalize(pStmt);
					const std::string failure = "Failure to check references for foreign key " + table + "(" +
					                            key.childColumn + ").";
					LogError(failure.c_str());
					LogError(error.c_str());
					LogMessage("Failed Validation.");
					return false;
				}
				sqlite3_finalize(pStmt);
			}
			else
			{
				const std::string failure =
				    "Failure to check references for foreign key " + table + "(" + key.childColumn + ").";
				LogError(failure.c_str());
				LogError(ErrorMessage());
				LogMessage("Failed Validation.");
				return false;
			}
		}
	}

	LogMessage(bPassed ? "Passed Validation." : "Failed Validation.");
	return bPassed;
}

// ---- memory, internals, errors ---------------------------------------------------------------------------------

void* Connection::operator new(size_t tSize)
{
	return malloc(tSize ? tSize : 1);
}

void Connection::operator delete(void* pMem)
{
	free(pMem);
}

sqlite3* Connection::GetSQLite3() const
{
	return m_db;
}

int Connection::ErrorCode() const
{
	return m_db ? sqlite3_errcode(m_db) : -1;
}

const char* Connection::ErrorMessage() const
{
	return m_db ? sqlite3_errmsg(m_db) : NULL;
}
}  // namespace Database
