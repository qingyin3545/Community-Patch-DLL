// Ticket 0879: the block "0879 GAME FOLDER CALLS" of server/src/remote/srv_remote_lua.cpp (extracted into
// gamefolder.gen.h by run_gamefolder_test.py) on its own: which Lua names it takes, and that a call inside its scope
// resolves relative paths against the game folder while the run folder is the working folder again afterwards.
// Usage: test_gamefolder.exe WORKDIR  (WORKDIR exists and is empty; the program makes WORKDIR\run and WORKDIR\game...)
// Prints PASS/FAIL lines and "RESULT passed/total"; exit 0 only when every case passed.
// Written 2026-11-29 for this repository (GPL-3.0-or-later).
#include "gamefolder.gen.h"
#include <stdio.h>
#include <fstream>
#include <string>

static int s_pass = 0, s_total = 0;

static void Check(const char* name, bool ok, const std::wstring& detail = L"")
{
	++s_total;
	s_pass += ok ? 1 : 0;
	printf("%s %s", ok ? "PASS" : "FAIL", name);
	if(!ok && !detail.empty())
		printf(" -- %ls", detail.c_str());
	printf("\n");
}

static std::wstring Cwd()
{
	wchar_t w[2048] = L"";
	GetCurrentDirectoryW(2048, w);
	return w;
}

static bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// What the DLL's CreateMPMP does with relative names: a folder tree, a file by ofstream (char path), a copy.
static bool DllLikeWrites(const char* szTag)
{
	CreateDirectoryA("Assets", NULL);
	CreateDirectoryA("Assets\\DLC", NULL);
	CreateDirectoryA("Assets\\DLC\\VP_MODPACK", NULL);
	std::string f = std::string("Assets\\DLC\\VP_MODPACK\\") + szTag + ".txt";
	std::ofstream o(f.c_str());
	o << "0879 " << szTag << "\n";
	o.close();
	return !!o;
}

struct ThreadArg
{
	const wchar_t* game;
	HANDLE hStarted;
	volatile LONG entered;
};

static DWORD WINAPI Second(LPVOID p)
{
	ThreadArg* a = (ThreadArg*)p;
	SetEvent(a->hStarted);
	gamefolder::CwdScope s(a->game);	// waits for the first scope's lock
	InterlockedExchange(&a->entered, 1);
	return 0;
}

int wmain(int argc, wchar_t** argv)
{
	if(argc < 2)
	{
		printf("usage: test_gamefolder.exe WORKDIR\n");
		return 2;
	}
	const std::wstring work = argv[1];
	const std::wstring run = work + L"\\run";
	const std::wstring game = work + L"\\game \x00e4\x00f6 folder";	// a space and non-ASCII letters, as a player's may have
	CreateDirectoryW(run.c_str(), NULL);
	CreateDirectoryW(game.c_str(), NULL);
	if(!SetCurrentDirectoryW(run.c_str()))
	{
		printf("cannot enter %ls\n", run.c_str());
		return 2;
	}

	// 1. names
	const char* yes[] = {"Game.DeleteMPMP", "Game.CreateMPMP", "Game.WriteMPMP", "Game.CopyModDataToMPMP", "Game.AddUIAddinToMPMP"};
	for(size_t i = 0; i < sizeof(yes) / sizeof(yes[0]); ++i)
	{
		char n[96];
		sprintf_s(n, "names: %s is one of the Modpack Maker's", yes[i]);
		Check(n, gamefolder::IsGameFolderFunc(yes[i]));
	}
	const char* no[] = {"Game.CreateMPMPX", "Game.GetActivePlayer", "Map.CreateMPMP", "CreateMPMP", "game.CreateMPMP",
	                    "Game.", "Game", "", "Player.WriteMPMP", "Game.WriteMPMP.x"};
	for(size_t i = 0; i < sizeof(no) / sizeof(no[0]); ++i)
	{
		char n[96];
		sprintf_s(n, "names (negative): \"%s\" is not", no[i]);
		Check(n, !gamefolder::IsGameFolderFunc(no[i]));
	}
	Check("names (negative): NULL is not", !gamefolder::IsGameFolderFunc(NULL));
	Check("names: kNumFuncs is 5", gamefolder::kNumFuncs == 5);

	// 2. a call inside the scope: the game folder is the working folder, relative writes land there; afterwards the run
	// folder again, and nothing was written into it
	{
		gamefolder::CwdScope s(game.c_str());
		Check("scope: Set() for an existing game folder", s.Set(), Cwd());
		Check("scope: GetCurrentDirectory names the game folder inside", _wcsicmp(Cwd().c_str(), game.c_str()) == 0, Cwd());
		Check("scope: the DLL-like relative writes succeed", DllLikeWrites("create"));
		Check("scope: Restore() true", s.Restore());
		Check("scope: the run folder is the working folder after Restore", _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
		Check("scope: a second Restore() is harmless", s.Restore() && _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
	}
	Check("scope: the file is in the game folder", Exists(game + L"\\Assets\\DLC\\VP_MODPACK\\create.txt"));
	Check("scope: nothing was written into the run folder", !Exists(run + L"\\Assets"));

	// 3. the destructor alone sets the run folder again
	{
		gamefolder::CwdScope s(game.c_str());
		DllLikeWrites("dtor");
	}
	Check("dtor: the run folder is the working folder after the scope", _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
	Check("dtor: the file is in the game folder", Exists(game + L"\\Assets\\DLC\\VP_MODPACK\\dtor.txt"));

	// 4. nested scopes (the lock is re-entrant): the inner one sets the game folder again, the outer one the run folder
	{
		gamefolder::CwdScope outer(game.c_str());
		{
			gamefolder::CwdScope inner(game.c_str());
			Check("nested: the inner scope is set", inner.Set());
		}
		Check("nested: the game folder after the inner scope", _wcsicmp(Cwd().c_str(), game.c_str()) == 0, Cwd());
	}
	Check("nested: the run folder after the outer scope", _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());

	// 5. negative: no folder, an empty one, a missing one: nothing set, the call runs in the run folder as before
	struct Bad
	{
		const char* name;
		std::wstring dir;
		bool null;
		DWORD want;
	} bad[] = {{"NULL", L"", true, ERROR_INVALID_PARAMETER},
	           {"empty", L"", false, ERROR_INVALID_PARAMETER},
	           {"missing", work + L"\\no such folder", false, ERROR_FILE_NOT_FOUND}};
	for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
	{
		char n[128];
		{
			gamefolder::CwdScope s(bad[i].null ? NULL : bad[i].dir.c_str());
			sprintf_s(n, "negative %s: Set() false", bad[i].name);
			Check(n, !s.Set());
			sprintf_s(n, "negative %s: Error() is %lu or a not-found code", bad[i].name, bad[i].want);
			Check(n, s.Error() == bad[i].want || (bad[i].want == ERROR_FILE_NOT_FOUND && s.Error() == ERROR_PATH_NOT_FOUND),
			      std::to_wstring(s.Error()));
			sprintf_s(n, "negative %s: the working folder is unchanged", bad[i].name);
			Check(n, _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
			sprintf_s(n, "negative %s: Restore() true (nothing to undo)", bad[i].name);
			Check(n, s.Restore());
		}
		sprintf_s(n, "negative %s: the run folder after the scope", bad[i].name);
		Check(n, _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
	}
	Check("negative: no Assets folder was made anywhere but the game folder", !Exists(run + L"\\Assets") &&
	      !Exists(work + L"\\no such folder"));

	// 6. two threads: the second scope waits for the first to end
	{
		ThreadArg a = {game.c_str(), CreateEventW(NULL, TRUE, FALSE, NULL), 0};
		HANDLE h = NULL;
		{
			gamefolder::CwdScope s(game.c_str());
			h = CreateThread(NULL, 0, Second, &a, 0, NULL);
			WaitForSingleObject(a.hStarted, 5000);
			Sleep(200);
			Check("lock: the second thread's scope waits while the first holds it", a.entered == 0);
		}
		const DWORD w = WaitForSingleObject(h, 5000);
		Check("lock: the second thread's scope ran after the first ended", w == WAIT_OBJECT_0 && a.entered == 1);
		CloseHandle(h);
		CloseHandle(a.hStarted);
		Check("lock: the run folder after both", _wcsicmp(Cwd().c_str(), run.c_str()) == 0, Cwd());
	}

	printf("RESULT %d/%d\n", s_pass, s_total);
	return s_pass == s_total ? 0 : 1;
}
