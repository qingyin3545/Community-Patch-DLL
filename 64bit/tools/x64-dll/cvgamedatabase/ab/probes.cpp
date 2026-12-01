// Black-box probes of single behaviours of the CvGameDatabase library.
//
// Built like dbquery.cpp (layout-agnostic: placement new into large buffers, exported members only) and linked against
// the reference library or a candidate. Each probe runs in its own process, so a probe that crashes one library ends
// only that probe: run_ab.py records the exit code next to the output and compares both.
//
// Usage: probes --list                          (one probe name per line)
//        probes <scratch dir> <output file> <probe name>
// Every probe makes its own files in the scratch dir (pass an empty one). Output is deterministic text.
#define CvGameDatabaseAPI __declspec(dllimport)
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include <string>
#include "CvGameDatabase.h"

using namespace Database;

namespace
{
FILE* g_out;
std::string g_scratch;

void P(const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_out, fmt, ap);
	va_end(ap);
	fflush(g_out);
}

std::string Q(const char* s)
{
	if (!s)
		return "<NULL>";
	std::string o = "\"";
	for (const unsigned char* p = (const unsigned char*)s; *p; ++p)
	{
		if (*p == '"' || *p == '\\') { o += '\\'; o += (char)*p; }
		else if (*p == '\n') o += "\\n";
		else if (*p == '\r') o += "\\r";
		else if (*p == '\t') o += "\\t";
		else if (*p < 0x20 || *p >= 0x7F) { char t[8]; sprintf(t, "\\x%02x", *p); o += t; }
		else o += (char)*p;
	}
	return o + "\"";
}

std::string QW(const wchar_t* s)
{
	if (!s)
		return "<NULL>";
	std::string o = "w\"";
	for (const wchar_t* p = s; *p; ++p)
	{
		if (*p >= 0x20 && *p < 0x7F && *p != '"' && *p != '\\') o += (char)*p;
		else { char t[12]; sprintf(t, "\\u%04x", (unsigned)*p); o += t; }
	}
	return o + "\"";
}

// The memory-statistics report is compared by its figures, not by its text (SPEC.md 4.12): the number of figures
// (runs of decimal digits) and the last one, the prepared-statement count. The other figures differ between libraries.
bool g_bInMemStats = false;  // set by the probes around each CalculateMemoryStats call

std::string Figures(const char* s)
{
	if (!s)
		return "<NULL>";
	int n = 0;
	long long last = -1, cur = 0;
	bool in = false;
	for (const char* p = s;; ++p)
	{
		if (*p >= '0' && *p <= '9')
		{
			cur = (in ? cur * 10 : 0) + (*p - '0');
			in = true;
		}
		else
		{
			if (in)
			{
				++n;
				last = cur;
			}
			in = false;
		}
		if (!*p)
			break;
	}
	char t[64];
	sprintf(t, "figures=%d statements=%lld", n, last);
	return t;
}

const char* MemStats(Connection* c)
{
	g_bInMemStats = true;
	const char* m = c->CalculateMemoryStats();
	g_bInMemStats = false;
	return m;
}

unsigned FB(float f) { unsigned u; memcpy(&u, &f, 4); return u; }
unsigned long long DB(double d) { unsigned long long u; memcpy(&u, &d, 8); return u; }

class TestLogger : public IDatabaseLogger
{
public:
	explicit TestLogger(int id = 0) : m_id(id) {}
	virtual ~TestLogger() { P("  LOG logger %d deleted\n", m_id); }
	virtual void Log(const char* szMessage, LogTypes eType)
	{
		if (g_bInMemStats)
			P("  LOG%d[%d] (memory statistics) %s\n", (int)eType, m_id, Figures(szMessage).c_str());
		else
			P("  LOG%d[%d] %s\n", (int)eType, m_id, Q(szMessage).c_str());
	}

private:
	int m_id;
};

struct alignas(64) Buf
{
	unsigned char b[4096];
};

struct Conn
{
	Buf buf;
	Connection* c;
	Conn() { memset(&buf, 0xCD, sizeof(buf)); c = ::new (static_cast<void*>(&buf)) Connection(); }
	~Conn() { c->~Connection(); }
	Connection* operator->() { return c; }
};

struct Res
{
	Buf buf;
	Results* r;
	explicit Res(const char* cols = NULL, bool single = false)
	{
		memset(&buf, 0xCD, sizeof(buf));
		if (single)
			r = ::new (static_cast<void*>(&buf)) SingleResult(cols);
		else
			r = ::new (static_cast<void*>(&buf)) Results(cols);
	}
	~Res() { r->~Results(); }
	Results* operator->() { return r; }
	Results& operator*() { return *r; }
};

const int RWC = OPEN_READWRITE | OPEN_CREATE;
const int RWCF = OPEN_READWRITE | OPEN_CREATE | OPEN_FULLMUTEX;

std::string File(const char* name)
{
	std::string p = g_scratch + "\\" + name;
	DeleteFileA(p.c_str());
	return p;
}

void Err(Connection* c, const char* what)
{
	P("  %s: err=%d msg=%s\n", what, c->ErrorCode(), Q(c->ErrorMessage()).c_str());
}

// Opens a fresh scratch database with a logger and the tables t1(a INTEGER, b TEXT) (3 rows) and t2(x) (empty).
void OpenScratch(Conn& c, const char* name, int loggerId = 0)
{
	const std::string f = File(name);
	const bool ok = c->Open(f.c_str(), RWCF);
	c->SetLogger(new TestLogger(loggerId));
	const bool e = c->ExecuteMultiple(
	    "CREATE TABLE t1(a INTEGER, b TEXT); INSERT INTO t1 VALUES (1, 'one'); INSERT INTO t1 VALUES (2, 'two'); "
	    "INSERT INTO t1 VALUES (3, 'three'); CREATE TABLE t2(x);");
	P("  scratch %s open=%d setup=%d\n", name, ok ? 1 : 0, e ? 1 : 0);
}

void Rows(Results& r)
{
	int n = 0;
	while (r.Step())
	{
		P("  row%d", n++);
		for (int i = 0; i < r.ColumnCount(); ++i)
			P(" %s=%s", Q(r.ColumnName(i)).c_str(), Q(r.GetText(i)).c_str());
		P("\n");
	}
	P("  rows=%d\n", n);
}

// ---- probes ------------------------------------------------------------------------------------------------------

void open_null()
{
	Conn c;
	const bool ok = c->Open(NULL, RWC);
	P(" Open(NULL, RW|CREATE)=%d\n", ok ? 1 : 0);
	Err(c.c, "after open");
	const bool cr = c->Execute("CREATE TABLE t(a)");
	const bool in = c->Execute("INSERT INTO t VALUES (1)");
	const int n = c->Count("t", false);
	P(" create=%d insert=%d count=%d\n", cr ? 1 : 0, in ? 1 : 0, n);
	Res r;
	c->Execute(*r, "PRAGMA database_list");
	Rows(*r);
}

void sqlite_build()
{
	Conn c;
	c->Open(NULL, RWC);
	Res r;
	c->Execute(*r, "SELECT sqlite_version(), sqlite_source_id()");
	Rows(*r);
	c->Execute(*r, "PRAGMA compile_options");
	Rows(*r);
	c->Execute(*r, "PRAGMA temp_store");
	Rows(*r);
	c->Execute("CREATE TEMP TABLE tt(a)");
	c->Execute(*r, "PRAGMA temp_store_directory");
	Rows(*r);
}

void unopened_errors()
{
	Conn c;
	P(" ErrorCode=%d ErrorMessage=%s TotalChanges=%d\n", c->ErrorCode(), Q(c->ErrorMessage()).c_str(),
	  c->TotalChanges());
}
void unopened_count()
{
	Conn c;
	c->SetLogger(new TestLogger);
	const int u1 = c->Count("t", true);
	const int u2 = c->Count("t", false);
	P(" Count=%d,%d\n", u1, u2);
}
void unopened_execute()
{
	Conn c;
	c->SetLogger(new TestLogger);
	P(" Execute(sql)=%d\n", c->Execute("SELECT 1") ? 1 : 0);
}
void unopened_execute_results()
{
	Conn c;
	c->SetLogger(new TestLogger);
	Res r;
	const bool e = c->Execute(*r, "SELECT 1");
	P(" Execute(R, sql)=%d cols=%d\n", e ? 1 : 0, r->ColumnCount());
}
void unopened_executemultiple()
{
	Conn c;
	c->SetLogger(new TestLogger);
	P(" ExecuteMultiple=%d\n", c->ExecuteMultiple("SELECT 1; SELECT 2") ? 1 : 0);
}
void unopened_selectall()
{
	Conn c;
	c->SetLogger(new TestLogger);
	Res r;
	P(" SelectAll=%d\n", c->SelectAll(*r, "t") ? 1 : 0);
}
void unopened_transactions()
{
	Conn c;
	c->SetLogger(new TestLogger);
	c->BeginTransaction();
	c->EndTransaction();
	c->CommitTransaction();
	P(" SetSavePoint=%d\n", c->SetSavePoint("s") ? 1 : 0);
	P(" done\n");
}
void unopened_analyze_vacuum()
{
	Conn c;
	c->SetLogger(new TestLogger);
	c->Analyze();
	c->Vacuum();
	P(" done\n");
}
void unopened_close()
{
	Conn c;
	c->SetLogger(new TestLogger);
	c->Close();
	c->Close();
	P(" done ErrorCode=%d\n", c->ErrorCode());
}
void unopened_memstats()
{
	Conn c;
	c->SetLogger(new TestLogger);
	const char* m = MemStats(c.c);
	P(" returned %s\n", Figures(m).c_str());
}
void unopened_statementcount()
{
	Conn c;
	P(" StatementCount=%d\n", c->StatementCount());
}
void unopened_statementsql()
{
	Conn c;
	P(" StatementSQL(0)=%s\n", Q(c->StatementSQL(0)).c_str());
}
void unopened_busytimeout()
{
	Conn c;
	c->SetLogger(new TestLogger);
	P(" SetBusyTimeout=%d\n", c->SetBusyTimeout(10) ? 1 : 0);
}
void unopened_validatefk()
{
	Conn c;
	c->SetLogger(new TestLogger);
	P(" ValidateFKConstraints=%d\n", c->ValidateFKConstraints(true) ? 1 : 0);
}

void reopen_without_close()
{
	Conn c;
	OpenScratch(c, "reopen_a.db");
	const std::string fb = File("reopen_b.db");
	const bool ok = c->Open(fb.c_str(), RWC);
	P(" second Open=%d\n", ok ? 1 : 0);
	P(" Count(t1) after second open=%d\n", c->Count("t1", false));
	P(" create in second=%d\n", c->Execute("CREATE TABLE only_b(a)") ? 1 : 0);
	Res r;
	c->Execute(*r, "SELECT name FROM sqlite_master ORDER BY name");
	Rows(*r);
	r->Release();
	const std::string fa = g_scratch + "\\reopen_a.db";
	P(" first file deletable while the connection is open on the second=%d\n", DeleteFileA(fa.c_str()) ? 1 : 0);
	c->Close();
	P(" first file deletable after Close=%d\n", DeleteFileA(fa.c_str()) ? 1 : 0);
	P(" second file deletable after Close=%d\n", DeleteFileA(fb.c_str()) ? 1 : 0);
}

void open_flags0_logger()
{
	Conn c;
	c->SetLogger(new TestLogger);
	const std::string f = File("flags0.db");
	P(" Open(file, 0)=%d\n", c->Open(f.c_str(), 0) ? 1 : 0);
	Err(c.c, "after open");
	P(" Open(file, OPEN_CREATE)=%d\n", c->Open(f.c_str(), OPEN_CREATE) ? 1 : 0);
	Err(c.c, "after open");
	P(" Open(missing, OPEN_READWRITE)=%d\n", c->Open(f.c_str(), OPEN_READWRITE) ? 1 : 0);
	Err(c.c, "after open");
	P(" Execute after the failed open=%d\n", c->Execute("SELECT 1") ? 1 : 0);
	c->Close();
	Err(c.c, "after close");
}

void reset_failure_bindings()
{
	Conn c;
	OpenScratch(c, "reset_fail.db");
	c->Execute("CREATE TABLE u(a UNIQUE)");
	Res r;
	c->Execute(*r, "INSERT INTO u VALUES (?1)");
	r->Bind(1, 7);
	P(" first insert=%d\n", r->Execute() ? 1 : 0);
	P(" reset=%d\n", r->Reset() ? 1 : 0);
	r->Bind(1, 7);
	P(" duplicate insert=%d\n", r->Execute() ? 1 : 0);
	P(" Reset after the failed step=%d\n", r->Reset() ? 1 : 0);
	P(" insert again without binding=%d\n", r->Execute() ? 1 : 0);
	r->Reset();
	r->Bind(1, 8);
	P(" insert 8=%d\n", r->Execute() ? 1 : 0);
	r->Reset();
	r->Bind(1, 8);
	P(" duplicate 8=%d\n", r->Execute() ? 1 : 0);
	P(" TryReset after the failed step=%d\n", r->TryReset() ? 1 : 0);
	P(" insert again without binding=%d\n", r->Execute() ? 1 : 0);
	r->Release();
	Res q;
	c->Execute(*q, "SELECT quote(a) FROM u ORDER BY rowid");
	Rows(*q);
}

void single_release_flag()
{
	Conn c;
	OpenScratch(c, "single_release.db");
	Res r("a", true);
	const bool ok = c->SelectAll(*r, "t1");
	P(" SingleResult(\"a\") SelectAll=%d a=%d\n", ok ? 1 : 0, r->GetInt(0));
	r->Release();
	P(" after Release: SingleQuery=%d columns=%s cols=%d statements=%d\n", r->SingleQuery() ? 1 : 0,
	  Q(r->GetColumns()).c_str(), r->ColumnCount(), c->StatementCount());
	const bool ok2 = c->SelectAll(*r, "t1");
	P(" SelectAll again=%d cols=%d b=%s\n", ok2 ? 1 : 0, r->ColumnCount(), Q(r->GetText("b")).c_str());
}

void select_long()
{
	Conn c;
	OpenScratch(c, "select_long.db");
	const int lens[] = {900, 990, 1000, 1001, 1010, 1100, 2000};
	for (int k = 0; k < 7; ++k)
	{
		// "a = 2 OR a = 1" padded with spaces to the given length: valid wherever it is cut.
		std::string cond = "a = 2 OR a = 1";
		cond.resize((size_t)lens[k], ' ');
		Res r;
		const bool ok = c->SelectWhere(*r, "t1", cond.c_str());
		int rows = 0;
		while (ok && r->Step())
			++rows;
		const char* sql = c->StatementCount() > 0 ? c->StatementSQL(0) : NULL;
		P(" condition of %d bytes: ok=%d rows=%d statement length=%d\n", (int)cond.size(), ok ? 1 : 0, rows,
		  sql ? (int)strlen(sql) : -1);
	}
}

void select_long_error()
{
	Conn c;
	OpenScratch(c, "select_long_error.db");
	std::string col(600, 'x');
	Res r;
	const bool ok = c->SelectAt(*r, "t1", col.c_str(), 1);
	P(" SelectAt with a 600-byte unknown column name: ok=%d\n", ok ? 1 : 0);
}

void execute_results_len()
{
	Conn c;
	OpenScratch(c, "exec_len.db");
	Res r;
	const bool e0 = c->Execute(*r, "SELECT 1234", 0);
	P(" Execute(R, 'SELECT 1234', 0)=%d\n", e0 ? 1 : 0);
	const bool e8 = c->Execute(*r, "SELECT 1234", 8);
	const bool s8 = e8 && r->Step();
	P(" Execute(R, 'SELECT 1234', 8)=%d step=%d v=%d sql=%s\n", e8 ? 1 : 0, s8 ? 1 : 0, r->GetInt(0),
	  Q(c->StatementSQL(0)).c_str());
	const bool e3 = c->Execute(*r, "SELECT 1234", 3);
	P(" Execute(R, 'SELECT 1234', 3)=%d\n", e3 ? 1 : 0);
	Res s(NULL, true);
	const bool es = c->Execute(*s, "SELECT a FROM t1 ORDER BY a; garbage", 27);
	P(" SingleResult Execute(len 27)=%d a=%d sql=%s\n", es ? 1 : 0, s->GetInt(0), Q(c->StatementSQL(0)).c_str());
}

void close_forgets_counts()
{
	Conn c;
	OpenScratch(c, "forget_a.db");
	P(" Count(t1,true) on the first file=%d\n", c->Count("t1", true));
	c->Close();
	const std::string fb = File("forget_b.db");
	P(" open second=%d\n", c->Open(fb.c_str(), RWC) ? 1 : 0);
	const bool e1 = c->ExecuteMultiple("CREATE TABLE t1(a); INSERT INTO t1 VALUES (9); CREATE TABLE t2(x); DELETE FROM t2 WHERE 0");
	P(" setup=%d changes=%d\n", e1 ? 1 : 0, c->TotalChanges());
	P(" Count(t1,true) on the second file=%d\n", c->Count("t1", true));
}

void close_twice()
{
	Conn c;
	OpenScratch(c, "close_twice.db");
	c->Close();
	Err(c.c, "after first close");
	c->Close();
	Err(c.c, "after second close");
	P(" reopen=%d\n", c->Open(g_scratch.append("\\close_twice.db").c_str(), OPEN_READWRITE) ? 1 : 0);
	P(" count after reopen=%d\n", c->Count("t1", false));
}

void close_with_live_results()
{
	Conn c;
	OpenScratch(c, "close_live.db");
	// Never destroyed: after Close its statement may be gone.
	static Buf leak;
	Results* r = ::new (static_cast<void*>(&leak)) Results();
	const bool e = c->Execute(*r, "SELECT a FROM t1");
	const bool s = r->Step();
	P(" execute held=%d step=%d\n", e ? 1 : 0, s ? 1 : 0);
	P(" statements before close=%d\n", c->StatementCount());
	c->Close();
	Err(c.c, "after close");
	const std::string f = g_scratch + "\\close_live.db";
	P(" file deletable after close=%d\n", DeleteFileA(f.c_str()) ? 1 : 0);
}

void release_forgets_columns()
{
	Conn c;
	OpenScratch(c, "release_cols.db");
	Res r("b");
	P(" columns=%s\n", Q(r->GetColumns()).c_str());
	const bool s1 = c->SelectAll(*r, "t1");
	P(" selectall=%d cols=%d\n", s1 ? 1 : 0, r->ColumnCount());
	r->Release();
	P(" after Release columns=%s cols=%d\n", Q(r->GetColumns()).c_str(), r->ColumnCount());
	const bool s2 = c->SelectAll(*r, "t1");
	P(" selectall again=%d cols=%d\n", s2 ? 1 : 0, r->ColumnCount());
	r->Release();
	r->Release();
	P(" release twice ok\n");
}

void setcolumns_null_empty()
{
	Conn c;
	OpenScratch(c, "setcols.db");
	Res r("");
	P(" Results(\"\") columns=%s\n", Q(r->GetColumns()).c_str());
	P(" selectall=%d\n", c->SelectAll(*r, "t1") ? 1 : 0);
	r->SetColumns(NULL);
	P(" SetColumns(NULL) columns=%s\n", Q(r->GetColumns()).c_str());
	r->SetColumns("a, b");
	P(" SetColumns(\"a, b\") columns=%s\n", Q(r->GetColumns()).c_str());
	char buf[16];
	strcpy(buf, "a");
	r->SetColumns(buf);
	strcpy(buf, "zzz");
	P(" SetColumns copies its argument: columns=%s\n", Q(r->GetColumns()).c_str());
	Res s(NULL, true);
	P(" SingleResult(NULL) columns=%s sq=%d\n", Q(s->GetColumns()).c_str(), s->SingleQuery() ? 1 : 0);
}

void copy_constructor()
{
	Conn c;
	OpenScratch(c, "copy.db");
	Res r("a, b");
	c->Execute(*r, "SELECT a, b FROM t1 ORDER BY a");
	r->Step();
	P(" source first row a=%d\n", r->GetInt(0));
	P(" statements before copy=%d\n", c->StatementCount());
	{
		Buf b;
		Results* k = ::new (static_cast<void*>(&b)) Results(*r);
		P(" statements after copy=%d\n", c->StatementCount());
		P(" copy columns=%s sq=%d cols=%d\n", Q(k->GetColumns()).c_str(), k->SingleQuery() ? 1 : 0, k->ColumnCount());
		const bool ks = k->Step();
		P(" copy step=%d a=%d (source a=%d)\n", ks ? 1 : 0, k->GetInt(0), r->GetInt(0));
		P(" copy position(b)=%d\n", k->ColumnPosition("b"));
		k->~Results();
	}
	P(" statements after copy destroyed=%d\n", c->StatementCount());
	{
		Res bound;
		c->Execute(*bound, "SELECT ?1");
		bound->Bind(1, 5);
		bound->SingleQuery(true);
		Buf b;
		Results* k = ::new (static_cast<void*>(&b)) Results(*bound);
		const bool ks = k->Step();
		P(" copy of bound: sq=%d step=%d type=%d text=%s\n", k->SingleQuery() ? 1 : 0, ks ? 1 : 0,
		  (int)k->ColumnType(0), Q(k->GetText(0)).c_str());
		k->~Results();
	}
	{
		Res empty;
		Buf b;
		Results* k = ::new (static_cast<void*>(&b)) Results(*empty);
		P(" copy of unprepared: columns=%s cols=%d\n", Q(k->GetColumns()).c_str(), k->ColumnCount());
		P(" copy of unprepared: step=%d\n", k->Step() ? 1 : 0);
		k->~Results();
	}
}

void count_stale()
{
	Conn c;
	OpenScratch(c, "count_stale.db");
	const int k0 = c->Count("t1", true);
	P(" Count(t1,true)=%d changes=%d\n", k0, c->TotalChanges());
	c->Execute("INSERT INTO t1 VALUES (4, 'four')");
	const int chi = c->TotalChanges();
	P(" after insert (changes=%d): Count(t1,true)=%d\n", chi, c->Count("t1", true));
	c->Execute("INSERT INTO t1 VALUES (5, 'five')");
	c->Execute("DELETE FROM t2 WHERE 0");
	const int ch = c->TotalChanges();
	const int k1 = c->Count("t1", true);
	const int k2 = c->Count("t1", false);
	P(" after insert + delete of 0 rows (changes=%d): Count(t1,true)=%d Count(t1,false)=%d\n", ch, k1, k2);
	P(" Count(t2,false)=%d (never counted)\n", c->Count("t2", false));
	c->ClearCountCache();
	P(" after ClearCountCache: Count(t1,false)=%d\n", c->Count("t1", false));
	c->Execute("INSERT INTO t1 VALUES (6, 'six')");
	c->Execute("DELETE FROM t2 WHERE 0");
	P(" uncached value remembered too: Count(t1,false)=%d\n", c->Count("t1", false));
	c->Execute("INSERT INTO t2 VALUES (1)");
	P(" after a change elsewhere: Count(t1,true)=%d\n", c->Count("t1", true));
	P(" statements held=%d\n", c->StatementCount());
	for (int i = 0; i < c->StatementCount(); ++i)
		P("  sql[%d]=%s\n", i, Q(c->StatementSQL(i)).c_str());
	c->ClearCountCache();
	P(" statements after ClearCountCache=%d\n", c->StatementCount());
}

void count_unquoted()
{
	Conn c;
	OpenScratch(c, "count_unquoted.db");
	P(" Count(\"t1 WHERE a > 1\",true)=%d\n", c->Count("t1 WHERE a > 1", true));
	P(" Count(\"t1 WHERE a > 1\",false)=%d\n", c->Count("t1 WHERE a > 1", false));
	P(" Count(\"[t1]\")=%d\n", c->Count("[t1]", false));
	P(" Count(\"no such\")=%d\n", c->Count("no such", false));
	P(" Count(\"\")=%d\n", c->Count("", false));
}

void totalchanges_semantics()
{
	Conn c;
	OpenScratch(c, "changes.db");
	P(" after setup=%d\n", c->TotalChanges());
	c->Execute("INSERT INTO t2 VALUES (1), (2), (3)");
	P(" after 3-row insert=%d\n", c->TotalChanges());
	c->Execute("SELECT * FROM t1");
	P(" after select=%d\n", c->TotalChanges());
	c->Execute("UPDATE t2 SET x = x WHERE x > 1");
	P(" after 2-row update=%d\n", c->TotalChanges());
	c->Execute("UPDATE t2 SET x = 0 WHERE 0");
	P(" after 0-row update=%d\n", c->TotalChanges());
	c->Execute("CREATE TABLE t3(a)");
	P(" after create=%d\n", c->TotalChanges());
	c->Execute("DELETE FROM t2");
	P(" after delete all=%d\n", c->TotalChanges());
	c->Close();
	P(" after close=%d\n", c->TotalChanges());
}

void select_sql_text()
{
	Conn c;
	OpenScratch(c, "select_sql.db");
	for (int single = 0; single < 2; ++single)
	{
		P(" single=%d\n", single);
		{ Res r(NULL, single != 0); P("  SelectAll(No'Such)=%d\n", c->SelectAll(*r, "No'Such") ? 1 : 0); }
		{ Res r("a, b", single != 0); P("  SelectAll(NoSuch) cols=a, b: %d\n", c->SelectAll(*r, "NoSuch") ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectAt(NoSuch, rowid 7)=%d\n", c->SelectAt(*r, "NoSuch", 7) ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectAt(NoSuch, Type, O'Brien)=%d\n", c->SelectAt(*r, "NoSuch", "Type", "O'Brien") ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectAt(NoSuch, Col, -5)=%d\n", c->SelectAt(*r, "NoSuch", "Col", -5) ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectWhere(NoSuch, a = 'x')=%d\n", c->SelectWhere(*r, "NoSuch", "a = 'x'") ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectAll(\"t1 LIMIT 2\")=%d", c->SelectAll(*r, single ? "t1" : "t1 LIMIT 2") ? 1 : 0); if (!single) Rows(*r); else P("\n"); }
		{ Res r(NULL, single != 0); P("  SelectAll(\"t1 WHERE b = 'two'\")=%d\n", c->SelectAll(*r, "t1 WHERE b = 'two'") ? 1 : 0); }
		{ Res r(NULL, single != 0); P("  SelectAt(t1, b, two)=%d", c->SelectAt(*r, "t1", "b", "two") ? 1 : 0); if (!single) Rows(*r); else P(" a=%d\n", r->GetInt("a")); }
		{ Res r(NULL, single != 0); P("  SelectAt(t1, a, 3)=%d", c->SelectAt(*r, "t1", "a", 3) ? 1 : 0); if (!single) Rows(*r); else P(" b=%s\n", Q(r->GetText("b")).c_str()); }
		{ Res r(NULL, single != 0); P("  SelectAt(t1, rowid 2)=%d", c->SelectAt(*r, "t1", 2) ? 1 : 0); if (!single) Rows(*r); else P(" b=%s\n", Q(r->GetText("b")).c_str()); }
		{ Res r(NULL, single != 0); P("  SelectWhere(t1, a >= 2 ORDER BY a DESC)=%d", c->SelectWhere(*r, "t1", "a >= 2 ORDER BY a DESC") ? 1 : 0); if (!single) Rows(*r); else P(" a=%d\n", r->GetInt("a")); }
		{ Res r(NULL, single != 0); P("  SelectWhere(t1, a > 99)=%d", c->SelectWhere(*r, "t1", "a > 99") ? 1 : 0); if (!single) Rows(*r); else P(" cols=%d\n", r->ColumnCount()); }
	}
	P(" statements left=%d\n", c->StatementCount());
}

void selectat_text_null()
{
	Conn c;
	OpenScratch(c, "selectat_null.db");
	Res r;
	P(" SelectAt(NoSuch, b, NULL)=%d\n", c->SelectAt(*r, "NoSuch", "b", (const char*)NULL) ? 1 : 0);
	Res r2;
	P(" SelectAt(t1, b, NULL)=%d\n", c->SelectAt(*r2, "t1", "b", (const char*)NULL) ? 1 : 0);
	Rows(*r2);
}

void SelectAtDouble(double v, bool single)
{
	Conn c;
	OpenScratch(c, "selectat_double.db");
	Res r(NULL, single);
	P(" SelectAt(NoSuch, a, %g) single=%d: %d\n", v, single ? 1 : 0, c->SelectAt(*r, "NoSuch", "a", v) ? 1 : 0);
	Res r2(NULL, single);
	const bool ok = c->SelectAt(*r2, "t1", "a", v);
	P(" SelectAt(t1, a, %g) single=%d: %d\n", v, single ? 1 : 0, ok ? 1 : 0);
	if (ok && !single)
		Rows(*r2);
	else if (ok)
		P("  b=%s\n", Q(r2->GetText("b")).c_str());
}
void selectat_double_0() { SelectAtDouble(0.0, false); }
void selectat_double_0_single() { SelectAtDouble(0.0, true); }
void selectat_double_2() { SelectAtDouble(2.0, false); }
void selectat_double_2_single() { SelectAtDouble(2.0, true); }
void selectat_double_1_5() { SelectAtDouble(1.5, false); }
void selectat_double_minus3() { SelectAtDouble(-3.0, false); }

void single_no_row()
{
	Conn c;
	OpenScratch(c, "single_no_row.db");
	Res r(NULL, true);
	const bool e1 = c->Execute(*r, "SELECT 1 AS one WHERE 0");
	P(" Execute(single, no row)=%d cols=%d statements=%d\n", e1 ? 1 : 0, r->ColumnCount(), c->StatementCount());
	const bool e2 = c->Execute(*r, "SELECT 42");
	P(" Execute(single, one row)=%d v=%d\n", e2 ? 1 : 0, r->GetInt(0));
	P(" Step after the single row=%d\n", r->Step() ? 1 : 0);
	Res e(NULL, true);
	P(" SelectAll(single, empty t2)=%d\n", c->SelectAll(*e, "t2") ? 1 : 0);
	Res m(NULL, false);
	m->SingleQuery(true);
	const bool sm = c->SelectAll(*m, "t1");
	P(" Results with SingleQuery(true): SelectAll(t1)=%d a=%d\n", sm ? 1 : 0, m->GetInt("a"));
	Res bad(NULL, true);
	P(" Execute(single, runtime error)=%d\n", c->Execute(*bad, "SELECT abs(-9223372036854775808)") ? 1 : 0);
}

void execute_fail_keeps_old()
{
	Conn c;
	OpenScratch(c, "fail_keeps.db");
	Res r;
	c->Execute(*r, "SELECT 1 UNION ALL SELECT 2");
	const bool s0 = r->Step();
	P(" step=%d v=%d\n", s0 ? 1 : 0, r->GetInt(0));
	P(" Execute(R, bad)=%d\n", c->Execute(*r, "SELEKT 3") ? 1 : 0);
	const bool s = r->Step();
	P(" step after failed Execute=%d v=%d cols=%d\n", s ? 1 : 0, r->GetInt(0), r->ColumnCount());
	P(" statements=%d\n", c->StatementCount());
	Res q;
	P(" Execute(R, \"\")=%d\n", c->Execute(*q, "") ? 1 : 0);
	P(" Execute(R, \"-- only a comment\")=%d\n", c->Execute(*q, "-- only a comment") ? 1 : 0);
	const bool eq = c->Execute(*q, "SELECT 1; SELECT 2");
	const bool sq = q->Step();
	P(" Execute(R, \"SELECT 1; SELECT 2\")=%d step=%d v=%d\n", eq ? 1 : 0, sq ? 1 : 0, q->GetInt(0));
}

void execute_plain()
{
	Conn c;
	OpenScratch(c, "execute_plain.db");
	P(" Execute(select with rows)=%d\n", c->Execute("SELECT a FROM t1") ? 1 : 0);
	P(" Execute(\"\")=%d\n", c->Execute("") ? 1 : 0);
	P(" Execute(\"-- c\")=%d\n", c->Execute("-- c") ? 1 : 0);
	const bool two = c->Execute("INSERT INTO t2 VALUES (1); INSERT INTO t2 VALUES (2)");
	P(" Execute(two statements)=%d count(t2)=%d\n", two ? 1 : 0, c->Count("t2", false));
	P(" Execute(len 0)=%d\n", c->Execute("SELECT 1", 0) ? 1 : 0);
	P(" Execute(len 9 of 'SELECT 1; junk junk')=%d\n", c->Execute("SELECT 1; junk junk", 9) ? 1 : 0);
	P(" Execute(runtime error)=%d\n", c->Execute("SELECT abs(-9223372036854775808)") ? 1 : 0);
	P(" Execute(constraint)=%d\n", c->Execute("CREATE TABLE u(a UNIQUE); INSERT INTO u VALUES (1)") ? 1 : 0);
}

void executemultiple_variants()
{
	Conn c;
	OpenScratch(c, "multi.db");
	const char* cases[] = {";", "  ;  ; ", "-- comment only", "SELECT 1;;SELECT 2", "SELECT 1; -- trailing comment",
	                       "CREATE TABLE m(a); INSERT INTO m VALUES (1); bad statement; INSERT INTO m VALUES (2)",
	                       "INSERT INTO m VALUES (3); SELECT abs(-9223372036854775808); INSERT INTO m VALUES (4)", NULL};
	for (int k = 0; cases[k]; ++k)
	{
		const bool ok = c->ExecuteMultiple(cases[k]);
		P(" ExecuteMultiple(%s)=%d\n", Q(cases[k]).c_str(), ok ? 1 : 0);
	}
	Res r;
	c->Execute(*r, "SELECT a FROM m ORDER BY a");
	Rows(*r);
	r->Release();
	P(" ExecuteMultiple(len 26 of two inserts)=%d\n",
	  c->ExecuteMultiple("INSERT INTO m VALUES (10); INSERT INTO m VALUES (11)", 26) ? 1 : 0);
	P(" ExecuteMultiple(len 0)=%d\n", c->ExecuteMultiple("INSERT INTO m VALUES (12)", 0) ? 1 : 0);
	c->Execute(*r, "SELECT a FROM m ORDER BY a");
	Rows(*r);
}

void step_after_done()
{
	Conn c;
	OpenScratch(c, "step_done.db");
	Res r;
	c->Execute(*r, "SELECT a FROM t1 WHERE a = 1");
	const bool s1 = r->Step();
	const bool s2 = r->Step();
	const bool s3 = r->Step();
	P(" step=%d,%d,%d v=%d\n", s1 ? 1 : 0, s2 ? 1 : 0, s3 ? 1 : 0, r->GetInt(0));
	Res ins;
	c->Execute(*ins, "INSERT INTO t2 VALUES (1)");
	const bool e1 = ins->Execute();
	const bool e2 = ins->Execute();
	P(" Results::Execute twice without Reset=%d,%d count(t2)=%d\n", e1 ? 1 : 0, e2 ? 1 : 0, c->Count("t2", false));
	Res sel;
	c->Execute(*sel, "SELECT a FROM t1");
	P(" Results::Execute on a select=%d\n", sel->Execute() ? 1 : 0);
	P(" Results::TryExecute on a select=%d\n", sel->TryExecute() ? 1 : 0);
	Res u;
	c->Execute("CREATE TABLE u(a UNIQUE)");
	c->Execute(*u, "INSERT INTO u VALUES (1)");
	P(" TryExecute insert=%d\n", u->TryExecute() ? 1 : 0);
	u->Reset();
	P(" TryExecute duplicate (constraint)=%d\n", u->TryExecute() ? 1 : 0);
	P(" Reset after constraint=%d\n", u->Reset() ? 1 : 0);
	P(" Execute again=%d\n", u->Execute() ? 1 : 0);
	P(" TryReset after constraint=%d\n", u->TryReset() ? 1 : 0);
	Res ab;
	c->Execute(*ab, "INSERT OR ABORT INTO u VALUES (1)");
	P(" TryExecute insert or abort duplicate=%d\n", ab->TryExecute() ? 1 : 0);
	Res rt;
	c->Execute(*rt, "SELECT abs(-9223372036854775808)");
	P(" Step runtime error=%d\n", rt->Step() ? 1 : 0);
	rt->Reset();
	P(" TryExecute runtime error=%d\n", rt->TryExecute() ? 1 : 0);
	rt->TryReset();
	P(" Execute runtime error=%d\n", rt->Execute() ? 1 : 0);
}

void getbool_values()
{
	Conn c;
	OpenScratch(c, "getbool.db");
	Res r;
	c->Execute(*r, "SELECT 'T', 't', 'True', 'yes', 'TRUE', ' true', '1', 'f', 'false', '', 1.0, 0.5, 0.0, 2, -1, 0, "
	               "x'74', NULL, 'tx'");
	r->Step();
	for (int i = 0; i < r->ColumnCount(); ++i)
	{
		bool gv = false;
		r->GetValue(i, gv);
		P(" col %d %s type=%d GetBool=%d GetValue(bool)=%d\n", i, Q(r->ColumnName(i)).c_str(), (int)r->ColumnType(i),
		  r->GetBool(i) ? 1 : 0, gv ? 1 : 0);
	}
}

void coltype_decl()
{
	Conn c;
	OpenScratch(c, "coltype.db");
	c->Execute("CREATE TABLE d(a boolean, b Boolean, c BOOLEAN, d bool, e int, f boolean DEFAULT 0)");
	c->Execute("INSERT INTO d VALUES (1, 1, 1, 1, 1, 0), ('true', 'true', 'true', 'true', 'true', 2.5), "
	           "(NULL, NULL, NULL, NULL, NULL, x'00')");
	c->Execute("CREATE VIEW dv AS SELECT a, a AS aa, a + 0 AS sum, f FROM d");
	const char* qs[] = {"SELECT * FROM d", "SELECT a AS renamed, a + 0, (SELECT a FROM d LIMIT 1) FROM d", "SELECT * FROM dv",
	                    NULL};
	for (int k = 0; qs[k]; ++k)
	{
		Res r;
		c->Execute(*r, qs[k]);
		P(" %s\n", qs[k]);
		int row = 0;
		while (r->Step())
		{
			P("  row%d", row++);
			for (int i = 0; i < r->ColumnCount(); ++i)
				P(" %s:%d:%s:b%d", Q(r->ColumnName(i)).c_str(), (int)r->ColumnType(i), Q(r->ColumnTypeName(i)).c_str(),
				  r->GetBool(i) ? 1 : 0);
			P("\n");
		}
	}
}

void unprepared_results()
{
	Res r;
	char t[256];
	bool b = true; int i = 0x5A5A5A5A; long long l = 0x5A5A5A5A5A5ALL; float f = -7.25f; double d = -7.25;
	const char* z = "<unset>"; const wchar_t* w = L"<unset>";
	r->GetValue(0, b); r->GetValue(0, i); r->GetValue(0, l); r->GetValue(0, f); r->GetValue(0, d);
	r->GetValue(0, z); r->GetValue(0, w);
	sprintf(t, "b%d i%d l%lld f%08x d%016llx", b ? 1 : 0, i, l, FB(f), DB(d));
	P(" GetValue(0,...) on unprepared: %s z=%s w=%s\n", t, Q(z).c_str(), QW(w).c_str());
	P(" GetText=%s GetText16=%s GetInt=%d GetInt64=%lld GetFloat=%08x GetDouble=%016llx GetBool=%d\n",
	  Q(r->GetText(0)).c_str(), QW(r->GetText16(0)).c_str(), r->GetInt(0), r->GetInt64(0), FB(r->GetFloat(0)),
	  DB(r->GetDouble(0)), r->GetBool(0) ? 1 : 0);
	P(" ColumnCount=%d ColumnName=%s ColumnType=%d ColumnTypeName=%s\n", r->ColumnCount(), Q(r->ColumnName(0)).c_str(),
	  (int)r->ColumnType(0), Q(r->ColumnTypeName(0)).c_str());
	P(" ColumnPosition(a)=%d HasColumn(a)=%d GetText(a)=%s GetInt(a)=%d\n", r->ColumnPosition("a"),
	  r->HasColumn("a") ? 1 : 0, Q(r->GetText("a")).c_str(), r->GetInt("a"));
	P(" Step=%d", r->Step() ? 1 : 0);
	P(" Execute=%d", r->Execute() ? 1 : 0);
	P(" TryExecute=%d", r->TryExecute() ? 1 : 0);
	P(" Reset=%d", r->Reset() ? 1 : 0);
	P(" TryReset=%d\n", r->TryReset() ? 1 : 0);
	P(" Bind(int)=%d", r->Bind(1, 1) ? 1 : 0);
	P(" Bind(text)=%d", r->Bind(1, "x") ? 1 : 0);
	P(" BindNULL=%d\n", r->BindNULL(1) ? 1 : 0);
	r->Release();
	P(" Release ok; SingleQuery=%d columns=%s\n", r->SingleQuery() ? 1 : 0, Q(r->GetColumns()).c_str());
}

void logger_lifetime()
{
	{
		Conn c;
		c->LogMessage("no logger: not shown");
		c->SetLogger(new TestLogger(1));
		c->LogMessage("message");
		c->LogWarning("warning");
		c->LogError("error");
		c->LogMessage(NULL);
		P(" replacing logger 1 with 2\n");
		c->SetLogger(new TestLogger(2));
		c->LogMessage("to logger 2");
		P(" destroying the connection\n");
	}
	{
		Conn c;
		c->SetLogger(new TestLogger(3));
		P(" SetLogger(NULL)\n");
		c->SetLogger(NULL);
		c->LogError("after NULL: not shown");
		c->SetLogger(new TestLogger(4));
		c->Open(NULL, RWC);
		P(" Close keeps the logger\n");
		c->Close();
		c->LogMessage("after close");
		P(" destroying the connection\n");
	}
}

void busy_handler()
{
	Conn a;
	OpenScratch(a, "busy.db", 1);
	Conn b;
	const std::string f = g_scratch + "\\busy.db";
	P(" b open=%d\n", b->Open(f.c_str(), RWCF) ? 1 : 0);
	b->SetLogger(new TestLogger(2));
	a->BeginExclusiveTransaction();
	Err(a.c, "a exclusive");
	const DWORD t0 = GetTickCount();
	const bool w = b->Execute("INSERT INTO t2 VALUES (1)");
	const DWORD dt = GetTickCount() - t0;
	P(" b insert while a holds exclusive=%d (took at least 30 ms: %d)\n", w ? 1 : 0, dt >= 30 ? 1 : 0);
	Err(b.c, "b after insert");
	P(" b SetBusyTimeout(20)=%d\n", b->SetBusyTimeout(20) ? 1 : 0);
	const bool w2 = b->Execute("INSERT INTO t2 VALUES (2)");
	P(" b insert with busy timeout=%d\n", w2 ? 1 : 0);
	Err(b.c, "b after second insert");
	P(" b Count(t1) while locked=%d\n", b->Count("t1", false));
	a->CommitTransaction();
	P(" b insert after commit=%d\n", b->Execute("INSERT INTO t2 VALUES (3)") ? 1 : 0);
}

void fk_violations()
{
	Conn c;
	const std::string f = File("fk.db");
	c->Open(f.c_str(), RWC);
	c->ExecuteMultiple(
	    "CREATE TABLE parent(id INTEGER PRIMARY KEY, name TEXT UNIQUE);"
	    "CREATE TABLE child(pid INTEGER REFERENCES parent(id), tag TEXT);"
	    "CREATE TABLE child3(pname TEXT REFERENCES parent(name), tag TEXT);"
	    "CREATE TABLE clean(pid INTEGER REFERENCES parent(id));"
	    "INSERT INTO parent VALUES (1, 'p1'); INSERT INTO parent VALUES (2, 'p2');"
	    "INSERT INTO child VALUES (1, 'ok'); INSERT INTO child VALUES (3, 'bad3'); INSERT INTO child VALUES (NULL, 'null');"
	    "INSERT INTO child VALUES ('x', 'badx'); INSERT INTO child VALUES (3, 'bad3 again');"
	    "INSERT INTO child3 VALUES ('p2', 'ok'); INSERT INTO child3 VALUES ('p9', 'bad');"
	    "INSERT INTO clean VALUES (2);");
	c->SetLogger(new TestLogger);
	P(" ValidateFKConstraints(true)=%d\n", c->ValidateFKConstraints(true) ? 1 : 0);
	P(" ValidateFKConstraints(false)=%d\n", c->ValidateFKConstraints(false) ? 1 : 0);
	c->Execute("DELETE FROM child WHERE tag LIKE 'bad%'");
	c->Execute("DELETE FROM child3 WHERE tag = 'bad'");
	P(" after removing the bad rows=%d\n", c->ValidateFKConstraints(true) ? 1 : 0);
}

void fk_missing_parent()
{
	Conn c;
	const std::string f = File("fk_missing.db");
	c->Open(f.c_str(), RWC);
	c->ExecuteMultiple(
	    "CREATE TABLE parent(id INTEGER PRIMARY KEY);"
	    "CREATE TABLE a_child(pid INTEGER REFERENCES parent(id));"
	    "CREATE TABLE b_orphan(ref INTEGER REFERENCES nosuch(id));"
	    "CREATE TABLE c_child(pid INTEGER REFERENCES parent(id));"
	    "INSERT INTO a_child VALUES (5); INSERT INTO b_orphan VALUES (1); INSERT INTO c_child VALUES (6);");
	c->SetLogger(new TestLogger);
	P(" ValidateFKConstraints=%d\n", c->ValidateFKConstraints(true) ? 1 : 0);
	P(" statements left=%d\n", c->StatementCount());
}

void fk_none()
{
	Conn c;
	OpenScratch(c, "fk_none.db");
	P(" ValidateFKConstraints (no keys)=%d\n", c->ValidateFKConstraints(true) ? 1 : 0);
}

void memstats_layout()
{
	Conn c;
	OpenScratch(c, "memstats.db");
	Res held;
	c->Execute(*held, "SELECT a FROM t1");
	const char* m = MemStats(c.c);
	P(" returned %s\n", Figures(m).c_str());
	held->Release();
	const char* m2 = MemStats(c.c);
	P(" after releasing the held statement: returned %s\n", Figures(m2).c_str());
}

void analyze_vacuum()
{
	Conn c;
	OpenScratch(c, "analyze.db");
	c->Execute("CREATE INDEX i1 ON t1(a)");
	c->Analyze();
	Res r;
	c->Execute(*r, "SELECT tbl, idx, stat FROM sqlite_stat1 ORDER BY tbl, idx");
	Rows(*r);
	r->Release();
	c->BeginTransaction();
	c->Vacuum();
	c->EndTransaction();
	Res held;
	c->Execute(*held, "SELECT a FROM t1");
	held->Step();
	c->Vacuum();
	held->Release();
	c->Vacuum();
	P(" done\n");
}

void transactions_misc()
{
	Conn c;
	OpenScratch(c, "tx.db");
	c->BeginTransaction();
	c->BeginTransaction();
	c->Execute("INSERT INTO t2 VALUES (1)");
	c->EndTransaction();
	c->RollbackTransaction();
	P(" after nested savepoint, release, rollback: count(t2)=%d\n", c->Count("t2", false));
	c->RollbackTransaction();
	c->EndTransaction();
	c->CommitTransaction();
	P(" SetSavePoint(\"a b\")=%d\n", c->SetSavePoint("a b") ? 1 : 0);
	P(" SetSavePoint(\"s1\")=%d\n", c->SetSavePoint("s1") ? 1 : 0);
	c->Execute("INSERT INTO t2 VALUES (2)");
	const bool rb = c->RollbackToSavePoint("s1");
	P(" RollbackToSavePoint(\"s1\")=%d count(t2)=%d\n", rb ? 1 : 0, c->Count("t2", false));
	P(" RollbackToSavePoint(\"x\")=%d\n", c->RollbackToSavePoint("x") ? 1 : 0);
	c->EndTransaction();
	c->BeginDeferredTransaction();
	c->BeginImmediateTransaction();
	c->CommitTransaction();
	c->CommitTransaction();
	c->BeginExclusiveTransaction();
	c->BeginTransaction();
	c->Execute("INSERT INTO t2 VALUES (3)");
	c->EndTransaction();
	c->CommitTransaction();
	P(" count(t2) at end=%d\n", c->Count("t2", false));
}

void bind_variants()
{
	Conn c;
	OpenScratch(c, "bind.db");
	Res r;
	c->Execute(*r, "SELECT ?1, typeof(?1), length(?1), ?2, typeof(?2), ?3, typeof(?3), ?4, typeof(?4), length(?4), "
	               "?5, typeof(?5), ?6, typeof(?6), length(?6)");
	char buf[8];
	strcpy(buf, "abc");
	wchar_t wbuf[8];
	wcscpy(wbuf, L"wxy");
	bool b[8];
	b[0] = r->Bind(1, buf, false);           // not copied
	b[1] = r->Bind(2, (const char*)NULL);
	b[2] = r->Bind(3, (const wchar_t*)NULL);
	b[3] = r->Bind(4, "abcdef", 0, true);    // length 0
	b[4] = r->Bind(5, wbuf, false);          // not copied
	b[5] = r->Bind(6, L"wide\x00e9xyz", 5, true);
	b[6] = r->Bind(7, 1);                    // out of range
	b[7] = r->Bind(-1, 1.5);                 // out of range
	strcpy(buf, "xyz");
	wcscpy(wbuf, L"WXY");
	P(" binds=");
	for (int k = 0; k < 8; ++k)
		P("%d", b[k] ? 1 : 0);
	P("\n");
	r->Step();
	for (int i = 0; i < r->ColumnCount(); ++i)
		P("  %d %s\n", i, Q(r->GetText(i)).c_str());
	r->Reset();
	char buf2[8];
	strcpy(buf2, "abc");
	r->Bind(1, buf2, true);                  // copied
	strcpy(buf2, "xyz");
	r->Step();
	P(" copied text after the buffer changed=%s\n", Q(r->GetText(0)).c_str());
	r->Reset();
	r->Step();
	P(" after Reset the binding is %s\n", Q(r->GetText(1)).c_str());
	Res nb;
	c->Execute(*nb, "SELECT 1");
	P(" Bind on a statement without parameters=%d\n", nb->Bind(1, 1) ? 1 : 0);
	Res tcl;
	P(" a $name parameter (Tcl variable syntax) prepares=%d\n", c->Execute(*tcl, "SELECT $z") ? 1 : 0);
	Res named;
	c->Execute(*named, "SELECT :x, @y, ?3, ?");
	const bool nb1 = named->Bind(1, 10), nb2 = named->Bind(2, 20), nb3 = named->Bind(3, 30), nb4 = named->Bind(4, 40);
	P(" named binds=%d%d%d%d\n", nb1 ? 1 : 0, nb2 ? 1 : 0, nb3 ? 1 : 0, nb4 ? 1 : 0);
	named->Step();
	P("  values %d %d %d %d\n", named->GetInt(0), named->GetInt(1), named->GetInt(2), named->GetInt(3));
	Res fl;
	c->Execute(*fl, "SELECT ?1, typeof(?1), ?2, ?3, typeof(?3)");
	fl->Bind(1, 0.1f);
	fl->Bind(2, 0.1);
	fl->Bind(3, (__int64)-9223372036854775807LL - 1);
	fl->Step();
	P(" float 0.1f -> double %016llx %s; double 0.1 -> %016llx; int64 min %lld %s\n", DB(fl->GetDouble(0)),
	  Q(fl->GetText(1)).c_str(), DB(fl->GetDouble(2)), fl->GetInt64(3), Q(fl->GetText(4)).c_str());
}

void statement_list()
{
	Conn c;
	OpenScratch(c, "stmts.db");
	P(" none held=%d\n", c->StatementCount());
	Res a, b2, d;
	c->Execute(*a, "SELECT 'first'");
	c->Execute(*b2, "SELECT 'second'");
	c->Execute(*d, "SELECT   'third' -- comment");
	const int n = c->StatementCount();
	P(" held=%d\n", n);
	for (int i = -1; i <= n; ++i)
		P("  sql[%d]=%s\n", i, Q(c->StatementSQL(i)).c_str());
	b2->Release();
	P(" after releasing the second=%d sql[0]=%s sql[1]=%s\n", c->StatementCount(), Q(c->StatementSQL(0)).c_str(),
	  Q(c->StatementSQL(1)).c_str());
	P(" Count(t1,true) adds one=%d\n", (c->Count("t1", true), c->StatementCount()));
	P(" Count(t2,false) adds none=%d\n", (c->Count("t2", false), c->StatementCount()));
}

void column_positions()
{
	Conn c;
	OpenScratch(c, "colpos.db");
	Res r;
	c->Execute(*r, "SELECT a, b, a AS b, 1 AS \"B\", 2 AS \"\" FROM t1");
	P(" before step: pos(a)=%d pos(b)=%d pos(B)=%d pos()=%d pos(A)=%d\n", r->ColumnPosition("a"),
	  r->ColumnPosition("b"), r->ColumnPosition("B"), r->ColumnPosition(""), r->ColumnPosition("A"));
	r->Step();
	P(" GetText(b)=%s GetInt(B)=%d\n", Q(r->GetText("b")).c_str(), r->GetInt("B"));
	r->Reset();
	P(" after Reset pos(b)=%d\n", r->ColumnPosition("b"));
	c->Execute(*r, "SELECT b AS z FROM t1");
	P(" after a new statement pos(a)=%d pos(z)=%d\n", r->ColumnPosition("a"), r->ColumnPosition("z"));
	Res e;
	c->Execute(*e, "CREATE TABLE nothing(a)");
	P(" statement without result columns: cols=%d pos(a)=%d\n", e->ColumnCount(), e->ColumnPosition("a"));
}

void open_modes()
{
	const std::string f = File("modes.db");
	{
		Conn c;
		c->Open(f.c_str(), RWC);
		c->Execute("CREATE TABLE t(a)");
	}
	{
		Conn c;
		c->SetLogger(new TestLogger);
		P(" readonly open=%d\n", c->Open(f.c_str(), OPEN_READONLY) ? 1 : 0);
		P(" insert on readonly=%d\n", c->Execute("INSERT INTO t VALUES (1)") ? 1 : 0);
		Err(c.c, "after insert");
	}
	{
		Conn c;
		c->SetLogger(new TestLogger);
		P(" nomutex open=%d\n", c->Open(f.c_str(), OPEN_READWRITE | OPEN_NOMUTEX) ? 1 : 0);
		P(" insert=%d\n", c->Execute("INSERT INTO t VALUES (1)") ? 1 : 0);
	}
	{
		Conn c;
		c->SetLogger(new TestLogger);
		P(" open a directory=%d\n", c->Open(g_scratch.c_str(), OPEN_READWRITE) ? 1 : 0);
		Err(c.c, "after open");
	}
	{
		Conn c;
		c->SetLogger(new TestLogger);
		const std::string g = File("not_a_db.db");
		FILE* fp = fopen(g.c_str(), "wb");
		fputs("this is not a database file, it is text, long enough to fill a header..........................", fp);
		fclose(fp);
		P(" open a text file=%d\n", c->Open(g.c_str(), OPEN_READWRITE) ? 1 : 0);
		P(" query it=%d\n", c->Execute("SELECT * FROM sqlite_master") ? 1 : 0);
		Err(c.c, "after query");
	}
	{
		const std::string g = File("ctor_default_flags.db");
		Buf b;
		Connection* c = ::new (static_cast<void*>(&b)) Connection(g.c_str());
		Err(c, "Connection(file) with default flags");
		c->~Connection();
	}
}

void text_encodings()
{
	Conn c;
	OpenScratch(c, "enc.db");
	Res r;
	c->Execute(*r, "SELECT 'caf\xc3\xa9', CAST(x'F09F9880' AS TEXT), '', NULL, 12, 1.5, x'41004243'");
	r->Step();
	for (int i = 0; i < r->ColumnCount(); ++i)
	{
		const wchar_t* w = r->GetText16(i);
		std::string ws = QW(w);
		P(" %d type=%d text16=%s text=%s\n", i, (int)r->ColumnType(i), ws.c_str(), Q(r->GetText(i)).c_str());
	}
	Res b;
	c->Execute(*b, "SELECT ?1, length(?1), hex(?1)");
	b->Bind(1, L"\x00e9\xD83D\xDE00");
	b->Step();
	P(" wide bind: text=%s length=%d hex=%s\n", Q(b->GetText(0)).c_str(), b->GetInt(1), Q(b->GetText(2)).c_str());
}

struct Probe
{
	const char* name;
	void (*fn)();
};

const Probe kProbes[] = {
    {"open_null", open_null},
    {"sqlite_build", sqlite_build},
    {"unopened_errors", unopened_errors},
    {"unopened_count", unopened_count},
    {"unopened_execute", unopened_execute},
    {"unopened_execute_results", unopened_execute_results},
    {"unopened_executemultiple", unopened_executemultiple},
    {"unopened_selectall", unopened_selectall},
    {"unopened_transactions", unopened_transactions},
    {"unopened_analyze_vacuum", unopened_analyze_vacuum},
    {"unopened_close", unopened_close},
    {"unopened_memstats", unopened_memstats},
    {"unopened_statementcount", unopened_statementcount},
    {"unopened_statementsql", unopened_statementsql},
    {"unopened_busytimeout", unopened_busytimeout},
    {"unopened_validatefk", unopened_validatefk},
    {"reopen_without_close", reopen_without_close},
    {"open_flags0_logger", open_flags0_logger},
    {"reset_failure_bindings", reset_failure_bindings},
    {"single_release_flag", single_release_flag},
    {"select_long", select_long},
    {"select_long_error", select_long_error},
    {"execute_results_len", execute_results_len},
    {"close_forgets_counts", close_forgets_counts},
    {"close_twice", close_twice},
    {"close_with_live_results", close_with_live_results},
    {"release_forgets_columns", release_forgets_columns},
    {"setcolumns_null_empty", setcolumns_null_empty},
    {"copy_constructor", copy_constructor},
    {"count_stale", count_stale},
    {"count_unquoted", count_unquoted},
    {"totalchanges_semantics", totalchanges_semantics},
    {"select_sql_text", select_sql_text},
    {"selectat_text_null", selectat_text_null},
    {"selectat_double_0", selectat_double_0},
    {"selectat_double_0_single", selectat_double_0_single},
    {"selectat_double_2", selectat_double_2},
    {"selectat_double_2_single", selectat_double_2_single},
    {"selectat_double_1_5", selectat_double_1_5},
    {"selectat_double_minus3", selectat_double_minus3},
    {"single_no_row", single_no_row},
    {"execute_fail_keeps_old", execute_fail_keeps_old},
    {"execute_plain", execute_plain},
    {"executemultiple_variants", executemultiple_variants},
    {"step_after_done", step_after_done},
    {"getbool_values", getbool_values},
    {"coltype_decl", coltype_decl},
    {"unprepared_results", unprepared_results},
    {"logger_lifetime", logger_lifetime},
    {"busy_handler", busy_handler},
    {"fk_violations", fk_violations},
    {"fk_missing_parent", fk_missing_parent},
    {"fk_none", fk_none},
    {"memstats_layout", memstats_layout},
    {"analyze_vacuum", analyze_vacuum},
    {"transactions_misc", transactions_misc},
    {"bind_variants", bind_variants},
    {"statement_list", statement_list},
    {"column_positions", column_positions},
    {"open_modes", open_modes},
    {"text_encodings", text_encodings},
};
}  // namespace

int main(int argc, char** argv)
{
	if (argc == 2 && strcmp(argv[1], "--list") == 0)
	{
		for (size_t i = 0; i < sizeof(kProbes) / sizeof(kProbes[0]); ++i)
			printf("%s\n", kProbes[i].name);
		return 0;
	}
	if (argc != 4)
	{
		fprintf(stderr, "usage: probes --list | probes <scratch dir> <output file> <probe>\n");
		return 2;
	}
	g_scratch = argv[1];
	g_out = fopen(argv[2], "wb");
	if (!g_out)
		return 3;
	for (size_t i = 0; i < sizeof(kProbes) / sizeof(kProbes[0]); ++i)
	{
		if (strcmp(argv[3], kProbes[i].name) == 0)
		{
			P("== probe %s\n", kProbes[i].name);
			kProbes[i].fn();
			P("== end\n");
			fclose(g_out);
			return 0;
		}
	}
	fprintf(stderr, "probes: unknown probe %s\n", argv[3]);
	return 2;
}
