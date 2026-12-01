// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The helper types of the .Civ5Map format (SPEC.md 12.2 and 12.7): the type lists of CvWorldBuilderMapTypeDesc and
// their process-wide string palette, CvWorldBuilderMapTypeGroup, and the mod data (ModDataStringBuffer, ModEnum,
// ModType, ModDataEntry, CvWorldBuilderMapModData).
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <bitset>
#include <FireWorks/FFastVector.h>
#include <FireWorks/FString.h>
#ifndef MAX
#define MAX(a, b) std::max(a, b)
#endif
#define CV_WORLD_BUILDER_MAP_IN_GAME
#include "CvWorldBuilderMap.h"
#include "CvWorldBuilderMapTypeDesc.h"

#include <stdlib.h>
#include <string.h>
#include <string>
#include <unordered_map>

namespace
{
//---------------------------------------------------------------------------------------------------------------------
// The string palette: one stored copy per name, names equal without regard to (ASCII) case sharing it. Entries live
// until the process ends.

SRWLOCK s_kPaletteLock = SRWLOCK_INIT;

std::string FoldCase(const char* sz)
{
	std::string kKey(sz);
	for(size_t i = 0; i < kKey.size(); ++i)
	{
		if(kKey[i] >= 'A' && kKey[i] <= 'Z')
			kKey[i] = static_cast<char>(kKey[i] - 'A' + 'a');
	}
	return kKey;
}

const char* PaletteString(const char* sz)
{
	if(sz == NULL)
		return NULL;
	// Never destroyed: the DLL's statics may use the palette until the process ends.
	static std::unordered_map<std::string, const char*>* s_pPalette = new std::unordered_map<std::string, const char*>();
	const std::string kKey = FoldCase(sz);
	AcquireSRWLockExclusive(&s_kPaletteLock);
	const char* szStored = NULL;
	std::unordered_map<std::string, const char*>::const_iterator it = s_pPalette->find(kKey);
	if(it != s_pPalette->end())
	{
		szStored = it->second;
	}
	else
	{
		const size_t uiLength = strlen(sz);
		char* szCopy = static_cast<char*>(malloc(uiLength + 1));
		if(szCopy != NULL)
		{
			memcpy(szCopy, sz, uiLength + 1);
			(*s_pPalette)[kKey] = szCopy;
		}
		szStored = szCopy;
	}
	ReleaseSRWLockExclusive(&s_kPaletteLock);
	return szStored;
}

bool EqualNoCase(const char* a, const char* b)
{
	for(;; ++a, ++b)
	{
		char ca = *a, cb = *b;
		if(ca >= 'A' && ca <= 'Z')
			ca = static_cast<char>(ca - 'A' + 'a');
		if(cb >= 'A' && cb <= 'Z')
			cb = static_cast<char>(cb - 'A' + 'a');
		if(ca != cb)
			return false;
		if(ca == 0)
			return true;
	}
}

dword ReadDword(const byte* p)
{
	return static_cast<dword>(p[0]) | (static_cast<dword>(p[1]) << 8) | (static_cast<dword>(p[2]) << 16) |
		   (static_cast<dword>(p[3]) << 24);
}

void WriteDword(byte* p, dword v)
{
	p[0] = static_cast<byte>(v & 0xFF);
	p[1] = static_cast<byte>((v >> 8) & 0xFF);
	p[2] = static_cast<byte>((v >> 16) & 0xFF);
	p[3] = static_cast<byte>((v >> 24) & 0xFF);
}

float DwordAsFloat(dword v)
{
	float f;
	memcpy(&f, &v, sizeof(f));
	return f;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
// CvWorldBuilderMapTypeDesc

CvWorldBuilderMapTypeDesc::CvWorldBuilderMapTypeDesc()
{
}

CvWorldBuilderMapTypeDesc::String::String(const char* sz)
	: m_sz(PaletteString(sz))
{
}

const char* CvWorldBuilderMapTypeDesc::String::operator=(const char* sz)
{
	m_sz = PaletteString(sz);
	return m_sz;
}

bool CvWorldBuilderMapTypeDesc::TypeMap::FindType(const char* szType, uint& uiTypeOut) const
{
	if(szType == NULL)
		return false;
	for(size_t i = 0; i < asTypes.size(); ++i)
	{
		const char* szEntry = asTypes[i];
		if(szEntry != NULL && EqualNoCase(szEntry, szType))
		{
			uiTypeOut = static_cast<uint>(i);
			return true;
		}
	}
	return false;
}

const size_t CvWorldBuilderMapTypeDesc::TypeMap::GetSerializedSize() const
{
	size_t uiSize = 0;
	for(size_t i = 0; i < asTypes.size(); ++i)
	{
		const char* szEntry = asTypes[i];
		uiSize += (szEntry != NULL ? strlen(szEntry) : 0) + 1;
	}
	return uiSize;
}

const CvWorldBuilderMapTypeDesc::String& CvWorldBuilderMapTypeDesc::TypeMap::Get(uint uiIndex) const
{
	static const String s_kNone;
	if(uiIndex < asTypes.size())
		return asTypes[uiIndex];
	return s_kNone;
}

uint CvWorldBuilderMapTypeDesc::TypeMap::Add(const char* szType)
{
	asTypes.push_back(String(szType));
	return static_cast<uint>(asTypes.size() - 1);
}

uint CvWorldBuilderMapTypeDesc::TypeMap::Add(const String& szType)
{
	asTypes.push_back(szType);
	return static_cast<uint>(asTypes.size() - 1);
}

void CvWorldBuilderMapTypeDesc::TypeMap::Serialize(void* pvBuffer) const
{
	char* p = static_cast<char*>(pvBuffer);
	for(size_t i = 0; i < asTypes.size(); ++i)
	{
		const char* szEntry = asTypes[i];
		const size_t uiLength = szEntry != NULL ? strlen(szEntry) : 0;
		if(uiLength > 0)
			memcpy(p, szEntry, uiLength);
		p[uiLength] = 0;
		p += uiLength + 1;
	}
}

void CvWorldBuilderMapTypeDesc::TypeMap::Deserialize(void* pvBuffer, size_t stSize)
{
	asTypes.clear();
	if(stSize == 0 || pvBuffer == NULL)
		return;
	char* p = static_cast<char*>(pvBuffer);
	char* pEnd = p + stSize;
	pEnd[-1] = 0;	// the list always ends with a terminated name
	while(p < pEnd)
	{
		Add(p);
		p += strlen(p) + 1;
	}
}

//---------------------------------------------------------------------------------------------------------------------
// CvWorldBuilderMapTypeGroup: entries of [length byte][name][NUL]

CvWorldBuilderMapTypeGroup::CvWorldBuilderMapTypeGroup()
	: m_szBuffer(NULL)
	, m_uiBufferSize(0)
{
}

CvWorldBuilderMapTypeGroup::~CvWorldBuilderMapTypeGroup()
{
	Clear();
}

bool CvWorldBuilderMapTypeGroup::Contains(const char* szType) const
{
	if(szType == NULL || szType[0] == 0 || m_szBuffer == NULL || m_uiBufferSize == 0)
		return false;
	const size_t uiLength = strlen(szType);
	uint uiPos = 0;
	while(uiPos < m_uiBufferSize)
	{
		const uint uiEntryLength = static_cast<byte>(m_szBuffer[uiPos]);
		const uint uiName = uiPos + 1;
		if(uiName + uiEntryLength > m_uiBufferSize)
			break;
		if(uiEntryLength == uiLength && memcmp(m_szBuffer + uiName, szType, uiLength) == 0)
			return true;
		uiPos = uiName + uiEntryLength + 1;
	}
	return false;
}

void CvWorldBuilderMapTypeGroup::Clear()
{
	if(m_szBuffer != NULL)
		free(m_szBuffer);
	m_szBuffer = NULL;
	m_uiBufferSize = 0;
}

void CvWorldBuilderMapTypeGroup::Serialize(void* p) const
{
	if(m_szBuffer != NULL && m_uiBufferSize > 0)
		memcpy(p, m_szBuffer, m_uiBufferSize);
}

void CvWorldBuilderMapTypeGroup::Deserialize(const void* p, uint uiSize)
{
	Clear();
	if(p == NULL || uiSize == 0)
		return;
	m_szBuffer = static_cast<char*>(malloc(uiSize));
	if(m_szBuffer == NULL)
		return;
	memcpy(m_szBuffer, p, uiSize);
	m_uiBufferSize = uiSize;
}

//---------------------------------------------------------------------------------------------------------------------
// ModDataStringBuffer: [u32 size][bytes]

ModDataStringBuffer::ModDataStringBuffer()
	: m_uiSize(0)
	, m_uiReservedSize(0)
	, m_szBuffer(NULL)
{
}

ModDataStringBuffer::~ModDataStringBuffer()
{
	Clear();
}

void ModDataStringBuffer::Clear()
{
	if(m_szBuffer != NULL)
		free(m_szBuffer);
	m_szBuffer = NULL;
	m_uiSize = 0;
	m_uiReservedSize = 0;
}

const char* ModDataStringBuffer::GetString(uint uiStringID) const
{
	if(m_szBuffer == NULL || uiStringID >= m_uiSize)
		return "";
	return m_szBuffer + uiStringID;
}

size_t ModDataStringBuffer::GetSerializedSize() const
{
	return sizeof(dword) + m_uiSize;
}

void ModDataStringBuffer::Serialize(void* pv) const
{
	byte* p = static_cast<byte*>(pv);
	WriteDword(p, m_uiSize);
	if(m_szBuffer != NULL && m_uiSize > 0)
		memcpy(p + sizeof(dword), m_szBuffer, m_uiSize);
}

void ModDataStringBuffer::Deserialize(const void* pv)
{
	Clear();
	const byte* p = static_cast<const byte*>(pv);
	const uint uiSize = ReadDword(p);
	if(uiSize == 0)
		return;
	// One extra NUL past the stored bytes, so that every string read from the buffer ends inside it.
	m_szBuffer = static_cast<char*>(malloc(static_cast<size_t>(uiSize) + 1));
	if(m_szBuffer == NULL)
		return;
	memcpy(m_szBuffer, p + sizeof(dword), uiSize);
	m_szBuffer[uiSize] = 0;
	m_uiSize = uiSize;
	m_uiReservedSize = uiSize + 1;
}

//---------------------------------------------------------------------------------------------------------------------
// ModEnum: [u32 members][members x u32 string id]

ModEnum::ModEnum()
	: m_pkStringBuffer(NULL)
{
}

ModEnum::ModEnum(const ModEnum& kRhs)
	: m_pkStringBuffer(kRhs.m_pkStringBuffer)
	, m_kMembers(kRhs.m_kMembers)
{
}

ModEnum::ModEnum(ModDataStringBuffer& kStringBuffer)
	: m_pkStringBuffer(&kStringBuffer)
{
}

uint ModEnum::GetMemberCount() const
{
	return m_kMembers.size();
}

const char* ModEnum::GetMember(uint uiMember) const
{
	if(uiMember >= m_kMembers.size() || m_pkStringBuffer == NULL)
		return NULL;
	return m_pkStringBuffer->GetString(m_kMembers[uiMember]);
}

size_t ModEnum::GetSerializedSize() const
{
	return sizeof(dword) + m_kMembers.size() * sizeof(dword);
}

void ModEnum::Serialize(void* pv) const
{
	byte* p = static_cast<byte*>(pv);
	WriteDword(p, m_kMembers.size());
	for(uint i = 0; i < m_kMembers.size(); ++i)
		WriteDword(p + sizeof(dword) * (i + 1), m_kMembers[i]);
}

void ModEnum::Deserialize(const void* pv)
{
	const byte* p = static_cast<const byte*>(pv);
	const uint uiCount = ReadDword(p);
	m_kMembers.clear();
	for(uint i = 0; i < uiCount; ++i)
		m_kMembers.push_back(static_cast<uint>(ReadDword(p + sizeof(dword) * (i + 1))));
}

//---------------------------------------------------------------------------------------------------------------------
// ModType: [u32 fields][u32 enums][fields x {type, name id, default}][enums]

ModType::ModType(ModDataStringBuffer& kStringBuffer)
	: m_kStringBuffer(kStringBuffer)
{
}

void ModType::Clear()
{
	m_kFields.clear();
	m_kEnums.clear();
}

uint ModType::GetFieldCount() const
{
	return m_kFields.size();
}

const char* ModType::GetFieldName(uint uiField) const
{
	if(uiField >= m_kFields.size())
		return NULL;
	return m_kStringBuffer.GetString(m_kFields[uiField].dwFieldName);
}

ModType::FieldType ModType::GetFieldType(uint uiField) const
{
	if(uiField >= m_kFields.size())
		return TYPE_INVALID;
	const dword dwType = m_kFields[uiField].dwFieldType;
	return dwType >= static_cast<dword>(TYPE_ENUM) ? TYPE_ENUM : static_cast<FieldType>(dwType);
}

bool ModType::GetFieldDefaultAsBool(uint uiField) const
{
	return uiField < m_kFields.size() ? m_kFields[uiField].dwDefault != 0 : false;
}

int ModType::GetFieldDefaultAsInt(uint uiField) const
{
	return uiField < m_kFields.size() ? static_cast<int>(m_kFields[uiField].dwDefault) : 0;
}

float ModType::GetFieldDefaultAsFloat(uint uiField) const
{
	return uiField < m_kFields.size() ? DwordAsFloat(m_kFields[uiField].dwDefault) : 0.0f;
}

const char* ModType::GetFieldDefaultAsString(uint uiField) const
{
	return uiField < m_kFields.size() ? m_kStringBuffer.GetString(m_kFields[uiField].dwDefault) : "";
}

const ModEnum* ModType::GetFieldEnumType(uint uiField) const
{
	if(uiField >= m_kFields.size())
		return NULL;
	const dword dwType = m_kFields[uiField].dwFieldType;
	if(dwType < static_cast<dword>(TYPE_ENUM))
		return NULL;
	const dword dwEnum = dwType - static_cast<dword>(TYPE_ENUM);
	return dwEnum < m_kEnums.size() ? &m_kEnums[dwEnum] : NULL;
}

size_t ModType::GetSerializedSize() const
{
	size_t uiSize = 2 * sizeof(dword) + m_kFields.size() * 3 * sizeof(dword);
	for(uint i = 0; i < m_kEnums.size(); ++i)
		uiSize += m_kEnums[i].GetSerializedSize();
	return uiSize;
}

void ModType::Serialize(void* pv) const
{
	byte* p = static_cast<byte*>(pv);
	WriteDword(p, m_kFields.size());
	WriteDword(p + 4, m_kEnums.size());
	p += 8;
	for(uint i = 0; i < m_kFields.size(); ++i)
	{
		WriteDword(p, m_kFields[i].dwFieldType);
		WriteDword(p + 4, m_kFields[i].dwFieldName);
		WriteDword(p + 8, m_kFields[i].dwDefault);
		p += 12;
	}
	for(uint i = 0; i < m_kEnums.size(); ++i)
	{
		m_kEnums[i].Serialize(p);
		p += m_kEnums[i].GetSerializedSize();
	}
}

void ModType::Deserialize(const void* pv)
{
	Clear();
	const byte* p = static_cast<const byte*>(pv);
	const uint uiFields = ReadDword(p);
	const uint uiEnums = ReadDword(p + 4);
	p += 8;
	for(uint i = 0; i < uiFields; ++i)
	{
		Field kField;
		kField.dwFieldType = ReadDword(p);
		kField.dwFieldName = ReadDword(p + 4);
		kField.dwDefault = ReadDword(p + 8);
		m_kFields.push_back(kField);
		p += 12;
	}
	for(uint i = 0; i < uiEnums; ++i)
	{
		ModEnum kEnum(m_kStringBuffer);
		kEnum.Deserialize(p);
		p += kEnum.GetSerializedSize();
		m_kEnums.push_back(kEnum);
	}
}

//---------------------------------------------------------------------------------------------------------------------
// ModDataEntry: a view of one entry's stored dwords

ModDataEntry::ModDataEntry(ModType& kModType, dword* aFields)
	: m_kModType(kModType)
	, m_aFields(aFields)
{
}

bool ModDataEntry::GetFieldAsBool(uint uiField) const
{
	return (m_aFields != NULL && uiField < m_kModType.GetFieldCount()) ? m_aFields[uiField] != 0 : false;
}

int ModDataEntry::GetFieldAsInt(uint uiField) const
{
	return (m_aFields != NULL && uiField < m_kModType.GetFieldCount()) ? static_cast<int>(m_aFields[uiField]) : 0;
}

float ModDataEntry::GetFieldAsFloat(uint uiField) const
{
	return (m_aFields != NULL && uiField < m_kModType.GetFieldCount()) ? DwordAsFloat(m_aFields[uiField]) : 0.0f;
}

const char* ModDataEntry::GetFieldAsString(uint uiField) const
{
	if(m_aFields == NULL || uiField >= m_kModType.GetFieldCount())
		return "";
	return m_kModType.m_kStringBuffer.GetString(m_aFields[uiField]);
}

bool ModDataEntry::IsFieldDefaultValue(uint uiField) const
{
	if(m_aFields == NULL || uiField >= m_kModType.GetFieldCount())
		return false;
	return m_aFields[uiField] == m_kModType.m_kFields[uiField].dwDefault;
}

//---------------------------------------------------------------------------------------------------------------------
// CvWorldBuilderMapModData: [map ModType][plot ModType][u32 n][n x u32][string buffer]

CvWorldBuilderMapModData::CvWorldBuilderMapModData()
	: m_kMapModData(m_kStringBuffer)
	, m_kPlotModData(m_kStringBuffer)
{
}

void CvWorldBuilderMapModData::InitDataEntries(uint uiPlotCount)
{
	const uint uiMapFields = m_kMapModData.GetFieldCount();
	const uint uiPlotFields = m_kPlotModData.GetFieldCount();
	const uint uiTotal = uiMapFields + uiPlotFields * uiPlotCount;
	m_kData.clear();
	m_kData.resize(uiTotal);
	for(uint i = 0; i < uiMapFields; ++i)
		m_kData[i] = m_kMapModData.m_kFields[i].dwDefault;
	for(uint uiPlot = 0; uiPlot < uiPlotCount; ++uiPlot)
	{
		for(uint i = 0; i < uiPlotFields; ++i)
			m_kData[uiMapFields + uiPlot * uiPlotFields + i] = m_kPlotModData.m_kFields[i].dwDefault;
	}
}

void CvWorldBuilderMapModData::ResetTypes()
{
	m_kMapModData.Clear();
	m_kPlotModData.Clear();
	m_kData.clear();
	m_kStringBuffer.Clear();
}

ModDataEntry CvWorldBuilderMapModData::GetMapDataEntry()
{
	const uint uiFields = m_kMapModData.GetFieldCount();
	dword* aFields = (uiFields > 0 && m_kData.size() >= uiFields) ? &m_kData[0] : NULL;
	return ModDataEntry(m_kMapModData, aFields);
}

ModDataEntry CvWorldBuilderMapModData::GetPlotDataEntry(uint uiPlot)
{
	const uint uiPlotFields = m_kPlotModData.GetFieldCount();
	const unsigned __int64 uiFirst =
		m_kMapModData.GetFieldCount() + static_cast<unsigned __int64>(uiPlotFields) * uiPlot;
	dword* aFields = NULL;
	if(uiPlotFields > 0 && uiFirst + uiPlotFields <= m_kData.size())
		aFields = &m_kData[static_cast<uint>(uiFirst)];
	return ModDataEntry(m_kPlotModData, aFields);
}

size_t CvWorldBuilderMapModData::GetSerializedSize() const
{
	return m_kMapModData.GetSerializedSize() + m_kPlotModData.GetSerializedSize() + sizeof(dword) +
		   m_kData.size() * sizeof(dword) + m_kStringBuffer.GetSerializedSize();
}

void CvWorldBuilderMapModData::Serialize(void* pv) const
{
	byte* p = static_cast<byte*>(pv);
	m_kMapModData.Serialize(p);
	p += m_kMapModData.GetSerializedSize();
	m_kPlotModData.Serialize(p);
	p += m_kPlotModData.GetSerializedSize();
	WriteDword(p, m_kData.size());
	p += sizeof(dword);
	for(uint i = 0; i < m_kData.size(); ++i)
	{
		WriteDword(p, m_kData[i]);
		p += sizeof(dword);
	}
	m_kStringBuffer.Serialize(p);
}

void CvWorldBuilderMapModData::Deserialize(const void* pv)
{
	const byte* p = static_cast<const byte*>(pv);
	m_kMapModData.Deserialize(p);
	p += m_kMapModData.GetSerializedSize();
	m_kPlotModData.Deserialize(p);
	p += m_kPlotModData.GetSerializedSize();
	const uint uiCount = ReadDword(p);
	p += sizeof(dword);
	m_kData.clear();
	m_kData.resize(uiCount);
	for(uint i = 0; i < uiCount; ++i)
	{
		m_kData[i] = ReadDword(p);
		p += sizeof(dword);
	}
	m_kStringBuffer.Deserialize(p);
}
