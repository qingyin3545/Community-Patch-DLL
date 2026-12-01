// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// FLua: registry references to Lua values (FLua::Value, FLua::Table::Push), error reporting through the current
// error handler and protected calls of C functions (SPEC.md section 11). A thin layer over the Lua 5.1 C API.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FCriticalSection.h>
extern "C"
{
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
}
#include <FireWorks/FLua/include/FLuaTypes.h>

#include <stdarg.h>
#include <stdio.h>

namespace
{
// Pushes a copy of the value at `index`; an index above the stack top reads as nil.
void PushStackValue(lua_State* L, int index)
{
	const int top = lua_gettop(L);
	const bool bBeyondTop = (index > 0 && index > top) || (index < 0 && index > LUA_REGISTRYINDEX && -index > top);
	if(bBeyondTop)
		lua_pushnil(L);
	else
		lua_pushvalue(L, index);
}

// The longest error text passed to the error handler, in characters; a longer one is cut.
const int kMaxErrorText = 8192;
}

namespace FLua
{
FCriticalSection ms_CriticalSection;

//---------------------------------------------------------------------------------------------------------------------
// Value

Value::Value()
	: m_pkLuaState(NULL)
	, m_iRef(LUA_NOREF)
{
}

Value::Value(const Value& kRhs)
	: m_pkLuaState(NULL)
	, m_iRef(LUA_NOREF)
{
	if(kRhs.Push())
	{
		m_pkLuaState = kRhs.m_pkLuaState;
		m_iRef = luaL_ref(m_pkLuaState, LUA_REGISTRYINDEX);
	}
}

Value::Value(lua_State* L, int iStackIndex)
	: m_pkLuaState(NULL)
	, m_iRef(LUA_NOREF)
{
	Set(L, iStackIndex);
}

Value::~Value()
{
	Unref();
}

const Value& Value::operator=(const Value& kRhs)
{
	if(this != &kRhs)
	{
		Unref();
		if(kRhs.Push())
		{
			m_pkLuaState = kRhs.m_pkLuaState;
			m_iRef = luaL_ref(m_pkLuaState, LUA_REGISTRYINDEX);
		}
	}
	return *this;
}

void Value::Set(lua_State* L, int iStackIndex)
{
	// Releasing first frees the old reference number for the new value.
	Unref();
	if(L == NULL)
		return;
	PushStackValue(L, iStackIndex);
	m_iRef = luaL_ref(L, LUA_REGISTRYINDEX);	// pops the copy; a nil value gives LUA_REFNIL
	m_pkLuaState = L;
}

void Value::Unref()
{
	if(m_pkLuaState != NULL && m_iRef != LUA_NOREF)
		luaL_unref(m_pkLuaState, LUA_REGISTRYINDEX, m_iRef);
	m_pkLuaState = NULL;
	m_iRef = LUA_NOREF;
}

bool Value::Push() const
{
	if(m_pkLuaState == NULL || m_iRef == LUA_NOREF)
		return false;
	lua_rawgeti(m_pkLuaState, LUA_REGISTRYINDEX, m_iRef);
	return true;
}

//---------------------------------------------------------------------------------------------------------------------
// Table

bool Table::Push() const
{
	if(!m_kLuaVal.Push())
		return false;
	lua_State* L = m_kLuaVal.GetLuaState();
	if(lua_istable(L, -1))
		return true;
	lua_pop(L, 1);
	return false;
}

//---------------------------------------------------------------------------------------------------------------------
// Error handling

void ErrorHandler::operator()(const TCHAR* szError) const
{
	if(m_pkClass != NULL)
	{
		(m_pkClass->*m_pfnFunc)(szError);
	}
	else
	{
		ErrorHandlerStaticFunc pfn = Details::UnsafeCast<ErrorHandlerStaticFunc>(m_pfnFunc);
		pfn(szError);
	}
}

namespace Details
{
void Error(const TCHAR* szFormat, ...)
{
	TCHAR szText[kMaxErrorText];
	va_list args;
	va_start(args, szFormat);
	_vsntprintf_s(szText, kMaxErrorText, _TRUNCATE, szFormat, args);
	va_end(args);
	ErrorHandlerHolder::Get()(szText);
}

bool CCallWithErrorHandling(lua_State* L, lua_CFunction pfn, void* pvUserData)
{
	if(lua_cpcall(L, pfn, pvUserData) == 0)
		return true;
	// The error object is on the stack: report its text, then remove it.
	const char* szMessage = lua_tostring(L, -1);
	Error(_T("Runtime Error: %s"), szMessage != NULL ? szMessage : "(null)");
	lua_pop(L, 1);
	return false;
}
}
}
