// log_queue.h - ticket 0898 (epic 0686): the composite's log lines leave the calling thread (the EXE's main thread runs
// OnPresent) through a bounded in-memory queue; one writer thread writes and flushes them. Written 2026-11-28 for this
// repository (GPL-3.0-or-later). The design is the server's log writer's (server/src/render/srv_render_common.cpp,
// ticket 5054), reduced to one file and to a byte buffer:
//   * the caller formats its line (as before) and copies it into the pending buffer under an SRW lock that is never held
//     across a write; a full buffer counts the line as dropped and returns: no caller waits for the disk;
//   * the writer thread takes the pending buffer (a swap of two fixed buffers) under the file lock (the composite's
//     g_logLock), writes it, says any drops in one LOUD line, flushes, releases the lock;
//   * a line that must be on disk before the caller goes on (a LOUD line, every line once EnterSync was called: the
//     process ends) is written by its own thread under the file lock, after the queued lines, so the order stays;
//   * the exit paths (VPShell_FlushTotals before the proxy's Fatal, DLL_PROCESS_DETACH) call EnterSync and DrainLocked.
// Test seam (TEST ONLY, never set by the product): VPSHELL_LOG_TEST_DELAY_MS=N sleeps N ms before every physical write
// (the writer's batch or a synchronous line), with the file lock held, as a slow WriteFile would, from the composite's
// first `stats` line on (the start's many lines stay fast); VPSHELL_LOG_TEST_SYNC=1 starts no writer (every line
// synchronous: the composite before 0898).
// DLL_PROCESS_DETACH runs after the process's end has killed the other threads; when the writer died inside a write it
// holds the file lock (and maybe the CRT's): kModeHandle then writes the rest by the file's OS handle.
// Header only: the composite's one translation unit includes it (no builder of shell_composite.cpp changes).
#pragma once
#include <windows.h>
#include <io.h>      // _get_osfhandle
#include <stdio.h>
#include <string.h>

namespace vplogq
{
constexpr size_t kQueueBytes = 512 * 1024;   // each of the two buffers; ~350 stats lines, seconds of a normal log
constexpr double kSlowWriteMs = 50.0;        // a writer's write at least this long gets a line (at most kSlowLinesMax)
constexpr unsigned long long kSlowLinesMax = 16;

enum : LONG
{
	kModeSync = 0,     // no writer (not started, the test seam, or its start failed): every line synchronous
	kModeWriter = 1,   // the writer runs: lines are queued
	kModeFinal = 2,    // the process ends (EnterSync): every line synchronous from now on, the writer stops
	kModeHandle = 3,   // DLL_PROCESS_DETACH found the file lock held by a thread the process's end killed (the writer in a
	                   // write): the lines go to the file by its OS handle, past the CRT (EnterHandleMode)
};

struct Counters
{
	unsigned long long queued, byWriter, sync, dropped, droppedBytes, episodes, writes, slowWrites;
	size_t peakBytes;
	double slowestMs;
};

struct State
{
	SRWLOCK lock;                 // pend, pendLen, pendLines, the episode and the counters
	char* pend;                   // lines not yet taken
	size_t pendLen;
	unsigned long long pendLines;
	char* work;                   // the buffer of whoever holds the file lock (writer or drainer); swapped with pend
	unsigned long long epDrop, epBytes;
	ULONGLONG epFirstTick;
	Counters c;
	volatile LONG mode;
	HANDLE wake;
	DWORD testDelayMs;            // TEST ONLY (VPSHELL_LOG_TEST_DELAY_MS)
	volatile LONG testArmed;      // TEST ONLY: the delay acts from the first `stats` line on (the composite's Log arms it)
	FILE* file;
	HANDLE osFile;                // the file's OS handle (kModeHandle's writes, past the CRT's lock)
	CRITICAL_SECTION* fileLock;
	LARGE_INTEGER freq;
};

inline void TestDelay(const State& s)
{
	if (s.testDelayMs && s.testArmed) Sleep(s.testDelayMs);   // TEST ONLY: a slow disk
}

// WriteFile at the end of the file, past the CRT (kModeHandle: the CRT's lock may belong to a thread that has ended)
inline void AppendHandle(State& s, const char* p, size_t n)
{
	if (!n || !s.osFile || s.osFile == INVALID_HANDLE_VALUE) return;
	// the CRT opened the log in text mode ("a"): its lines end in "\r\n", and these the same
	char b[4096 + 2];
	size_t k = 0;
	for (size_t i = 0; i <= n; ++i)
	{
		if (i == n || k >= 4096)
		{
			OVERLAPPED ov = {};
			ov.Offset = 0xFFFFFFFFu;   // with OffsetHigh: at the end of the file
			ov.OffsetHigh = 0xFFFFFFFFu;
			DWORD w = 0;
			if (k) WriteFile(s.osFile, b, (DWORD)k, &w, &ov);
			k = 0;
			if (i == n) break;
		}
		if (p[i] == '\n') b[k++] = '\r';
		b[k++] = p[i];
	}
}

// the bytes to the file: through the CRT (the caller holds the file lock) or, in kModeHandle, by the handle
inline void Out(State& s, const char* p, size_t n, bool viaHandle)
{
	if (viaHandle) AppendHandle(s, p, n);
	else if (s.file) fwrite(p, 1, n, s.file);
}

inline double NowMs(const State& s)
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return (double)t.QuadPart * 1000.0 / (double)s.freq.QuadPart;
}

// "hh:mm:ss.mmm [tid] " as the composite's Log() writes it
inline int Stamp(char* out, size_t n)
{
	SYSTEMTIME st;
	GetLocalTime(&st);
	return _snprintf_s(out, n, _TRUNCATE, "%02d:%02d:%02d.%03d [%5u] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
	                   GetCurrentThreadId());
}

inline bool AcquireBounded(State& s, bool bounded)
{
	if (!bounded)
	{
		AcquireSRWLockExclusive(&s.lock);
		return true;
	}
	// an exit path: a thread ended inside a push (DLL_PROCESS_DETACH) would hold it for ever
	for (int i = 0; i < 200; ++i)
	{
		if (TryAcquireSRWLockExclusive(&s.lock)) return true;
		Sleep(1);
	}
	return false;
}

// The caller holds the file lock. Takes what is pending and writes it, then one LOUD line for the drops since the last
// take. Returns the number of lines written. No flush (the caller's). bounded: the exit paths' try of the queue lock.
inline unsigned long long WriteTakenLocked(State& s, bool bounded, bool byWriter, bool viaHandle = false)
{
	if (!s.pend || !s.work || !AcquireBounded(s, bounded)) return 0;
	char* const taken = s.pend;
	const size_t len = s.pendLen;
	const unsigned long long lines = s.pendLines;
	s.pend = s.work;
	s.work = taken;
	s.pendLen = 0;
	s.pendLines = 0;
	const unsigned long long d = s.epDrop, db = s.epBytes;
	const ULONGLONG first = s.epFirstTick;
	s.epDrop = s.epBytes = 0;
	if (byWriter) s.c.byWriter += lines;
	ReleaseSRWLockExclusive(&s.lock);
	if (!len && !d) return 0;
	TestDelay(s);
	if (len) Out(s, taken, len, viaHandle);
	if (d)
	{
		char b[512];
		const int n = Stamp(b, sizeof(b));
		_snprintf_s(b + n, sizeof(b) - n, _TRUNCATE,
		            "LOUD: log: %llu lines (%llu bytes) dropped over %llu ms: the log queue (%u KB) was full while its writer was "
		            "held up; no thread waited for the log, the EXE's main thread included (ticket 0898)\n",
		            d, db, (unsigned long long)(GetTickCount64() - first), (unsigned)(kQueueBytes / 1024));
		Out(s, b, strlen(b), viaHandle);
	}
	return lines;
}

// Queues one line (with its '\n'). false: no writer (the caller writes it synchronously). true: queued, or counted as
// dropped when the buffer is full. Never waits for a write.
inline bool Push(State& s, const char* p, size_t n)
{
	if (s.mode != kModeWriter) return false;
	bool wake = false;
	AcquireSRWLockExclusive(&s.lock);
	if (s.mode != kModeWriter)
	{
		ReleaseSRWLockExclusive(&s.lock);
		return false;
	}
	if (s.pendLen + n > kQueueBytes)
	{
		if (!s.epDrop)
		{
			s.epFirstTick = GetTickCount64();
			s.c.episodes++;
		}
		s.epDrop++;
		s.epBytes += n;
		s.c.dropped++;
		s.c.droppedBytes += n;
	}
	else
	{
		wake = s.pendLen == 0;
		memcpy(s.pend + s.pendLen, p, n);
		s.pendLen += n;
		s.pendLines++;
		s.c.queued++;
		if (s.pendLen > s.c.peakBytes) s.c.peakBytes = s.pendLen;
	}
	ReleaseSRWLockExclusive(&s.lock);
	if (wake) SetEvent(s.wake);
	return true;
}

// The caller holds the file lock: the queued lines, then this one, flushed before the caller goes on.
inline void WriteSyncLocked(State& s, const char* p, size_t n)
{
	WriteTakenLocked(s, s.mode == kModeFinal, false);
	if (!s.file) return;
	TestDelay(s);
	fwrite(p, 1, n, s.file);
	fflush(s.file);
	AcquireSRWLockExclusive(&s.lock);
	s.c.sync++;
	ReleaseSRWLockExclusive(&s.lock);
}

// kModeHandle (DLL_PROCESS_DETACH; the only thread left): one line by the file's handle, without the file lock
inline void WriteHandle(State& s, const char* p, size_t n)
{
	TestDelay(s);
	AppendHandle(s, p, n);
	s.c.sync++;
}

// DLL_PROCESS_DETACH with the file lock held by an ended thread: what is queued goes out by the handle, and every later
// line (WriteHandle). The batch the ended writer had taken may be missing or written in part; its lines are not counted.
inline void EnterHandleMode(State& s)
{
	InterlockedExchange(&s.mode, kModeHandle);
	WriteTakenLocked(s, true, false, true);
}

// The process ends: every later line is synchronous and the writer stops at its next wake. The caller then holds the
// file lock and calls DrainLocked for what is still queued.
inline void EnterSync(State& s)
{
	InterlockedExchange(&s.mode, kModeFinal);
	if (s.wake) SetEvent(s.wake);
}

inline void DrainLocked(State& s)
{
	WriteTakenLocked(s, true, false);
	if (s.file) fflush(s.file);
}

inline DWORD WINAPI WriterThread(void* arg)
{
	State& s = *(State*)arg;
	unsigned long long slowLines = 0;
	for (;;)
	{
		WaitForSingleObject(s.wake, 100);
		if (s.mode != kModeWriter) return 0;   // the exit path writes what is left
		EnterCriticalSection(s.fileLock);
		if (s.mode != kModeWriter)
		{
			LeaveCriticalSection(s.fileLock);
			return 0;
		}
		const double t0 = NowMs(s);
		const unsigned long long lines = WriteTakenLocked(s, false, true);
		if (s.file) fflush(s.file);   // nothing buffered (no line, no drop line): no write
		LeaveCriticalSection(s.fileLock);
		const double ms = NowMs(s) - t0;
		if (!lines) continue;
		unsigned long long slowN = 0;
		AcquireSRWLockExclusive(&s.lock);
		s.c.writes++;
		if (ms > s.c.slowestMs) s.c.slowestMs = ms;
		if (ms >= kSlowWriteMs) slowN = ++s.c.slowWrites;
		ReleaseSRWLockExclusive(&s.lock);
		if (slowN && slowLines <= kSlowLinesMax)
		{
			++slowLines;
			char b[400];
			const int n = Stamp(b, sizeof(b));
			if (slowLines <= kSlowLinesMax)
				_snprintf_s(b + n, sizeof(b) - n, _TRUNCATE,
				            "log writer: a write of %llu lines took %.1f ms (the disk's wait: no caller waited, the EXE's main thread "
				            "included; slow write %llu; ticket 0898)\n",
				            lines, ms, slowN);
			else
				_snprintf_s(b + n, sizeof(b) - n, _TRUNCATE,
				            "log writer: more slow writes are not logged (counted: the log writer's exit line; ticket 0898)\n");
			Push(s, b, strlen(b));
		}
	}
}

// Starts the writer (DllMain, after the file is open). false: no writer, every line synchronous (as before 0898).
inline bool Start(State& s, FILE* file, CRITICAL_SECTION* fileLock)
{
	InitializeSRWLock(&s.lock);
	QueryPerformanceFrequency(&s.freq);
	s.file = file;
	if (file)
	{
		const int fd = _fileno(file);
		s.osFile = fd >= 0 ? (HANDLE)_get_osfhandle(fd) : INVALID_HANDLE_VALUE;
	}
	s.fileLock = fileLock;
	wchar_t v[32];
	if (GetEnvironmentVariableW(L"VPSHELL_LOG_TEST_DELAY_MS", v, 32) && v[0]) s.testDelayMs = (DWORD)_wtoi(v);
	if (!file) return false;
	if (GetEnvironmentVariableW(L"VPSHELL_LOG_TEST_SYNC", v, 32) && v[0] == L'1') return false;
	s.pend = (char*)HeapAlloc(GetProcessHeap(), 0, kQueueBytes);
	s.work = (char*)HeapAlloc(GetProcessHeap(), 0, kQueueBytes);
	s.wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	if (!s.pend || !s.work || !s.wake) return false;
	InterlockedExchange(&s.mode, kModeWriter);
	HANDLE t = CreateThread(nullptr, 0, &WriterThread, &s, 0, nullptr);
	if (!t)
	{
		InterlockedExchange(&s.mode, kModeSync);
		return false;
	}
	CloseHandle(t);
	return true;
}

inline Counters Read(State& s, bool bounded)
{
	Counters c = {};
	if (!AcquireBounded(s, bounded)) return c;
	c = s.c;
	ReleaseSRWLockExclusive(&s.lock);
	return c;
}
}  // namespace vplogq
