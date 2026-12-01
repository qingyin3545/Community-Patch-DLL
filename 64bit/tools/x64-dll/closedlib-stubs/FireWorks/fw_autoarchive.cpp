// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The out-of-sync bookkeeping of multiplayer games: FAutoArchive, FAutoVariableBase and the FSerialization::toString
// overloads of FAutoVariableBase.h (SPEC.md section 8), plus the FDebugHelper singleton (section 9).
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FString.h>
#include "CvString.h"
#include <FireWorks/FAutoArchive.h>
#include <FireWorks/FAutoVariableBase.h>
#include <FireWorks/Win32/FDebugHelper.h>

#include <stdio.h>

namespace
{
bool s_bCallStacksEnabled = false;
}

//---------------------------------------------------------------------------------------------------------------------
// FAutoArchive

FAutoArchive::FAutoArchive()
{
}

FAutoArchive::~FAutoArchive()
{
}

void FAutoArchive::add(FAutoVariableBase& kVariable)
{
	m_contents.push_back(&kVariable);
}

void FAutoArchive::saveDelta(FDataStream& saveTo, std::vector<std::pair<std::string, std::string> >& /*callStacks*/) const
{
	const unsigned int uiCount = static_cast<unsigned int>(m_deltas.size());
	saveTo << uiCount;
	for(std::set<FAutoVariableBase*>::const_iterator it = m_deltas.begin(); it != m_deltas.end(); ++it)
	{
		// Only a registered variable is written: its index in the registration order, then its own delta.
		for(size_t i = 0; i < m_contents.size(); ++i)
		{
			if(m_contents[i] == *it)
			{
				const unsigned int uiIndex = static_cast<unsigned int>(i);
				saveTo << uiIndex;
				(*it)->saveDelta(saveTo);
				break;
			}
		}
	}
	m_deltas.clear();
}

void FAutoArchive::clearDelta()
{
	for(std::set<FAutoVariableBase*>::const_iterator it = m_deltas.begin(); it != m_deltas.end(); ++it)
		(*it)->clearDelta();
	m_deltas.clear();
}

void FAutoArchive::reset()
{
	for(size_t i = 0; i < m_contents.size(); ++i)
		m_contents[i]->reset();
}

bool FAutoArchive::hasDeltas() const
{
	return !m_deltas.empty();
}

void FAutoArchive::EnableCallStacks(bool bState)
{
	s_bCallStacksEnabled = bState;
}

bool FAutoArchive::AreCallStacksEnabled()
{
	return s_bCallStacksEnabled;
}

//---------------------------------------------------------------------------------------------------------------------
// FAutoVariableBase

FAutoVariableBase::FAutoVariableBase(const std::string& name, FAutoArchive& owner)
#if !defined(FINAL_RELEASE) || defined(VPDEBUG)
	: m_lastCallStackToChangeThisVariable()
	, m_callStackRemark()
	, m_callStackTracking(false)
#endif
{
	owner.add(*this);
	owner.setVariableName(*this, name);
}

FAutoVariableBase::~FAutoVariableBase()
{
}

std::string FAutoVariableBase::debugDump(const std::vector<std::pair<std::string, std::string> >& /*callStacks*/) const
{
	return std::string("Variable Out Of Sync : ") + name();
}

//---------------------------------------------------------------------------------------------------------------------
// FSerialization::toString

namespace FSerialization
{
std::string toString(const bool& source)
{
	return source ? "true" : "false";
}

std::string toString(const char& /*source*/)
{
	return std::string();
}

std::string toString(const unsigned char& source)
{
	char sz[16];
	sprintf_s(sz, "%uhh", static_cast<unsigned int>(source));
	return sz;
}

std::string toString(const int& source)
{
	char sz[16];
	sprintf_s(sz, "%d", source);
	return sz;
}

std::string toString(const unsigned int& source)
{
	char sz[16];
	sprintf_s(sz, "%ud", source);
	return sz;
}
}

//---------------------------------------------------------------------------------------------------------------------
// FDebugHelper

FDebugHelper* FDebugHelper::pInstance = NULL;

FDebugHelper::FDebugHelper()
	: hCurrentProcess(GetCurrentProcess())
	, m_pExceptionTextCB(NULL)
	, m_pkCaptureStackBackTrace(NULL)
{
}

FDebugHelper& FDebugHelper::GetInstance()
{
	// Created on the first call (thread-safe static initialisation) and never destroyed.
	static FDebugHelper* const s_pInstance = (pInstance = new FDebugHelper());
	return *s_pInstance;
}

bool FDebugHelper::LoadSymbols(HMODULE /*hModule*/)
{
	// Product rule (SPEC.md 9): the 64-bit product loads no debug symbols.
	return false;
}
