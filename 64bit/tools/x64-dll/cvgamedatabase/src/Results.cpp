// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// Database::Results and Database::SingleResult: one prepared statement, its column list and its row values.
#include "DbInternal.h"

#include <stdlib.h>
#include <string.h>

using DbInternal::Text;

namespace Database
{
namespace
{
// The result's own copy of a column list (NULL stays NULL).
const char* CopyColumns(const char* szColumns)
{
	if (!szColumns)
		return NULL;
	const size_t len = strlen(szColumns);
	char* pCopy = static_cast<char*>(malloc(len + 1));
	if (pCopy)
		memcpy(pCopy, szColumns, len + 1);
	return pCopy;
}

void FreeColumns(const char* szColumns)
{
	free(const_cast<char*>(szColumns));
}

bool IsConstraintOrAbort(int rc)
{
	const int primary = rc & 0xFF;
	return primary == SQLITE_CONSTRAINT || primary == SQLITE_ABORT;
}

void LogRunError(const Command& command)
{
	if (!command.connection)
		return;
	command.connection->LogError(sqlite3_errmsg(sqlite3_db_handle(command.stmt)));
	const std::string message = std::string("While executing - '") + Text(sqlite3_sql(command.stmt)) + "'";
	command.connection->LogMessage(message.c_str());
}
}  // namespace

// ---- construction, columns, release ----------------------------------------------------------------------------

Results::Results(const char* szColumns) : m_Command(), m_szColumns(CopyColumns(szColumns)), m_bSingleQuery(false)
{
}

Results::Results(const Results& copy)
    : m_Command(copy.m_Command.connection, NULL), m_szColumns(CopyColumns(copy.m_szColumns)),
      m_bSingleQuery(copy.m_bSingleQuery)
{
	// The copy gets its own statement from the same SQL text, unbound and not stepped (SPEC 5.1).
	if (copy.m_Command.stmt)
	{
		sqlite3_stmt* pStmt = NULL;
		if (sqlite3_prepare_v2(sqlite3_db_handle(copy.m_Command.stmt), sqlite3_sql(copy.m_Command.stmt), -1, &pStmt,
		                       NULL) == SQLITE_OK)
		{
			m_Command.stmt = pStmt;
		}
	}
}

Results::~Results()
{
	Release();
}

const char* Results::GetColumns() const
{
	return m_szColumns ? m_szColumns : "*";
}

void Results::SetColumns(const char* szColumns)
{
	const char* szOld = m_szColumns;
	m_szColumns = CopyColumns(szColumns);
	FreeColumns(szOld);
}

void Results::Release()
{
	DbInternal::FinishHeldStatement(m_Command.connection, m_Command.stmt);
	m_Command.stmt = NULL;
	FreeColumns(m_szColumns);
	m_szColumns = NULL;
	m_hshColumnPositions.clear();
}

bool Results::SetCommand(Command& command)
{
	// The previous statement goes first; the column list stays.
	DbInternal::FinishHeldStatement(m_Command.connection, m_Command.stmt);
	m_Command = command;
	m_hshColumnPositions.clear();
	return true;
}

bool Results::SingleQuery() const
{
	return m_bSingleQuery;
}

void Results::SingleQuery(bool bSingle)
{
	m_bSingleQuery = bSingle;
}

// ---- running ---------------------------------------------------------------------------------------------------

bool Results::Step()
{
	if (!m_Command.stmt)
		return false;
	const int rc = sqlite3_step(m_Command.stmt);
	if (rc == SQLITE_ROW)
		return true;
	if (rc != SQLITE_DONE)
		LogRunError(m_Command);
	return false;
}

bool Results::Execute()
{
	if (!m_Command.stmt)
		return false;
	const int rc = sqlite3_step(m_Command.stmt);
	if (rc == SQLITE_DONE)
		return true;
	if (rc == SQLITE_ROW)
	{
		if (m_Command.connection)
		{
			m_Command.connection->LogWarning("A row was returned during an Execute command.");
			const std::string message =
			    std::string("While executing - '") + Text(sqlite3_sql(m_Command.stmt)) + "'";
			m_Command.connection->LogMessage(message.c_str());
		}
		return false;
	}
	LogRunError(m_Command);
	return false;
}

bool Results::TryExecute()
{
	if (!m_Command.stmt)
		return false;
	const int rc = sqlite3_step(m_Command.stmt);
	if (rc == SQLITE_DONE || IsConstraintOrAbort(rc))
		return true;
	if (rc == SQLITE_ROW)
	{
		if (m_Command.connection)
		{
			m_Command.connection->LogWarning("A row was returned during an Execute command.");
			const std::string message =
			    std::string("While executing - '") + Text(sqlite3_sql(m_Command.stmt)) + "'";
			m_Command.connection->LogMessage(message.c_str());
		}
		return false;
	}
	LogRunError(m_Command);
	return false;
}

bool Results::Reset()
{
	if (!m_Command.stmt)
		return false;
	// When the last run failed, sqlite3_reset reports it: then the bindings stay as they are.
	if (sqlite3_reset(m_Command.stmt) != SQLITE_OK)
		return false;
	sqlite3_clear_bindings(m_Command.stmt);
	return true;
}

bool Results::TryReset()
{
	if (!m_Command.stmt)
		return false;
	sqlite3_reset(m_Command.stmt);
	sqlite3_clear_bindings(m_Command.stmt);
	return true;
}

// ---- binding ---------------------------------------------------------------------------------------------------

bool Results::Bind(int idx, const char* szValue, int lenValue, bool bMakeCopy)
{
	if (!m_Command.stmt)
		return false;
	return sqlite3_bind_text(m_Command.stmt, idx, szValue, lenValue, bMakeCopy ? SQLITE_TRANSIENT : SQLITE_STATIC) ==
	       SQLITE_OK;
}

bool Results::Bind(int idx, const char* szValue, bool bMakeCopy)
{
	return Bind(idx, szValue, -1, bMakeCopy);
}

bool Results::Bind(int idx, const wchar_t* wszValue, int lenValue, bool bMakeCopy)
{
	if (!m_Command.stmt)
		return false;
	// The length counts UTF-16 code units; SQLite wants bytes.
	const int bytes = lenValue < 0 ? -1 : lenValue * static_cast<int>(sizeof(wchar_t));
	return sqlite3_bind_text16(m_Command.stmt, idx, wszValue, bytes, bMakeCopy ? SQLITE_TRANSIENT : SQLITE_STATIC) ==
	       SQLITE_OK;
}

bool Results::Bind(int idx, const wchar_t* wszValue, bool bMakeCopy)
{
	return Bind(idx, wszValue, -1, bMakeCopy);
}

bool Results::Bind(int idx, double dValue)
{
	return m_Command.stmt && sqlite3_bind_double(m_Command.stmt, idx, dValue) == SQLITE_OK;
}

bool Results::Bind(int idx, float fValue)
{
	return m_Command.stmt && sqlite3_bind_double(m_Command.stmt, idx, static_cast<double>(fValue)) == SQLITE_OK;
}

bool Results::Bind(int idx, int iValue)
{
	return m_Command.stmt && sqlite3_bind_int(m_Command.stmt, idx, iValue) == SQLITE_OK;
}

bool Results::Bind(int idx, __int64 iValue)
{
	return m_Command.stmt && sqlite3_bind_int64(m_Command.stmt, idx, iValue) == SQLITE_OK;
}

bool Results::BindNULL(int idx)
{
	return m_Command.stmt && sqlite3_bind_null(m_Command.stmt, idx) == SQLITE_OK;
}

// ---- columns ---------------------------------------------------------------------------------------------------

int Results::ColumnCount() const
{
	return m_Command.stmt ? sqlite3_column_count(m_Command.stmt) : 0;
}

const char* Results::ColumnName(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return NULL;
	return sqlite3_column_name(m_Command.stmt, iColumn);
}

const char* Results::ColumnTypeName(int iColumn)
{
	switch (ColumnType(iColumn))
	{
	case COLTYPE_INT:
		return "integer";
	case COLTYPE_FLOAT:
		return "float";
	case COLTYPE_TEXT:
		return "text";
	case COLTYPE_NULL:
		return "null";
	case COLTYPE_BOOL:
		return "boolean";
	default:
		return NULL;  // a blob has no name
	}
}

ColumnTypes Results::ColumnType(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return COLTYPE_NULL;
	const int type = sqlite3_column_type(m_Command.stmt, iColumn);
	if (type == SQLITE_INTEGER)
	{
		// An integer in a column declared exactly "boolean" (lower case) is a bool.
		const char* szDecl = sqlite3_column_decltype(m_Command.stmt, iColumn);
		if (szDecl && strcmp(szDecl, "boolean") == 0)
			return COLTYPE_BOOL;
	}
	return static_cast<ColumnTypes>(type);
}

bool Results::HasColumn(const char* szColumnName)
{
	return ColumnPosition(szColumnName) != -1;
}

int Results::ColumnPosition(const char* szColumnName)
{
	if (!m_Command.stmt || !szColumnName)
		return -1;
	if (m_hshColumnPositions.empty())
		HashColumnPositions();
	stdext::hash_map<std::string, int>::const_iterator it = m_hshColumnPositions.find(szColumnName);
	return it != m_hshColumnPositions.end() ? it->second : -1;
}

void Results::HashColumnPositions()
{
	m_hshColumnPositions.clear();
	const int n = ColumnCount();
	// A later column of the same name replaces an earlier one: the lookup finds the last.
	for (int i = 0; i < n; ++i)
	{
		const char* szName = sqlite3_column_name(m_Command.stmt, i);
		if (szName)
			m_hshColumnPositions[szName] = i;
	}
}

// ---- values by index -------------------------------------------------------------------------------------------

const char* Results::GetText(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return NULL;
	return reinterpret_cast<const char*>(sqlite3_column_text(m_Command.stmt, iColumn));
}

const wchar_t* Results::GetText16(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return NULL;
	return static_cast<const wchar_t*>(sqlite3_column_text16(m_Command.stmt, iColumn));
}

bool Results::GetBool(int iColumn)
{
	switch (ColumnType(iColumn))
	{
	case COLTYPE_INT:
	case COLTYPE_BOOL:
		return sqlite3_column_int64(m_Command.stmt, iColumn) != 0;
	case COLTYPE_TEXT:
	{
		const char* szText = GetText(iColumn);
		return szText && (szText[0] == 't' || szText[0] == 'T');
	}
	default:
		return false;  // a real, a blob or NULL
	}
}

int Results::GetInt(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return 0;
	return sqlite3_column_int(m_Command.stmt, iColumn);
}

__int64 Results::GetInt64(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return 0;
	return sqlite3_column_int64(m_Command.stmt, iColumn);
}

float Results::GetFloat(int iColumn)
{
	return static_cast<float>(GetDouble(iColumn));
}

double Results::GetDouble(int iColumn)
{
	if (iColumn < 0 || iColumn >= ColumnCount())
		return 0.0;
	return sqlite3_column_double(m_Command.stmt, iColumn);
}

void Results::GetValue(int iColumn, bool& bValue)
{
	bValue = GetInt(iColumn) != 0;
}

void Results::GetValue(int iColumn, int& iValue)
{
	iValue = GetInt(iColumn);
}

void Results::GetValue(int iColumn, __int64& iValue)
{
	iValue = GetInt64(iColumn);
}

void Results::GetValue(int iColumn, float& fValue)
{
	fValue = GetFloat(iColumn);
}

void Results::GetValue(int iColumn, double& dValue)
{
	dValue = GetDouble(iColumn);
}

void Results::GetValue(int iColumn, const char*& zValue)
{
	zValue = GetText(iColumn);
}

void Results::GetValue(int iColumn, const wchar_t*& wszValue)
{
	wszValue = GetText16(iColumn);
}

// ---- values by column name -------------------------------------------------------------------------------------

const char* Results::GetText(const char* szColumn)
{
	return GetText(ColumnPosition(szColumn));
}

const wchar_t* Results::GetText16(const char* szColumn)
{
	return GetText16(ColumnPosition(szColumn));
}

bool Results::GetBool(const char* szColumn)
{
	return GetBool(ColumnPosition(szColumn));
}

int Results::GetInt(const char* szColumn)
{
	return GetInt(ColumnPosition(szColumn));
}

__int64 Results::GetInt64(const char* szColumn)
{
	return GetInt64(ColumnPosition(szColumn));
}

float Results::GetFloat(const char* szColumn)
{
	return GetFloat(ColumnPosition(szColumn));
}

double Results::GetDouble(const char* szColumn)
{
	return GetDouble(ColumnPosition(szColumn));
}

void Results::GetValue(const char* szColumn, bool& bValue)
{
	GetValue(ColumnPosition(szColumn), bValue);
}

void Results::GetValue(const char* szColumn, int& iValue)
{
	GetValue(ColumnPosition(szColumn), iValue);
}

void Results::GetValue(const char* szColumn, __int64& iValue)
{
	GetValue(ColumnPosition(szColumn), iValue);
}

void Results::GetValue(const char* szColumn, float& fValue)
{
	GetValue(ColumnPosition(szColumn), fValue);
}

void Results::GetValue(const char* szColumn, double& dValue)
{
	GetValue(ColumnPosition(szColumn), dValue);
}

void Results::GetValue(const char* szColumn, const char*& zValue)
{
	GetValue(ColumnPosition(szColumn), zValue);
}

void Results::GetValue(const char* szColumn, const wchar_t*& wszValue)
{
	GetValue(ColumnPosition(szColumn), wszValue);
}

// ---- memory ----------------------------------------------------------------------------------------------------

void* Results::operator new(size_t tSize)
{
	return malloc(tSize ? tSize : 1);
}

void Results::operator delete(void* pMem)
{
	free(pMem);
}

// ---- SingleResult ----------------------------------------------------------------------------------------------

SingleResult::SingleResult(const char* szColumns) : Results(szColumns)
{
	SingleQuery(true);
}
}  // namespace Database
