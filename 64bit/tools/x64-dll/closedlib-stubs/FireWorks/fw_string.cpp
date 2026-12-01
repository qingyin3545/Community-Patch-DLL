// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The non-inline members of FStringA and FStringW the DLL uses (SPEC.md section 6). The storage is forced by the
// header's inline code: the string object holds a pointer to its characters, and a 12-byte header (FStringAData /
// FStringWData) sits directly before them. Heap buffers come from new byte[], because the header's inline Release
// frees them with delete[] (byte*). The empty string points at the shared header the host returns.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FString.h>

#include <string.h>
#include <string>

namespace
{
// The buffer operations shared by the narrow and the wide string. Data is the header type, Char the character type,
// Granule the step of (capacity + 1): 32 characters for FStringA, 16 for FStringW.
template<class Data, class Char, int Granule>
struct Buffer
{
	static Data* HeaderOf(Char* pChars)
	{
		return reinterpret_cast<Data*>(pChars) - 1;
	}

	// The smallest capacity c >= n with (c + 1) a multiple of the granule.
	static int CapacityFor(int n)
	{
		return ((n + Granule) / Granule) * Granule - 1;
	}

	// A new heap buffer for `capacity` characters plus the terminator; empty.
	static Char* Allocate(int capacity)
	{
		const size_t uiBytes = sizeof(Data) + (static_cast<size_t>(capacity) + 1) * sizeof(Char);
		byte* pRaw = new byte[uiBytes];
		Data* pData = reinterpret_cast<Data*>(pRaw);
		pData->m_iAllocLength = capacity;
		pData->m_iDataLength = 0;
		pData->m_bLocked = 0;
		pData->m_bFixed = 0;
		Char* pChars = reinterpret_cast<Char*>(pData + 1);
		memset(pChars, 0, (static_cast<size_t>(capacity) + 1) * sizeof(Char));
		return pChars;
	}

	// Frees a buffer unless it is the shared empty header or a fixed one.
	static void Free(Data* pData, const Data* pShared)
	{
		if(pData != NULL && pData != pShared && !pData->m_bFixed)
			delete[] reinterpret_cast<byte*>(pData);
	}

	// True when the buffer cannot be replaced (a fixed buffer the caller provided).
	static bool IsFixed(const Data* pData, const Data* pShared)
	{
		return pData != pShared && pData->m_bFixed != 0;
	}

	static void SetLength(Char*& pChars, const Data* pShared, int iLength)
	{
		if(iLength < 0)
			iLength = 0;
		Data* pData = HeaderOf(pChars);
		if(pData == pShared && iLength == 0)
			return;	// the shared empty header stays as it is
		if(pData == pShared || iLength > pData->m_iAllocLength)
		{
			if(IsFixed(pData, pShared))
			{
				iLength = pData->m_iAllocLength;
			}
			else
			{
				Char* pNew = Allocate(CapacityFor(iLength));
				const int iKeep = MIN(pData->m_iDataLength, iLength);
				if(iKeep > 0)
					memcpy(pNew, pChars, static_cast<size_t>(iKeep) * sizeof(Char));
				Free(pData, pShared);
				pChars = pNew;
				pData = HeaderOf(pChars);
			}
		}
		pData->m_iDataLength = iLength;
		pChars[iLength] = 0;
	}

	static void Copy(Char*& pChars, const Data* pShared, int iLength, const Char* pSource, int iFirst)
	{
		if(iLength < 0 || iFirst < 0)
			return;
		if(pSource == pChars)
			return;	// copying the string onto itself changes nothing
		if(iLength == 0 || pSource == NULL)
		{
			SetLength(pChars, pShared, 0);
			return;
		}
		const Char* pFrom = pSource + iFirst;
		Data* pData = HeaderOf(pChars);
		if(pData == pShared || iLength > pData->m_iAllocLength)
		{
			if(IsFixed(pData, pShared))
			{
				iLength = pData->m_iAllocLength;
			}
			else
			{
				// The source may lie in the old buffer: copy before releasing it.
				Char* pNew = Allocate(CapacityFor(iLength));
				memcpy(pNew, pFrom, static_cast<size_t>(iLength) * sizeof(Char));
				Free(pData, pShared);
				pChars = pNew;
				pData = HeaderOf(pChars);
				pData->m_iDataLength = iLength;
				pChars[iLength] = 0;
				return;
			}
		}
		memmove(pChars, pFrom, static_cast<size_t>(iLength) * sizeof(Char));
		pData->m_iDataLength = iLength;
		pChars[iLength] = 0;
	}

	static void SetAt(Char*& pChars, const Data* pShared, int iIndex, int iLength, const Char* pSource, int iFirst)
	{
		if(iLength <= 0 || iFirst < 0 || pSource == NULL)
			return;
		Data* pData = HeaderOf(pChars);
		const int iCurrent = pData->m_iDataLength;
		if(static_cast<unsigned int>(iIndex) > static_cast<unsigned int>(iCurrent))
			return;
		const Char* pFrom = pSource + iFirst;
		int iNewLength = iIndex + iLength > iCurrent ? iIndex + iLength : iCurrent;
		if(pData == pShared || iNewLength > pData->m_iAllocLength)
		{
			if(IsFixed(pData, pShared))
			{
				iNewLength = pData->m_iAllocLength;
				iLength = iNewLength - iIndex;
				if(iLength <= 0)
					return;
			}
			else
			{
				// The source may lie in the old buffer: fill the new one before releasing the old.
				Char* pNew = Allocate(CapacityFor(iNewLength));
				if(iCurrent > 0)
					memcpy(pNew, pChars, static_cast<size_t>(iCurrent) * sizeof(Char));
				memcpy(pNew + iIndex, pFrom, static_cast<size_t>(iLength) * sizeof(Char));
				Free(pData, pShared);
				pChars = pNew;
				pData = HeaderOf(pChars);
				pData->m_iDataLength = iNewLength;
				pChars[iNewLength] = 0;
				return;
			}
		}
		memmove(pChars + iIndex, pFrom, static_cast<size_t>(iLength) * sizeof(Char));
		pData->m_iDataLength = iNewLength;
		pChars[iNewLength] = 0;
	}
};

typedef Buffer<FStringA::FStringAData, char, 32> NarrowBuffer;
typedef Buffer<FStringW::FStringWData, wchar, 16> WideBuffer;
}

//---------------------------------------------------------------------------------------------------------------------
// FStringA

void FStringA::Copy(int iLength, LPCSTR lpszSource, int iFirst)
{
	NarrowBuffer::Copy(m_pszString, FStringA_GetStringInitData(), iLength, lpszSource, iFirst);
}

void FStringA::SetAt(int iIndex, int iLength, LPCSTR lpszSource, int iFirst)
{
	NarrowBuffer::SetAt(m_pszString, FStringA_GetStringInitData(), iIndex, iLength, lpszSource, iFirst);
}

void FStringA::SetLength(size_t iLength)
{
	NarrowBuffer::SetLength(m_pszString, FStringA_GetStringInitData(), static_cast<int>(iLength));
}

int FStringA::Replace(char chOld, char chNew)
{
	if(chOld == chNew)
		return 0;
	const int iLength = GetData()->m_iDataLength;
	int iCount = 0;
	for(int i = 0; i < iLength; ++i)
	{
		if(m_pszString[i] == chOld)
		{
			m_pszString[i] = chNew;
			++iCount;
		}
	}
	return iCount;
}

//---------------------------------------------------------------------------------------------------------------------
// FStringW

void FStringW::Copy(int iLength, LPCWSTR lpszSource, int iFirst)
{
	WideBuffer::Copy(m_pszString, FStringW_GetStringInitData(), iLength, lpszSource, iFirst);
}

void FStringW::SetLength(size_t iLength)
{
	WideBuffer::SetLength(m_pszString, FStringW_GetStringInitData(), static_cast<int>(iLength));
}

void FStringW::ExtractFileTitle(FStringW& szDest, wchar chPathDelimiter) const
{
	const wchar* pChars = m_pszString;
	const int iLength = GetData()->m_iDataLength;
	// The part after the last delimiter; without one, the part after the first ':'; else the whole string.
	int iStart = 0;
	int iLastDelimiter = -1;
	for(int i = 0; i < iLength; ++i)
	{
		if(pChars[i] == chPathDelimiter)
			iLastDelimiter = i;
	}
	if(iLastDelimiter >= 0)
	{
		iStart = iLastDelimiter + 1;
	}
	else
	{
		for(int i = 0; i < iLength; ++i)
		{
			if(pChars[i] == L':')
			{
				iStart = i + 1;
				break;
			}
		}
	}
	szDest.Copy(iLength - iStart, pChars + iStart);
}

void FStringW::CopyToUTF8(FStringA* pkOutput) const
{
	if(pkOutput == NULL)
		return;
	const int iLength = GetData()->m_iDataLength;
	if(iLength == 0)
	{
		pkOutput->Copy(0, "");
		return;
	}
	const int iBytes = WideCharToMultiByte(CP_UTF8, 0, m_pszString, iLength, NULL, 0, NULL, NULL);
	if(iBytes <= 0)
	{
		pkOutput->Copy(0, "");
		return;
	}
	std::string kUtf8(static_cast<size_t>(iBytes), '\0');
	WideCharToMultiByte(CP_UTF8, 0, m_pszString, iLength, &kUtf8[0], iBytes, NULL, NULL);
	pkOutput->Copy(iBytes, kUtf8.data());
}
