// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// FCRC and g_CRC32 (a reflected table CRC without a final XOR), FTimer::Read (the performance counter in seconds) and
// FCriticalSection (a recursive lock over a Win32 critical section). SPEC.md sections 4 and 5.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FCrc32.h>
#include <FireWorks/FTimer.h>
#include <FireWorks/FCriticalSection.h>

//---------------------------------------------------------------------------------------------------------------------
// FCRC

// Constructed during static initialisation, before any code of the DLL runs.
FCRC g_CRC32;

FCRC::FCRC(dword polynomial)
	: m_polynomial(polynomial)
	, m_magic(0)
{
	InitTable(polynomial);
}

FCRC::~FCRC()
{
}

void FCRC::InitTable(dword polynomial)
{
	// The table of the reflected (least significant bit first) algorithm: entry n is the register after shifting
	// the byte n through eight steps of the polynomial.
	for(dword n = 0; n < 256; ++n)
	{
		dword r = n;
		for(int bit = 0; bit < 8; ++bit)
			r = (r & 1) ? ((r >> 1) ^ polynomial) : (r >> 1);
		m_table[n] = r;
	}
	m_polynomial = polynomial;
	// The register value a message followed by its own complemented CRC leaves (kept for reference only).
	m_magic = Calc("\0\0\0\0", 4);
}

dword FCRC::Calc(const void* pBuf, int nLen, dword crc) const
{
	const unsigned char* p = static_cast<const unsigned char*>(pBuf);
	for(int i = 0; i < nLen; ++i)
		crc = m_table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
	return crc;
}

//---------------------------------------------------------------------------------------------------------------------
// FTimer

__int64 FTimer::m_qMark = 0;
__int64 FTimer::m_qRate = 0;
double FTimer::m_fFreq = 0.0;

double FTimer::Read(__int64 offset)
{
	LARGE_INTEGER now;
	if(m_qRate == 0)
	{
		// First call: time zero is now.
		LARGE_INTEGER rate;
		QueryPerformanceFrequency(&rate);
		QueryPerformanceCounter(&now);
		m_qMark = now.QuadPart;
		m_fFreq = 1.0 / static_cast<double>(rate.QuadPart);
		m_qRate = rate.QuadPart;
	}
	QueryPerformanceCounter(&now);
	const __int64 qFrom = (offset != 0) ? offset : m_qMark;
	return static_cast<double>(now.QuadPart - qFrom) * m_fFreq;
}

//---------------------------------------------------------------------------------------------------------------------
// FCriticalSection

FCriticalSection::FCriticalSection()
{
	InitializeCriticalSection(&m_kCriticalSection);
}

FCriticalSection::~FCriticalSection()
{
	DeleteCriticalSection(&m_kCriticalSection);
}

void FCriticalSection::Enter()
{
	EnterCriticalSection(&m_kCriticalSection);
}

void FCriticalSection::Leave()
{
	LeaveCriticalSection(&m_kCriticalSection);
}
