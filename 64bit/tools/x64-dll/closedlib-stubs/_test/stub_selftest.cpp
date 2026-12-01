// Self-test for the issue 1005 libraries: Lua 5.1.4 (lua51_x64.dll), the FLua members (FLua.lib, the clean-room
// sources of ticket 0933, D332) and the stub log (CvGameDatabase.lib until issue 1402, CvLocalization.lib until issue
// 1703: both are real libraries now, tools/x64-dll/cvgamedatabase/ and cvlocalization/).
//
// Compiled against the fork's headers exactly as the DLL sees them (CvGameDatabaseAPI / CvLocalizationAPI
// left as __declspec(dllimport)), so every call goes through an __imp_ pointer as in the DLL. Checks results,
// then flushes the log and checks its content. Exit code 0 = pass. Build and run: see run_selftest.py.
//
// FLua::Details::Error is the library's (FLua.lib); the test catches its text through FLua::SetErrorHandler.
// The FLua expectations are the 32-bit library's behaviour as the clean-room kit records it (ticket 0933): a nil
// value is held as LUA_REFNIL and is Valid(); an error reaches the handler as "Runtime Error: <message>".

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <share.h>
#include <string.h>
#include <string>
#include <new>
#include <tchar.h>
#include <assert.h>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <FireWorks/FFireTypes.h>
#include <FireWorks/FAssert.h>
#include <FireWorks/FCriticalSection.h>
#undef FAssert
#define FAssert(expr) ((void)0)
// FLua.h itself is `#error` on upstream master (#13489, dae4c612e; issue 3511); its body is unchanged since
// Release-5.4.8, so include the headers it includes (the same declarations on both).
#include <FireWorks/FLua/include/FLuaTypes.h>
#include <FireWorks/FLua/include/FLuaGlobalData.h>
#include <FireWorks/FLua/include/FLuaStaticFunctions.h>
#include <FireWorks/FLua/include/FLuaTypeExposure.h>
#include <FireWorks/FLua/include/FLuaPointerProtection.h>
#include "stublog.h"

static int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++g_fail; } } while (0)

static char g_lastError[512];
static void CaptureError(const TCHAR* szError)
{
	strncpy_s(g_lastError, sizeof(g_lastError), szError, _TRUNCATE);
}

static int RaiseError(lua_State* L)
{
	return luaL_error(L, "boom %d", 7);
}

static int SetGlobalFromUserdata(lua_State* L)
{
	int* p = (int*)lua_touserdata(L, 1);
	lua_pushinteger(L, *p);
	lua_setfield(L, LUA_GLOBALSINDEX, "fromC");
	return 0;
}

int main()
{
	// No library source calls STUB_CALL since ticket 0933 (the clean-room sources do not log), so the logger is
	// exercised by a test site of its own: the first-call line now, the COUNT block at the flushes.
	STUB_CALL("selftest", "int __cdecl main(void)");

	// CvGameDatabase (issue 1402) and CvLocalization (issues 1701/1703) are real libraries with their own A/B
	// (tools/x64-dll/cvgamedatabase/, tools/x64-dll/cvlocalization/); their stub groups are deleted.

	// --- Lua 5.1.4: real
	{
		lua_State* L = luaL_newstate();
		luaL_openlibs(L);
		CHECK(luaL_loadstring(L, "return _VERSION, 7 * 6") == 0);
		CHECK(lua_pcall(L, 0, 2, 0) == 0);
		CHECK(strcmp(lua_tostring(L, -2), "Lua 5.1") == 0);
		CHECK(lua_tointeger(L, -1) == 42);
		lua_settop(L, 0);

		// number -> integer like the game's x87 fistp: round half to even; out of range -> INT_MIN
		const double in[] = { 1.5, 2.5, -1.5, 1.7, -1.7, 0.49999999999999994, 3e9, -3e9 };
		const lua_Integer want[] = { 2, 2, -2, 2, -2, 0, (lua_Integer)(-2147483647 - 1), (lua_Integer)(-2147483647 - 1) };
		for (int i = 0; i < 8; ++i)
		{
			lua_pushnumber(L, in[i]);
			lua_Integer got = lua_tointeger(L, -1);
			if (got != want[i])
				printf("FAIL lua_tointeger(%.17g) = %lld, want %lld\n", in[i], (long long)got, (long long)want[i]);
			g_fail += (got != want[i]);
			lua_pop(L, 1);
		}
		CHECK(luaL_loadstring(L, "return string.sub('abcdef', 2.5, 4.5)") == 0 && lua_pcall(L, 0, 1, 0) == 0);
		CHECK(strcmp(lua_tostring(L, -1), "bcd") == 0);	// 2.5 -> 2, 4.5 -> 4 (truncation would give the same; see next)
		lua_settop(L, 0);
		CHECK(luaL_loadstring(L, "return string.sub('abcdef', 1.7, 3.7)") == 0 && lua_pcall(L, 0, 1, 0) == 0);
		CHECK(strcmp(lua_tostring(L, -1), "bcd") == 0);	// 1.7 -> 2, 3.7 -> 4 (truncation would give "abc")
		lua_settop(L, 0);

		// FLua members (FLua.lib)
		FLua::SetErrorHandler(&CaptureError);
		lua_pushstring(L, "held");
		alignas(FLua::Value) unsigned char buf[sizeof(FLua::Value)];
		FLua::Value* v = new (buf) FLua::Value(L, -1);
		lua_pop(L, 1);
		CHECK(v->Valid() && v->GetLuaState() == L);
		lua_rawgeti(L, LUA_REGISTRYINDEX, v->GetRef());
		CHECK(lua_isstring(L, -1) && strcmp(lua_tostring(L, -1), "held") == 0);
		lua_pop(L, 1);
		lua_pushnil(L);
		v->Set(L, -1);
		lua_pop(L, 1);
		CHECK(v->Valid() && v->GetRef() == LUA_REFNIL);	// nil is held as LUA_REFNIL (the 32-bit library's rule)
		CHECK(v->Push() && lua_isnil(L, -1));
		lua_pop(L, 1);
		v->~Value();
		CHECK(!v->Valid());

		int payload = 99;
		CHECK(FLua::Details::CCallWithErrorHandling(L, &SetGlobalFromUserdata, &payload));
		lua_getfield(L, LUA_GLOBALSINDEX, "fromC");
		CHECK(lua_tointeger(L, -1) == 99);
		lua_pop(L, 1);
		int top = lua_gettop(L);
		CHECK(!FLua::Details::CCallWithErrorHandling(L, &RaiseError, NULL));
		CHECK(lua_gettop(L) == top);
		CHECK(strstr(g_lastError, "Runtime Error: ") == g_lastError && strstr(g_lastError, "boom 7") != NULL);
		lua_close(L);
	}

	// --- stub log
	StubLog_Flush();
	char log[1 << 16] = { 0 };
	FILE* f = _fsopen(StubLog_Path(), "rb", _SH_DENYNO);	// the log stays open for writing
	CHECK(f != NULL);
	if (f)
	{
		fread(log, 1, sizeof(log) - 1, f);
		fclose(f);
	}
	CHECK(strstr(log, "#\tcv64-stublog 1") != NULL);
	CHECK(strstr(log, "FIRST\tseq=1\t") != NULL);
	CHECK(strstr(log, "selftest\tint __cdecl main(void)") != NULL);
	CHECK(strstr(log, "#\tflush 1\t") != NULL);
	printf("log: %s\n%s", StubLog_Path(), g_fail ? "SELFTEST FAILED\n" : "SELFTEST PASSED\n");
	return g_fail ? 1 : 0;
}
