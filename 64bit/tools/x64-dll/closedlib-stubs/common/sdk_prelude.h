// sdk_prelude.h - what the published SDK headers expect to have been included before them.
//
// Provenance: written 2026-11-29 from the open-source game DLL's precompiled header
// CvGameCoreDLL_Expansion2/CvGameCoreDLLPCH.h of the Community-Patch-DLL fork at commit 8459e414d (that file and the
// SDK header folders are unchanged at ac472986a); it takes the includes and typedefs that file gives the headers.
//
// The SDK headers (include/FirePlace/include/FireWorks, include/CvGameCoreDLLUtil/include,
// include/CvWorldBuilderMap/include, ...) are not self-contained. In the game DLL they compile after the DLL's
// precompiled header has included Windows.h, the C++ library and a few typedefs. This file gives the same
// declarations, in the same order, so that a source file that includes it first sees the SDK classes with the same
// layout as the DLL does. Both the test programs of this kit and the new library sources may include it.
//
// Include directories it needs (build.py passes them): include/CvGameCoreDLLUtil/include,
// include/FirePlace/include, include/FirePlace/include/FireWorks, include/CvWorldBuilderMap/include,
// include/ThirdPartyLibs/Lua51/include, include/CvLocalization/include, include/CvGameDatabase/include.
#pragma once

#include <assert.h>

#ifndef NDEBUG
#define ASSERT_DIALOGUE(msg) _wassert(_CRT_WIDE(msg), _CRT_WIDE(__FILE__), __LINE__)
#else
#define ASSERT_DIALOGUE(msg) ((void)0)
#endif

#if defined(__clang__)
#define CLOSED_ENUM __attribute__((enum_extensibility(closed)))
#define OPEN_ENUM __attribute__((enum_extensibility(open)))
#define FLAG_ENUM __attribute__((flag_enum))
#define BUILTIN_TRAP() __builtin_trap()
#elif defined(_MSC_VER)
#include <intrin.h>
#define CLOSED_ENUM
#define OPEN_ENUM
#define FLAG_ENUM
#define BUILTIN_TRAP() do { __ud2(); __assume(0); } while(0)
#endif
#if __cplusplus >= 201103L
#define ENUM_META_VALUE [[maybe_unused]]
#else
#define ENUM_META_VALUE
#endif
#define UNUSED_VARIABLE(x) ((void)(x))

#include "CvGameCoreDLLUtil_Win32Headers.h"
#include <MMSystem.h>

#include <algorithm>
#include <vector>
#include <list>
#include <math.h>
#include <tchar.h>
#include <map>
#ifndef _SILENCE_STDEXT_HASH_DEPRECATION_WARNINGS
#define _SILENCE_STDEXT_HASH_DEPRECATION_WARNINGS
#endif
#include <hash_map>
#include <set>
#include <string>
#include <stdexcept>
#include <limits>

typedef unsigned char    byte;
typedef unsigned int     uint;
typedef wchar_t          wchar;

#include <FireWorks/FDefNew.h>
#include <FireWorks/FFireTypes.h>
#include <FireWorks/FAssert.h>
#include <FireWorks/FILogFile.h>
#include <FireWorks/FDataStream.h>
