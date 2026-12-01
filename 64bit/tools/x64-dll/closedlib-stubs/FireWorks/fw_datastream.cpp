// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// FDataStream (the abstract stream), FEndian, the free std::string operators of FStlContainerSerialization.h and
// FMemoryStream (a stream over a memory buffer). SPEC.md sections 2 and 3.
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FMemoryStream.h>
#include <FireWorks/FString.h>
#include "CvString.h"
#include "CvEnums.h"
#include <FireWorks/FStlContainerSerialization.h>

#include <stdexcept>
#include <string.h>

//---------------------------------------------------------------------------------------------------------------------
// FEndian

FEndian::EEndianness FEndian::ms_eTargetEndianness = FEndian::ENDIAN_LITTLE;

FEndian::EEndianness FEndian::GetEndianness()
{
	// Every target of this library is a little-endian x86 or x64 machine.
	return ENDIAN_LITTLE;
}

namespace
{
// Reverses the order of n bytes in place.
void ReverseBytes(void* p, unsigned int n)
{
	unsigned char* b = static_cast<unsigned char*>(p);
	for(unsigned int i = 0; i < n / 2; ++i)
	{
		const unsigned char t = b[i];
		b[i] = b[n - 1 - i];
		b[n - 1 - i] = t;
	}
}

// A copy of a scalar in the byte order the stream wants.
template<typename T>
T InStreamOrder(T value, bool bSwap)
{
	if(bSwap)
		ReverseBytes(&value, sizeof(T));
	return value;
}
}

//---------------------------------------------------------------------------------------------------------------------
// FDataStream: construction and the base class's own virtual functions

FDataStream::FDataStream()
	: m_bEnableCB(true)
	, m_eEndianness(FEndian::ENDIAN_LITTLE)
	, m_uiBytesRead(0)
	, m_uiPosition(0)
{
}

FDataStream::~FDataStream()
{
}

unsigned int FDataStream::GetBytesUsed() const
{
	return m_uiBytesRead;
}

unsigned int FDataStream::GetPosition() const
{
	return m_uiPosition;
}

void FDataStream::SetPosition(unsigned int position)
{
	Rewind();
	Skip(position);
}

void FDataStream::Truncate()
{
}

void FDataStream::Flush()
{
}

unsigned int FDataStream::GetEOF() const
{
	return 0;
}

unsigned int FDataStream::GetSizeLeft() const
{
	return GetEOF() - GetPosition();
}

void FDataStream::CopyToMem(void* /*mem*/)
{
}

void FDataStream::RaiseException(std::exception& kException) const
{
	// Product rule (SPEC.md 2.6): a std::exception-derived object that carries the message.
	throw std::runtime_error(kException.what());
}

//---------------------------------------------------------------------------------------------------------------------
// FDataStream: scalar writes. Each makes exactly one WriteIt call.

void FDataStream::Write(const bool& value)
{
	const unsigned char b = value ? 1 : 0;
	WriteIt(1, &b);
}

void FDataStream::Write(const char& value)
{
	WriteIt(1, &value);
}

void FDataStream::Write(const unsigned char& value)
{
	WriteIt(1, &value);
}

void FDataStream::Write(const INT16& value)
{
	const INT16 v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const UINT16& value)
{
	const UINT16 v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const INT32& value)
{
	const INT32 v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const UINT32& value)
{
	const UINT32 v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const unsigned long& value)
{
	const unsigned long v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const float& value)
{
	const float v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const INT64& value)
{
	const INT64 v = InStreamOrder(value, m_eEndianness != FEndian::GetEndianness());
	WriteIt(sizeof(v), &v);
}

void FDataStream::Write(const UINT64& value)
{
	// The unsigned 64-bit value is written in native order whatever the stream's endianness (SPEC.md 2.8).
	WriteIt(sizeof(value), &value);
}

void FDataStream::Write(const GUID& value)
{
	WriteIt(sizeof(GUID), &value);
}

void FDataStream::Write(const std::string& szName)
{
	const INT32 iLength = static_cast<INT32>(szName.size());
	Write(iLength);
	if(iLength > 0)
		WriteIt(static_cast<unsigned int>(iLength), szName.data());
}

//---------------------------------------------------------------------------------------------------------------------
// FDataStream: scalar reads. Each makes exactly one ReadIt call of the width of the matching write.

void FDataStream::Read(bool& value)
{
	unsigned char b = 0;
	ReadIt(1, &b);
	value = (b != 0);
}

void FDataStream::Read(char& value)
{
	ReadIt(1, &value);
}

void FDataStream::Read(unsigned char& value)
{
	ReadIt(1, &value);
}

void FDataStream::Read(INT16& value)
{
	INT16 v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(UINT16& value)
{
	UINT16 v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(INT32& value)
{
	INT32 v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(UINT32& value)
{
	UINT32 v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(unsigned long& value)
{
	unsigned long v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(float& value)
{
	float v = 0.0f;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(INT64& value)
{
	INT64 v = 0;
	ReadIt(sizeof(v), &v);
	value = InStreamOrder(v, m_eEndianness != FEndian::GetEndianness());
}

void FDataStream::Read(UINT64& value)
{
	ReadIt(sizeof(value), &value);
}

void FDataStream::Read(GUID& value)
{
	ReadIt(sizeof(GUID), &value);
}

void FDataStream::Read(std::string& szName)
{
	ReadString(szName);
}

unsigned int FDataStream::ReadString(std::string& szName)
{
	INT32 iLength = 0;
	Read(iLength);
	if(iLength == 0)
	{
		szName.clear();
		return 0;
	}
	if(iLength < 0 || static_cast<unsigned int>(iLength) > GetSizeLeft())
	{
		szName.clear();
		std::runtime_error kError("FDataStream::Read(std::string&): bad string length in the stream");
		RaiseException(kError);
		return 0;
	}
	szName.resize(static_cast<size_t>(iLength));
	ReadIt(static_cast<unsigned int>(iLength), &szName[0]);
	return static_cast<unsigned int>(iLength);
}

//---------------------------------------------------------------------------------------------------------------------
// The free std::string operators: a 32-bit count, then one 1-byte operation per character.

FDataStream& operator<<(FDataStream& saveTo, const std::string& readFrom)
{
	const unsigned int uiCount = static_cast<unsigned int>(readFrom.size());
	saveTo << uiCount;
	for(size_t i = 0; i < readFrom.size(); ++i)
		saveTo << readFrom[i];
	return saveTo;
}

FDataStream& operator>>(FDataStream& loadFrom, std::string& writeTo)
{
	unsigned int uiCount = 0;
	loadFrom >> uiCount;
	writeTo.clear();
	for(unsigned int i = 0; i < uiCount; ++i)
	{
		char c = 0;
		loadFrom >> c;
		writeTo += c;
	}
	return loadFrom;
}

//---------------------------------------------------------------------------------------------------------------------
// FMemoryStream

namespace
{
// The smallest buffer a growable stream allocates.
const unsigned int kMinimumGrowth = 256;
}

FMemoryStream::FMemoryStream()
	: m_pStart(NULL)
	, m_pData(NULL)
	, m_pStop(NULL)
	, m_pEndOfBuffer(NULL)
	, m_bRealloc(true)
	, m_bReallocMin(false)
	, m_uMemoryPool(0)
	, m_uMemoryTag(0)
{
}

FMemoryStream::~FMemoryStream()
{
	if(m_bRealloc && m_pStart != NULL)
		delete[] m_pStart;
	m_pStart = m_pData = m_pStop = m_pEndOfBuffer = NULL;
}

unsigned int FMemoryStream::ReadIt(unsigned int byteCount, void* buffer)
{
	const unsigned int uiPos = static_cast<unsigned int>(m_pData - m_pStart);
	const unsigned int uiEnd = static_cast<unsigned int>(m_pStop - m_pStart);
	if(uiPos > uiEnd || byteCount > uiEnd - uiPos)
	{
		std::runtime_error kError("FMemoryStream::ReadIt: read past the end of the stream");
		RaiseException(kError);
		return 0;
	}
	if(byteCount > 0)
		memcpy(buffer, m_pData, byteCount);
	m_pData += byteCount;
	m_uiPosition = m_uiBytesRead = uiPos + byteCount;
	return byteCount;
}

unsigned int FMemoryStream::WriteIt(unsigned int byteCount, const void* buffer)
{
	if(byteCount == 0)
		return 0;
	const unsigned int uiPos = static_cast<unsigned int>(m_pData - m_pStart);
	const unsigned int uiEnd = static_cast<unsigned int>(m_pStop - m_pStart);
	const unsigned int uiCapacity = static_cast<unsigned int>(m_pEndOfBuffer - m_pStart);
	const unsigned __int64 uiNeeded = static_cast<unsigned __int64>(uiPos) + byteCount;
	if(uiNeeded > 0xFFFFFFFFull)
	{
		std::runtime_error kError("FMemoryStream::WriteIt: the stream would exceed 4 GB");
		RaiseException(kError);
		return 0;
	}
	if(uiNeeded > uiCapacity)
	{
		if(!m_bRealloc)
		{
			std::runtime_error kError("FMemoryStream::WriteIt: write past the end of a fixed buffer");
			RaiseException(kError);
			return 0;
		}
		// Grow: at least double, at least what the write needs.
		unsigned __int64 uiNewCapacity = static_cast<unsigned __int64>(uiCapacity) * 2;
		if(uiNewCapacity < uiNeeded)
			uiNewCapacity = uiNeeded;
		if(uiNewCapacity < kMinimumGrowth)
			uiNewCapacity = kMinimumGrowth;
		if(uiNewCapacity > 0xFFFFFFFFull)
			uiNewCapacity = 0xFFFFFFFFull;
		char* pNew = new char[static_cast<size_t>(uiNewCapacity)];
		memset(pNew, 0, static_cast<size_t>(uiNewCapacity));
		if(m_pStart != NULL)
		{
			memcpy(pNew, m_pStart, uiEnd < uiCapacity ? uiEnd : uiCapacity);
			delete[] m_pStart;
		}
		m_pStart = pNew;
		m_pEndOfBuffer = pNew + uiNewCapacity;
		m_pStop = pNew + uiEnd;
		m_pData = pNew + uiPos;
	}
	memcpy(m_pData, buffer, byteCount);
	m_pData += byteCount;
	if(m_pData > m_pStop)
		m_pStop = m_pData;
	m_uiPosition = m_uiBytesRead = static_cast<unsigned int>(m_pData - m_pStart);
	return byteCount;
}

void FMemoryStream::Skip(unsigned int deltaByteCount)
{
	const unsigned int uiPos = static_cast<unsigned int>(m_pData - m_pStart) + deltaByteCount;
	m_pData = m_pStart + uiPos;
	m_uiPosition = m_uiBytesRead = uiPos;
	if(uiPos > static_cast<unsigned int>(m_pStop - m_pStart))
	{
		std::runtime_error kError("FMemoryStream::Skip: skip past the end of the stream");
		RaiseException(kError);
	}
}

void FMemoryStream::Rewind()
{
	m_pData = m_pStart;
	m_uiPosition = m_uiBytesRead = 0;
}

void FMemoryStream::Init(int size, const void* data, bool bRealloc)
{
	Uninit();
	const unsigned int uiSize = size > 0 ? static_cast<unsigned int>(size) : 0;
	if(data != NULL)
	{
		// The caller's buffer itself; owned (and released with delete[]) only when bRealloc is set.
		m_pStart = static_cast<char*>(const_cast<void*>(data));
		m_bRealloc = bRealloc;
	}
	else
	{
		// A new buffer of the given size; the stream owns it and may grow it.
		m_pStart = uiSize > 0 ? new char[uiSize] : NULL;
		if(m_pStart != NULL)
			memset(m_pStart, 0, uiSize);
		m_bRealloc = true;
	}
	m_pData = m_pStart;
	m_pStop = m_pStart + uiSize;
	m_pEndOfBuffer = m_pStart + uiSize;
	m_uiPosition = m_uiBytesRead = 0;
}

void FMemoryStream::Uninit()
{
	if(m_bRealloc && m_pStart != NULL)
		delete[] m_pStart;
	m_pStart = m_pData = m_pStop = m_pEndOfBuffer = NULL;
	m_bRealloc = true;
	m_bReallocMin = false;
	m_uiPosition = m_uiBytesRead = 0;
}

bool FMemoryStream::AtEnd() const
{
	return m_pData >= m_pStop;
}

void FMemoryStream::FastFwd()
{
	m_pData = m_pStop;
	m_uiPosition = m_uiBytesRead = static_cast<unsigned int>(m_pStop - m_pStart);
}

void FMemoryStream::Truncate()
{
	m_pStop = m_pStart;
	m_pData = m_pStart;
	m_uiPosition = m_uiBytesRead = 0;
}

unsigned int FMemoryStream::GetEOF() const
{
	return static_cast<unsigned int>(m_pStop - m_pStart);
}

void FMemoryStream::CopyToMem(void* mem)
{
	if(mem != NULL && m_pData < m_pStop)
		memcpy(mem, m_pData, static_cast<size_t>(m_pStop - m_pData));
}
