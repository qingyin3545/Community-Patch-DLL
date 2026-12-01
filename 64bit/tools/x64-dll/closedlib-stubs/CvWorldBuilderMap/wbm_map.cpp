// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// CvWorldBuilderMap: the .Civ5Map map and scenario files (SPEC.md section 12). Load reads versions 6, 7 and 9 to 12,
// Save writes version 12. The file records are the 32-bit in-memory layouts of the header's structures; the three
// whose 64-bit layout differs (Player, Unit, OldCity) are converted field by field. Files are opened with Win32
// directly (product rule 12.11).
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

#include <stddef.h>
#include <string.h>
#include <new>
#include <string>
#include <vector>

typedef CvWorldBuilderMap WBM;
typedef CvWorldBuilderMapTypeDesc::TypeMap TypeMap;
typedef CvWorldBuilderMapTypeDesc::LookupTable LookupTable;

namespace
{
//---------------------------------------------------------------------------------------------------------------------
// Sizes of the records in the file (the 32-bit layouts)

const uint kFileUnit = 84;		// version 12
const uint kFileUnitV2 = 48;	// versions 9 to 11
const uint kFileOldUnit = 12;	// versions 6 and 7
const uint kFileUnitName = 64;
const uint kFileCity = 136;		// version 12
const uint kFileCityV2 = 104;	// versions 9 to 11
const uint kFileOldCity = 100;	// versions 6 and 7
const uint kFilePlayer = 436;
const uint kFileOldPlayer = 304;
const uint kFileTeam = 64;
const uint kFileGameDescription = 84;
const uint kFilePlot = 8;
const uint kWorldTypeSize = 64;
const uint kUnitPromotionsInFile = 20;	// offset of the promotion set in a version 12 unit record
const size_t kMaxFileSize = 256u * 1024u * 1024u;	// larger files are refused

static_assert(sizeof(WBM::PlotMapData) == kFilePlot, "plot map record layout");
static_assert(sizeof(WBM::PlotScenarioData) == kFilePlot, "plot scenario record layout");
static_assert(sizeof(WBM::Team) == kFileTeam, "team record layout");
static_assert(sizeof(WBM::Player) >= kFilePlayer, "player record layout");
static_assert(sizeof(WBM::OldPlayer) == kFileOldPlayer, "old player record layout");
static_assert(sizeof(WBM::UnitV2) == kFileUnitV2, "unit v2 record layout");
static_assert(sizeof(WBM::OldUnit) == kFileOldUnit, "old unit record layout");
static_assert(sizeof(WBM::CityV2) == kFileCityV2, "city v2 record layout");
static_assert(sizeof(WBM::City) == kFileCity, "city record layout");
static_assert(sizeof(WBM::UnitName) == kFileUnitName, "unit name record layout");
static_assert(sizeof(WBM::Unit) % 4 == 0, "unit entries are whole dwords");

uint ReadU32(const byte* p)
{
	return static_cast<uint>(p[0]) | (static_cast<uint>(p[1]) << 8) | (static_cast<uint>(p[2]) << 16) |
		   (static_cast<uint>(p[3]) << 24);
}

int ReadI32(const byte* p)
{
	return static_cast<int>(ReadU32(p));
}

void WriteU32(byte* p, uint v)
{
	p[0] = static_cast<byte>(v & 0xFF);
	p[1] = static_cast<byte>((v >> 8) & 0xFF);
	p[2] = static_cast<byte>((v >> 16) & 0xFF);
	p[3] = static_cast<byte>((v >> 24) & 0xFF);
}

//---------------------------------------------------------------------------------------------------------------------
// Reading

bool ReadWholeFile(const wchar_t* wszFilename, std::vector<byte>& kOut)
{
	kOut.clear();
	if(wszFilename == NULL || wszFilename[0] == 0)
		return false;
	HANDLE hFile = CreateFileW(wszFilename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
							   FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER kSize;
	bool bOk = GetFileSizeEx(hFile, &kSize) != FALSE && kSize.QuadPart >= 0 &&
			   static_cast<unsigned __int64>(kSize.QuadPart) <= kMaxFileSize;
	if(bOk)
	{
		kOut.resize(static_cast<size_t>(kSize.QuadPart));
		size_t uiDone = 0;
		while(bOk && uiDone < kOut.size())
		{
			DWORD dwRead = 0;
			const DWORD dwWant = static_cast<DWORD>(MIN(kOut.size() - uiDone, static_cast<size_t>(1u << 30)));
			bOk = ReadFile(hFile, &kOut[uiDone], dwWant, &dwRead, NULL) != FALSE && dwRead > 0;
			uiDone += dwRead;
		}
	}
	CloseHandle(hFile);
	return bOk;
}

// Sequential reads over a byte buffer; every read is checked against the end.
class Cursor
{
public:
	Cursor(byte* pData, size_t uiSize) : m_pData(pData), m_uiSize(uiSize), m_uiPos(0) {}

	bool Take(unsigned __int64 uiCount, byte*& pOut)
	{
		if(uiCount > m_uiSize - m_uiPos)
			return false;
		pOut = m_pData + m_uiPos;
		m_uiPos += static_cast<size_t>(uiCount);
		return true;
	}
	bool U8(byte& v)
	{
		byte* p = NULL;
		if(!Take(1, p))
			return false;
		v = p[0];
		return true;
	}
	bool U32(uint& v)
	{
		byte* p = NULL;
		if(!Take(4, p))
			return false;
		v = ReadU32(p);
		return true;
	}
	size_t Left() const { return m_uiSize - m_uiPos; }

private:
	byte* m_pData;
	size_t m_uiSize;
	size_t m_uiPos;
};

// The NUL-terminated string at the start of a section.
std::string SectionString(const byte* p, uint uiLength)
{
	if(p == NULL)
		return std::string();
	uint n = 0;
	while(n < uiLength && p[n] != 0)
		++n;
	return std::string(reinterpret_cast<const char*>(p), n);
}

// Checks that mod data of the given length holds the whole layout of SPEC.md 12.7.
bool ModDataFits(const byte* p, uint uiLength)
{
	unsigned __int64 uiPos = 0;
	for(int iType = 0; iType < 2; ++iType)
	{
		if(uiPos + 8 > uiLength)
			return false;
		const unsigned __int64 uiFields = ReadU32(p + uiPos);
		const uint uiEnums = ReadU32(p + uiPos + 4);
		uiPos += 8 + uiFields * 12;
		for(uint i = 0; i < uiEnums; ++i)
		{
			if(uiPos + 4 > uiLength)
				return false;
			uiPos += 4 + static_cast<unsigned __int64>(ReadU32(p + uiPos)) * 4;
		}
	}
	if(uiPos + 4 > uiLength)
		return false;
	uiPos += 4 + static_cast<unsigned __int64>(ReadU32(p + uiPos)) * 4;
	if(uiPos + 4 > uiLength)
		return false;
	uiPos += 4 + ReadU32(p + uiPos);
	return uiPos <= uiLength;
}

//---------------------------------------------------------------------------------------------------------------------
// The element allocators (units, unit names, cities)

template<class T, uint N>
uint EntryCount(const CvWorldBuilderMapElementAllocator<T, N>& kAllocator)
{
	const uint uiSize = kAllocator.GetSerializedSize();
	return uiSize >= sizeof(int) ? static_cast<uint>((uiSize - sizeof(int)) / sizeof(T)) : 0;
}

// The entries on the free list of a stored allocator: walked from the head while the index is above 0 (an entry 0
// is never free).
std::vector<bool> FreeEntries(int iHead, const byte* pEntries, uint uiCount, uint uiRecordSize)
{
	std::vector<bool> abFree(uiCount, false);
	int i = iHead;
	while(i > 0 && static_cast<uint>(i) < uiCount && !abFree[i])
	{
		abFree[i] = true;
		i = ReadI32(pEntries + static_cast<size_t>(i) * uiRecordSize);
	}
	return abFree;
}

// An allocator section whose records have the same layout in the file and in memory.
template<class T, uint N>
void LoadAllocatorAsStored(CvWorldBuilderMapElementAllocator<T, N>& kTarget, const byte* p, uint uiLength)
{
	if(uiLength < sizeof(int))
		kTarget.Release();
	else
		kTarget.Deserialize(p, uiLength);
}

// A version 12 unit section: each 84-byte record becomes an in-memory Unit, every byte kept.
void LoadUnitsV12(WBM::Unit::Map& kUnits, const byte* p, uint uiLength)
{
	if(uiLength < sizeof(int))
	{
		kUnits.Release();
		return;
	}
	const uint uiCount = (uiLength - sizeof(int)) / kFileUnit;
	const size_t uiPromotions = offsetof(WBM::Unit, m_kPromotions);
	std::vector<byte> kMemory(sizeof(int) + static_cast<size_t>(uiCount) * sizeof(WBM::Unit), 0);
	memcpy(&kMemory[0], p, sizeof(int));
	for(uint i = 0; i < uiCount; ++i)
	{
		const byte* pFile = p + sizeof(int) + static_cast<size_t>(i) * kFileUnit;
		byte* pEntry = &kMemory[sizeof(int) + static_cast<size_t>(i) * sizeof(WBM::Unit)];
		memcpy(pEntry, pFile, kUnitPromotionsInFile);
		memcpy(pEntry + uiPromotions, pFile + kUnitPromotionsInFile, kFileUnit - kUnitPromotionsInFile);
	}
	kUnits.Deserialize(&kMemory[0], static_cast<uint>(kMemory.size()));
}

// An allocator section of an older record type, converted entry by entry: a free entry keeps only its next index,
// every other entry is converted by the target type's conversion constructor. Bytes no field fills stay zero.
template<class Target, uint N, class Source, class ParseFn>
void LoadAllocatorConverted(CvWorldBuilderMapElementAllocator<Target, N>& kTarget, const byte* p, uint uiLength,
							uint uiRecordSize, ParseFn fnParse)
{
	const uint uiCount = uiLength >= sizeof(int) ? (uiLength - sizeof(int)) / uiRecordSize : 0;
	if(uiCount == 0)
	{
		kTarget.Release();
		return;
	}
	const int iHead = ReadI32(p);
	const byte* pEntries = p + sizeof(int);
	const std::vector<bool> abFree = FreeEntries(iHead, pEntries, uiCount, uiRecordSize);
	std::vector<byte> kMemory(sizeof(int) + static_cast<size_t>(uiCount) * sizeof(Target), 0);
	memcpy(&kMemory[0], p, sizeof(int));
	for(uint i = 0; i < uiCount; ++i)
	{
		const byte* pFile = pEntries + static_cast<size_t>(i) * uiRecordSize;
		byte* pEntry = &kMemory[sizeof(int) + static_cast<size_t>(i) * sizeof(Target)];
		if(abFree[i])
		{
			memcpy(pEntry, pFile, sizeof(int));
		}
		else
		{
			const Source kSource = fnParse(pFile);
			new(pEntry) Target(kSource);
		}
	}
	kTarget.Deserialize(&kMemory[0], static_cast<uint>(kMemory.size()));
}

WBM::UnitV2 ParseUnitV2(const byte* p)
{
	WBM::UnitV2 kUnit;
	memcpy(static_cast<void*>(&kUnit), p, kFileUnitV2);
	return kUnit;
}

WBM::OldUnit ParseOldUnit(const byte* p)
{
	WBM::OldUnit kUnit;
	memcpy(static_cast<void*>(&kUnit), p, kFileOldUnit);
	return kUnit;
}

WBM::CityV2 ParseCityV2(const byte* p)
{
	WBM::CityV2 kCity;
	memcpy(static_cast<void*>(&kCity), p, kFileCityV2);
	return kCity;
}

template<size_t N>
void BitsFromBytes(std::bitset<N>& kBits, const byte* p)
{
	kBits.reset();
	for(size_t i = 0; i < N; ++i)
	{
		if((p[i / 8] >> (i % 8)) & 1)
			kBits.set(i);
	}
}

WBM::OldCity ParseOldCity(const byte* p)
{
	// 56-byte name, u32 population, u32 culture, u8 owner, bool localized name, 2 bytes padding, 256-bit buildings.
	WBM::OldCity kCity;
	memcpy(kCity.m_szName, p, sizeof(kCity.m_szName));
	kCity.m_uiPopulation = ReadU32(p + 56);
	kCity.m_uiCulture = ReadU32(p + 60);
	kCity.m_byOwner = p[64];
	kCity.m_bLocalizedName = p[65] != 0;
	BitsFromBytes(kCity.m_kBuildings, p + 68);
	return kCity;
}

// A version 12 unit allocator in the file layout ([i32 head][entries of 84 bytes]).
void SaveUnits(const WBM::Unit::Map& kUnits, std::vector<byte>& kOut)
{
	const uint uiCount = EntryCount(kUnits);
	if(uiCount == 0)
		return;
	std::vector<byte> kMemory(kUnits.GetSerializedSize());
	kUnits.Serialize(&kMemory[0]);
	const size_t uiPromotions = offsetof(WBM::Unit, m_kPromotions);
	const size_t uiStart = kOut.size();
	kOut.resize(uiStart + sizeof(int) + static_cast<size_t>(uiCount) * kFileUnit);
	memcpy(&kOut[uiStart], &kMemory[0], sizeof(int));
	for(uint i = 0; i < uiCount; ++i)
	{
		const byte* pEntry = &kMemory[sizeof(int) + static_cast<size_t>(i) * sizeof(WBM::Unit)];
		byte* pFile = &kOut[uiStart + sizeof(int) + static_cast<size_t>(i) * kFileUnit];
		memcpy(pFile, pEntry, kUnitPromotionsInFile);
		memcpy(pFile + kUnitPromotionsInFile, pEntry + uiPromotions, kFileUnit - kUnitPromotionsInFile);
	}
}

//---------------------------------------------------------------------------------------------------------------------
// Type translation (SPEC.md 12.5)

uint Lookup(const LookupTable& kTable, uint uiId)
{
	return uiId < kTable.size() ? kTable[uiId] : uint(-1);
}

// Moves each set bit to the game's ID of the same type; bits without a game ID below N are dropped.
template<size_t N>
void TranslateBits(std::bitset<N>& kBits, const LookupTable& kTable)
{
	std::bitset<N> kOut;
	for(size_t i = 0; i < N; ++i)
	{
		if(!kBits.test(i))
			continue;
		const uint uiTo = Lookup(kTable, static_cast<uint>(i));
		if(uiTo != uint(-1) && uiTo < N)
			kOut.set(uiTo);
	}
	kBits = kOut;
}

// Calls fn on every unit of a plot's stack, following the stacked-unit handles (with a guard against loops).
template<class Fn>
void ForEachStackedUnit(WBM::Unit::Map& kUnits, WBM::Unit::Handle hFirst, Fn fn)
{
	const uint uiLimit = EntryCount(kUnits);
	WBM::Unit::Handle h = hFirst;
	for(uint uiSteps = 0; uiSteps < uiLimit; ++uiSteps)
	{
		WBM::Unit* pUnit = kUnits[h];
		if(pUnit == NULL)
			break;
		fn(*pUnit);
		h = pUnit->m_hStackedUnit;
	}
}

// The file's own type lists, read from its sections.
struct FileTypes
{
	TypeMap kTerrain, kFeatures, kWonders, kResources;
	TypeMap kImprovements, kUnits, kTechs, kPolicies, kBuildings, kPromotions;
};

void TranslateMapPlots(WBM::PlotMapData* akPlots, uint uiPlots, const FileTypes& kFile,
					   const CvWorldBuilderMapTypeDesc& kGame)
{
	LookupTable kTerrain, kFeatures, kWonders, kResources;
	bool bDiffer = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kTerrain, kGame.m_kTerrainTypes, kTerrain);
	bDiffer = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kFeatures, kGame.m_kFeatures, kFeatures) || bDiffer;
	// The game's natural-wonder list is its feature list.
	bDiffer = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kWonders, kGame.m_kFeatures, kWonders) || bDiffer;
	bDiffer = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kResources, kGame.m_kResources, kResources) || bDiffer;
	if(!bDiffer)
		return;
	for(uint i = 0; i < uiPlots; ++i)
	{
		WBM::PlotMapData& kPlot = akPlots[i];
		const uint uiTerrain = kPlot.GetTerrainType();
		kPlot.SetTerrainType(uiTerrain >= kFile.kTerrain.Size() ? 0 : static_cast<byte>(Lookup(kTerrain, uiTerrain)));
		kPlot.SetFeatureType(static_cast<byte>(Lookup(kFeatures, kPlot.GetFeatureType())));
		kPlot.SetNaturalWonderType(static_cast<byte>(Lookup(kWonders, kPlot.GetNaturalWonderType())));
		kPlot.SetResourceType(static_cast<byte>(Lookup(kResources, kPlot.GetResourceType())));
	}
}

struct ScenarioRefs
{
	WBM::PlotScenarioData* akPlots;
	uint uiPlots;
	WBM::Unit::Map* pUnits;
	WBM::City::Map* pCities;
	WBM::Team* akTeams;
	uint uiTeams;
	WBM::Player* akPlayers;
	uint uiPlayers;
};

void TranslateScenario(const ScenarioRefs& kRefs, const FileTypes& kFile, const CvWorldBuilderMapTypeDesc& kGame,
					   bool bLegacyUnits)
{
	LookupTable kImprovements, kBuildings, kTechs, kPolicies, kUnits, kPromotions;
	const bool bImprovements =
		CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kImprovements, kGame.m_kImprovements, kImprovements);
	const bool bBuildings =
		CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kBuildings, kGame.m_kBuildingTypes, kBuildings);
	const bool bTechs = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kTechs, kGame.m_kTechs, kTechs);
	const bool bPolicies = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kPolicies, kGame.m_kPolicies, kPolicies);
	const bool bUnits = CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kUnits, kGame.m_kUnits, kUnits);
	const bool bPromotions =
		CvWorldBuilderMapTypeDesc::BuildLookupTable(kFile.kPromotions, kGame.m_kUnitPromotions, kPromotions);

	if(bImprovements || bBuildings)
	{
		for(uint i = 0; i < kRefs.uiPlots; ++i)
		{
			WBM::PlotScenarioData& kPlot = kRefs.akPlots[i];
			kPlot.m_byImprovement = static_cast<byte>(Lookup(kImprovements, kPlot.m_byImprovement));
			if(bBuildings)
			{
				WBM::City* pCity = (*kRefs.pCities)[kPlot.m_hCity];
				if(pCity != NULL)
					TranslateBits(pCity->m_kBuildings, kBuildings);
			}
		}
	}
	if(bTechs)
	{
		for(uint i = 0; i < kRefs.uiTeams; ++i)
			TranslateBits(kRefs.akTeams[i].m_kTechs, kTechs);
	}
	if(bPolicies)
	{
		for(uint i = 0; i < kRefs.uiPlayers; ++i)
			TranslateBits(kRefs.akPlayers[i].m_kPolicies, kPolicies);
	}
	// Versions 6 and 7 translate every unit type and have no promotions; later versions only when a list differs.
	const bool bTranslateUnits = bLegacyUnits || ((bUnits || bPromotions) && EntryCount(*kRefs.pUnits) > 0);
	if(bTranslateUnits)
	{
		const bool bTranslatePromotions = !bLegacyUnits && bPromotions;
		for(uint i = 0; i < kRefs.uiPlots; ++i)
		{
			ForEachStackedUnit(*kRefs.pUnits, kRefs.akPlots[i].m_hUnitStack, [&](WBM::Unit& kUnit) {
				kUnit.m_byUnitType = Lookup(kUnits, kUnit.m_byUnitType);
				if(bTranslatePromotions)
					TranslateBits(kUnit.m_kPromotions, kPromotions);
			});
		}
	}
}

//---------------------------------------------------------------------------------------------------------------------
// Writing

void Append(std::vector<byte>& kOut, const void* p, size_t n)
{
	if(n == 0)
		return;
	const size_t uiStart = kOut.size();
	kOut.resize(uiStart + n);
	memcpy(&kOut[uiStart], p, n);
}

void AppendU8(std::vector<byte>& kOut, byte v)
{
	kOut.push_back(v);
}

void AppendU32(std::vector<byte>& kOut, uint v)
{
	byte ab[4];
	WriteU32(ab, v);
	Append(kOut, ab, 4);
}

void AppendTypeList(std::vector<byte>& kOut, const TypeMap& kList)
{
	const size_t n = kList.GetSerializedSize();
	if(n == 0)
		return;
	const size_t uiStart = kOut.size();
	kOut.resize(uiStart + n);
	kList.Serialize(&kOut[uiStart]);
}

void AppendString(std::vector<byte>& kOut, const FString& s)
{
	Append(kOut, s.c_str(), static_cast<size_t>(s.GetLength()));
	AppendU8(kOut, 0);
}

bool WriteWholeFile(const wchar_t* wszFilename, const std::vector<byte>& kData)
{
	if(wszFilename == NULL || wszFilename[0] == 0)
		return false;
	HANDLE hFile = CreateFileW(wszFilename, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile == INVALID_HANDLE_VALUE)
		return false;
	bool bOk = true;
	size_t uiDone = 0;
	while(bOk && uiDone < kData.size())
	{
		DWORD dwWritten = 0;
		const DWORD dwWant = static_cast<DWORD>(MIN(kData.size() - uiDone, static_cast<size_t>(1u << 30)));
		bOk = WriteFile(hFile, &kData[uiDone], dwWant, &dwWritten, NULL) != FALSE && dwWritten == dwWant;
		uiDone += dwWritten;
	}
	CloseHandle(hFile);
	if(!bOk)
		DeleteFileW(wszFilename);	// product rule 12.11: a failed write leaves no file
	return bOk;
}

// Copies a handle of one allocator into a handle of another: both hold only a 16-bit index.
template<class To, class From>
void CopyHandle(To& hTo, const From& hFrom)
{
	static_assert(sizeof(To) == sizeof(word) && sizeof(From) == sizeof(word), "handles are 16-bit indices");
	const word wIndex = hFrom.ToWord();
	memcpy(static_cast<void*>(&hTo), &wIndex, sizeof(word));
}

// Copies a fixed-size source string up to its NUL (at most uiSourceSize characters) into a zeroed destination.
void CopyFixedString(char* szDest, const char* szSource, size_t uiSourceSize)
{
	for(size_t i = 0; i < uiSourceSize && szSource[i] != 0; ++i)
		szDest[i] = szSource[i];
}

// Swaps two player indices in an owner byte.
void SwapOwner(byte& byOwner, byte a, byte b)
{
	if(byOwner == a)
		byOwner = b;
	else if(byOwner == b)
		byOwner = a;
}
} // namespace

//---------------------------------------------------------------------------------------------------------------------
// Constructors

WBM::PlotMapData CvWorldBuilderMap::sm_kErrorPlotMapData;
WBM::PlotScenarioData CvWorldBuilderMap::sm_kErrorPlotScenarioData;
WBM::Player CvWorldBuilderMap::sm_kErrorPlayer;
WBM::Team CvWorldBuilderMap::sm_kErrorTeam;

CvWorldBuilderMap::PlotMapData::PlotMapData()
	: m_byTerrainType(0)
	, m_byResourceType(InvalidResource)
	, m_byFeatureType(InvalidFeature)
	, m_byFlags(0)
	, m_byPlotHeight(FLAT_TERRAIN)
	, m_byContinentType(0)
	, m_byNaturalWonderType(InvalidNaturalWonder)
	, m_byResourceAmount(0)
{
}

CvWorldBuilderMap::PlotScenarioData::PlotScenarioData()
	: m_byCulture(InvalidCulture)
	, m_byImprovement(InvalidImprovement)
	, m_byRoute(InvalidRoute)
	, m_byRouteOwner(InvalidCulture)
{
}

CvWorldBuilderMap::OldUnit::OldUnit()
	: m_wExperience(0)
	, m_fHealth(1.0f)
	, m_byUnitType(InvalidUnitType)
	, m_byOwner(0)
	, m_byDirection(DIRECTION_RANDOM)
	, m_bFortified(false)
	, m_bEmbarked(false)
{
}

CvWorldBuilderMap::UnitV2::UnitV2()
	: m_uiExperience(0)
	, m_uiHealth(MaxHealth)
	, m_byUnitType(InvalidUnitType)
	, m_byOwner(0)
	, m_byDirection(DIRECTION_RANDOM)
	, m_byFlags(0)
{
}

CvWorldBuilderMap::Unit::Unit()
	: m_uiExperience(0)
	, m_uiHealth(MaxHealth)
	, m_byUnitType(InvalidUnitType)
	, m_byOwner(0)
	, m_byDirection(DIRECTION_RANDOM)
	, m_byFlags(0)
{
}

CvWorldBuilderMap::Unit::Unit(const OldUnit& kOldUnit)
	: m_uiExperience(kOldUnit.m_wExperience)
	, m_uiHealth(static_cast<uint>(static_cast<int>(kOldUnit.m_fHealth * static_cast<float>(MaxHealth))))
	, m_byUnitType(kOldUnit.m_byUnitType)
	, m_byOwner(kOldUnit.m_byOwner)
	, m_byDirection(kOldUnit.m_byDirection)
	, m_byFlags(static_cast<byte>((kOldUnit.m_bFortified ? UNIT_FORTIFIED : 0) | (kOldUnit.m_bEmbarked ? UNIT_EMBARKED : 0)))
{
	CopyHandle(m_hStackedUnit, kOldUnit.m_hStackedUnit);
}

CvWorldBuilderMap::Unit::Unit(const UnitV2& kOldUnit)
	: m_uiExperience(kOldUnit.m_uiExperience)
	, m_uiHealth(kOldUnit.m_uiHealth)
	, m_byUnitType(kOldUnit.m_byUnitType)
	, m_byOwner(kOldUnit.m_byOwner)
	, m_byDirection(kOldUnit.m_byDirection)
	, m_byFlags(kOldUnit.m_byFlags)
{
	CopyHandle(m_hStackedUnit, kOldUnit.m_hStackedUnit);
	for(uint i = 0; i < UnitV2::MaxPromotionTypes; ++i)
		m_kPromotions[i] = kOldUnit.m_kPromotions[i];
}

CvWorldBuilderMap::OldCity::OldCity()
	: m_uiPopulation(1)
	, m_uiCulture(0)
	, m_byOwner(0)
	, m_bLocalizedName(false)
{
	memset(m_szName, 0, sizeof(m_szName));
}

CvWorldBuilderMap::CityV2::CityV2()
	: m_byOwner(0)
	, m_byFlags(0)
	, m_wPopulation(1)
	, m_uiHealth(MaxHealth)
{
	memset(m_szName, 0, sizeof(m_szName));
}

CvWorldBuilderMap::City::City()
	: m_byOwner(0)
	, m_byFlags(0)
	, m_wPopulation(1)
	, m_uiHealth(MaxHealth)
{
	memset(m_szName, 0, sizeof(m_szName));
}

CvWorldBuilderMap::City::City(const OldCity& kOldCity)
	: m_byOwner(kOldCity.m_byOwner)
	, m_byFlags(static_cast<byte>(kOldCity.m_bLocalizedName ? CITY_LOCALIZED_NAME : 0))
	, m_wPopulation(static_cast<word>(kOldCity.m_uiPopulation & 0xFFFF))
	, m_uiHealth(MaxHealth)
{
	// The name up to its NUL, the rest zero; the old buildings are not carried over.
	memset(m_szName, 0, sizeof(m_szName));
	for(size_t i = 0; i < sizeof(kOldCity.m_szName) && kOldCity.m_szName[i] != 0; ++i)
		m_szName[i] = kOldCity.m_szName[i];
}

CvWorldBuilderMap::City::City(const CityV2& kOldCity)
	: m_byOwner(kOldCity.m_byOwner)
	, m_byFlags(kOldCity.m_byFlags)
	, m_wPopulation(kOldCity.m_wPopulation)
	, m_uiHealth(kOldCity.m_uiHealth)
{
	memset(m_szName, 0, sizeof(m_szName));
	for(size_t i = 0; i < sizeof(kOldCity.m_szName) && kOldCity.m_szName[i] != 0; ++i)
		m_szName[i] = kOldCity.m_szName[i];
	for(uint i = 0; i < CityV2::MaxBuildingTypes; ++i)
		m_kBuildings[i] = kOldCity.m_kBuildings[i];
}

CvWorldBuilderMap::Team::Team()
{
	memset(m_szName, 0, sizeof(m_szName));
}

CvWorldBuilderMap::OldPlayer::OldPlayer()
	: m_uiCulture(0)
	, m_uiGold(0)
	, m_uiStartX(0)
	, m_uiStartY(0)
	, m_byTeam(InvalidTeam)
	, m_bPlayable(false)
{
	memset(m_szCivType, 0, sizeof(m_szCivType));
	memset(m_szTeamColor, 0, sizeof(m_szTeamColor));
	memset(m_szEra, 0, sizeof(m_szEra));
	memset(m_szHandicap, 0, sizeof(m_szHandicap));
}

CvWorldBuilderMap::Player::Player()
	: m_uiCulture(0)
	, m_uiGold(0)
	, m_uiStartX(0)
	, m_uiStartY(0)
	, m_byTeam(InvalidTeam)
	, m_bPlayable(false)
{
	memset(m_szLeaderName, 0, sizeof(m_szLeaderName));
	memset(m_szCivName, 0, sizeof(m_szCivName));
	memset(m_szCivType, 0, sizeof(m_szCivType));
	memset(m_szTeamColor, 0, sizeof(m_szTeamColor));
	memset(m_szEra, 0, sizeof(m_szEra));
	memset(m_szHandicap, 0, sizeof(m_szHandicap));
}

CvWorldBuilderMap::Player::Player(const OldPlayer& kOldPlayer)
	: m_uiCulture(0)
	, m_uiGold(kOldPlayer.m_uiGold)
	, m_uiStartX(kOldPlayer.m_uiStartX)
	, m_uiStartY(kOldPlayer.m_uiStartY)
	, m_byTeam(kOldPlayer.m_byTeam)
	, m_bPlayable(kOldPlayer.m_bPlayable)
{
	// Policies cleared, leader and civilisation names empty, culture 0 (SPEC.md 12.6).
	memset(m_szLeaderName, 0, sizeof(m_szLeaderName));
	memset(m_szCivName, 0, sizeof(m_szCivName));
	memset(m_szCivType, 0, sizeof(m_szCivType));
	memset(m_szTeamColor, 0, sizeof(m_szTeamColor));
	memset(m_szEra, 0, sizeof(m_szEra));
	memset(m_szHandicap, 0, sizeof(m_szHandicap));
	// The four strings up to their NUL; the bytes after it stay zero (observed in the civ5map A/B, 2026-11-29).
	CopyFixedString(m_szCivType, kOldPlayer.m_szCivType, sizeof(kOldPlayer.m_szCivType));
	CopyFixedString(m_szTeamColor, kOldPlayer.m_szTeamColor, sizeof(kOldPlayer.m_szTeamColor));
	CopyFixedString(m_szEra, kOldPlayer.m_szEra, sizeof(kOldPlayer.m_szEra));
	CopyFixedString(m_szHandicap, kOldPlayer.m_szHandicap, sizeof(kOldPlayer.m_szHandicap));
}

CvWorldBuilderMap::MapDescription::MapDescription()
	: uiWidth(0)
	, uiHeight(0)
{
}

CvWorldBuilderMap::GameDescription::GameDescription()
	: uiStartingTurn(0)
	, uiMaxTurns(0)
	, uiTargetScore(0)
	, iStartYear(-4000)
	, byPlayerCount(0)
	, byCityStateCount(0)
	, byTeamCount(0)
{
	szDefaultSpeed[0] = 0;
}

CvWorldBuilderMap::CvWorldBuilderMap()
{
	m_uiFlags = 0;
	memset(m_szWorldType, 0, sizeof(m_szWorldType));
	memset(m_aiCityStateInfluence, 0, sizeof(m_aiCityStateInfluence));
}

CvWorldBuilderMap::~CvWorldBuilderMap()
{
}

//---------------------------------------------------------------------------------------------------------------------
// Operations on a loaded map

void CvWorldBuilderMap::Resize(uint uiWidth, uint uiHeight)
{
	if(uiWidth == 0 || uiHeight == 0)
		return;
	if(static_cast<unsigned __int64>(uiWidth) * uiHeight > MaxMapSize)
		return;
	m_kMapDesc.uiWidth = uiWidth;
	m_kMapDesc.uiHeight = uiHeight;
}

void CvWorldBuilderMap::SetWorldType(const char* szWorldType)
{
	const size_t uiLength = szWorldType != NULL ? strlen(szWorldType) : 0;
	if(uiLength == 0 || uiLength >= sizeof(m_szWorldType))
	{
		memset(m_szWorldType, 0, sizeof(m_szWorldType));
		return;
	}
	// The name and its NUL; the bytes after the NUL keep what they held (observed in the civ5map A/B, 2026-11-29).
	memcpy(m_szWorldType, szWorldType, uiLength + 1);
}

void CvWorldBuilderMap::ClearScenarioData(bool bPreserveImprovements)
{
	for(uint i = 0; i < MaxMapSize; ++i)
	{
		PlotScenarioData& kPlot = m_akScenarioData[i];
		const byte byImprovement = kPlot.m_byImprovement;
		memset(&kPlot, 0xFF, sizeof(kPlot));
		if(bPreserveImprovements)
			kPlot.m_byImprovement = byImprovement;
	}
	// The game description's constructed values. The default speed becomes the empty string by its first byte
	// alone: the bytes after it keep what they held (observed in the civ5map A/B, 2026-11-29).
	m_kGameDesc.szDefaultSpeed[0] = 0;
	m_kGameDesc.uiStartingTurn = 0;
	m_kGameDesc.uiMaxTurns = 0;
	m_kGameDesc.uiTargetScore = 0;
	m_kGameDesc.iStartYear = -4000;
	m_kGameDesc.byPlayerCount = 0;
	m_kGameDesc.byCityStateCount = 0;
	m_kGameDesc.byTeamCount = 0;
	m_kUnits.Release();
	m_kUnitNames.Release();
	m_kCities.Release();
	m_kVictoryTypes.Clear();
	m_kGameOptions.Clear();
	m_kVisibility.Reset();
	memset(m_aiCityStateInfluence, 0, sizeof(m_aiCityStateInfluence));
}

void CvWorldBuilderMap::SwapPlayers(byte byPlayer1, byte byPlayer2)
{
	const uint uiPlayers = MIN(static_cast<uint>(m_kGameDesc.byPlayerCount), MaxPlayers);
	if(byPlayer1 >= uiPlayers || byPlayer2 >= uiPlayers || byPlayer1 == byPlayer2)
		return;

	// The two player records, byte for byte.
	byte abTemp[sizeof(Player)];
	memcpy(abTemp, &m_akPlayers[byPlayer1], sizeof(Player));
	memcpy(static_cast<void*>(&m_akPlayers[byPlayer1]), &m_akPlayers[byPlayer2], sizeof(Player));
	memcpy(static_cast<void*>(&m_akPlayers[byPlayer2]), abTemp, sizeof(Player));

	// Every owner on the plots: culture, route, the plot's city, the units of the plot's stack.
	const uint uiPlots = MIN(GetPlotCount(), MaxMapSize);
	for(uint i = 0; i < uiPlots; ++i)
	{
		PlotScenarioData& kPlot = m_akScenarioData[i];
		SwapOwner(kPlot.m_byCulture, byPlayer1, byPlayer2);
		SwapOwner(kPlot.m_byRouteOwner, byPlayer1, byPlayer2);
		City* pCity = m_kCities[kPlot.m_hCity];
		if(pCity != NULL)
			SwapOwner(pCity->m_byOwner, byPlayer1, byPlayer2);
		ForEachStackedUnit(m_kUnits, kPlot.m_hUnitStack,
						   [&](Unit& kUnit) { SwapOwner(kUnit.m_byOwner, byPlayer1, byPlayer2); });
	}

	// The two players' rows of city-state influence.
	const uint uiCityStates = MIN(static_cast<uint>(m_kGameDesc.byCityStateCount), MaxCityStates);
	for(uint c = 0; c < uiCityStates; ++c)
	{
		const int iTemp = m_aiCityStateInfluence[byPlayer1][c];
		m_aiCityStateInfluence[byPlayer1][c] = m_aiCityStateInfluence[byPlayer2][c];
		m_aiCityStateInfluence[byPlayer2][c] = iTemp;
	}
}

//---------------------------------------------------------------------------------------------------------------------
// PreviewPlayableCivCount

uint CvWorldBuilderMap::PreviewPlayableCivCount(const wchar_t* wszFilename)
{
	if(wszFilename == NULL || wszFilename[0] == 0)
		return 0;
	HANDLE hFile = CreateFileW(wszFilename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
							   FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile == INVALID_HANDLE_VALUE)
		return 0;
	byte abHeader[10];
	DWORD dwRead = 0;
	const bool bRead = ReadFile(hFile, abHeader, sizeof(abHeader), &dwRead, NULL) != FALSE &&
					   dwRead == sizeof(abHeader);
	CloseHandle(hFile);
	if(!bRead)
		return 0;
	const bool bScenarioFile = (abHeader[0] & 0x80) != 0;
	const uint uiVersion = abHeader[0] & 0x7F;
	if(!bScenarioFile || uiVersion < 6)
		return 0;
	return abHeader[9];
}

//---------------------------------------------------------------------------------------------------------------------
// Load

bool CvWorldBuilderMap::Load(const wchar_t* wszFilename, const CvWorldBuilderMapTypeDesc& kTypeDesc, bool bScenario)
{
	std::vector<byte> kFileData;
	if(!ReadWholeFile(wszFilename, kFileData))
		return false;
	Cursor kIn(kFileData.empty() ? NULL : &kFileData[0], kFileData.size());

	// Header: version, size, playable count, flags.
	byte byVersionByte = 0;
	uint uiWidth = 0, uiHeight = 0;
	if(!kIn.U8(byVersionByte) || !kIn.U32(uiWidth) || !kIn.U32(uiHeight))
		return false;
	const uint uiVersion = byVersionByte & 0x7F;
	const bool bScenarioFile = (byVersionByte & 0x80) != 0;
	// Versions 6, 7 and 9 to 12 are read; no files of the others are known.
	if(uiVersion < 6 || uiVersion == 8 || uiVersion > FileVersion)
		return false;
	const bool bLegacy = uiVersion <= 7;
	const unsigned __int64 uiPlots64 = static_cast<unsigned __int64>(uiWidth) * uiHeight;
	if(uiPlots64 > MaxMapSize)
		return false;
	const uint uiPlots = static_cast<uint>(uiPlots64);
	byte byPlayable = 0;
	uint uiFlags = 0;
	if(!kIn.U8(byPlayable) || !kIn.U32(uiFlags))
		return false;

	// The map sections: terrain, features, wonders, resources, mod data, map name (not in version 6), description.
	enum { TERRAIN, FEATURES, WONDERS, RESOURCES, MODDATA, NAME, DESCRIPTION, MAP_SECTIONS };
	uint auiLength[MAP_SECTIONS] = {};
	unsigned __int64 uiTotal = 0;
	for(uint i = 0; i < MAP_SECTIONS; ++i)
	{
		if(uiVersion == 6 && i == NAME)
			continue;
		if(!kIn.U32(auiLength[i]))
			return false;
		uiTotal += auiLength[i];
	}
	if(uiTotal == 0)
		return false;
	byte* apSection[MAP_SECTIONS] = {};
	for(uint i = 0; i < MAP_SECTIONS; ++i)
	{
		if(!kIn.Take(auiLength[i], apSection[i]))
			return false;
	}
	byte* pWorldType = NULL;
	uint uiWorldTypeLength = 0;
	if(uiVersion >= 11)
	{
		if(!kIn.U32(uiWorldTypeLength) || uiWorldTypeLength > kWorldTypeSize || !kIn.Take(uiWorldTypeLength, pWorldType))
			return false;
	}
	byte* pPlots = NULL;
	if(!kIn.Take(static_cast<unsigned __int64>(uiPlots) * kFilePlot, pPlots))
		return false;
	if(auiLength[MODDATA] > 0 && !ModDataFits(apSection[MODDATA], auiLength[MODDATA]))
		return false;

	// The map part.
	FileTypes kFileTypes;
	kFileTypes.kTerrain.Deserialize(apSection[TERRAIN], auiLength[TERRAIN]);
	kFileTypes.kFeatures.Deserialize(apSection[FEATURES], auiLength[FEATURES]);
	kFileTypes.kWonders.Deserialize(apSection[WONDERS], auiLength[WONDERS]);
	kFileTypes.kResources.Deserialize(apSection[RESOURCES], auiLength[RESOURCES]);
	m_kMapDesc.uiWidth = uiWidth;
	m_kMapDesc.uiHeight = uiHeight;
	m_uiFlags = bLegacy ? (uiFlags | FLAG_OLD_GOODIE_RULES | FLAG_TRANSFERABLE) : uiFlags;
	m_sMapName = SectionString(apSection[NAME], auiLength[NAME]);
	m_sMapDescription = SectionString(apSection[DESCRIPTION], auiLength[DESCRIPTION]);
	memset(m_szWorldType, 0, sizeof(m_szWorldType));
	if(uiWorldTypeLength > 0)
		memcpy(m_szWorldType, pWorldType, uiWorldTypeLength);
	if(auiLength[MODDATA] == 0)
		m_kModData.ResetTypes();
	else
		m_kModData.Deserialize(apSection[MODDATA]);
	if(uiPlots > 0)
		memcpy(static_cast<void*>(m_akMapData), pPlots, static_cast<size_t>(uiPlots) * kFilePlot);

	// The scenario part.
	const bool bReadScenario = bScenarioFile && bScenario;
	if(bReadScenario)
	{
		if(bLegacy)
			ClearScenarioData(false);
		byte* pGame = NULL;
		if(!kIn.Take(kFileGameDescription, pGame))
			return false;
		memcpy(static_cast<void*>(&m_kGameDesc), pGame, kFileGameDescription);
		const uint uiPlayers = m_kGameDesc.byPlayerCount;
		const uint uiCityStates = m_kGameDesc.byCityStateCount;
		const uint uiTeams = m_kGameDesc.byTeamCount;
		if(uiPlayers > MaxPlayers || uiCityStates > MaxCityStates || uiTeams > MaxTeams)
			return false;

		// The section lengths: versions 6 and 7 have no promotion list and no unit names.
		enum { IMPROVEMENTS, UNITTYPES, TECHS, POLICIES, BUILDINGS, PROMOTIONS, UNITS, UNITNAMES, CITIES, VICTORY,
			   OPTIONS, SCENARIO_SECTIONS };
		uint auiScenario[SCENARIO_SECTIONS] = {};
		unsigned __int64 uiBlock = 0;
		for(uint i = 0; i < SCENARIO_SECTIONS; ++i)
		{
			if(bLegacy && (i == PROMOTIONS || i == UNITNAMES))
				continue;
			if(!kIn.U32(auiScenario[i]))
				return false;
			uiBlock += auiScenario[i];
		}
		const uint uiRelationBytes = FRelationshipBitset<MaxTeams, true>::GetSerializedSize(uiTeams);
		const unsigned __int64 uiVisibilityBits = static_cast<unsigned __int64>(uiTeams) * uiPlots;
		const uint uiVisibilityBytes = static_cast<uint>(uiVisibilityBits / 8 + ((uiVisibilityBits % 8) ? 1 : 0));
		const uint uiInfluenceBytes = uiPlayers * MaxCityStates * sizeof(int);
		// Version 9 counted no influence in the block although the file holds it (SPEC.md 12.4).
		uiBlock += 5ull * uiRelationBytes + uiVisibilityBytes + (uiVersion >= 10 ? uiInfluenceBytes : 0);
		byte* pBlock = NULL;
		if(!kIn.Take(uiBlock, pBlock))
			return false;
		Cursor kBlock(pBlock, static_cast<size_t>(uiBlock));
		byte* apScenario[SCENARIO_SECTIONS] = {};
		for(uint i = 0; i < SCENARIO_SECTIONS; ++i)
		{
			if(!kBlock.Take(auiScenario[i], apScenario[i]))
				return false;
		}
		kFileTypes.kImprovements.Deserialize(apScenario[IMPROVEMENTS], auiScenario[IMPROVEMENTS]);
		kFileTypes.kUnits.Deserialize(apScenario[UNITTYPES], auiScenario[UNITTYPES]);
		kFileTypes.kTechs.Deserialize(apScenario[TECHS], auiScenario[TECHS]);
		kFileTypes.kPolicies.Deserialize(apScenario[POLICIES], auiScenario[POLICIES]);
		kFileTypes.kBuildings.Deserialize(apScenario[BUILDINGS], auiScenario[BUILDINGS]);
		kFileTypes.kPromotions.Deserialize(apScenario[PROMOTIONS], auiScenario[PROMOTIONS]);
		if(uiVersion >= 12)
		{
			LoadUnitsV12(m_kUnits, apScenario[UNITS], auiScenario[UNITS]);
			LoadAllocatorAsStored(m_kCities, apScenario[CITIES], auiScenario[CITIES]);
		}
		else if(uiVersion >= 9)
		{
			LoadAllocatorConverted<Unit, 16, UnitV2>(m_kUnits, apScenario[UNITS], auiScenario[UNITS], kFileUnitV2,
													 ParseUnitV2);
			LoadAllocatorConverted<City, 8, CityV2>(m_kCities, apScenario[CITIES], auiScenario[CITIES], kFileCityV2,
													ParseCityV2);
		}
		else
		{
			LoadAllocatorConverted<Unit, 16, OldUnit>(m_kUnits, apScenario[UNITS], auiScenario[UNITS], kFileOldUnit,
													  ParseOldUnit);
			LoadAllocatorConverted<City, 8, OldCity>(m_kCities, apScenario[CITIES], auiScenario[CITIES], kFileOldCity,
													 ParseOldCity);
		}
		if(bLegacy)
			m_kUnitNames.Release();
		else
			LoadAllocatorAsStored(m_kUnitNames, apScenario[UNITNAMES], auiScenario[UNITNAMES]);
		m_kVictoryTypes.Deserialize(apScenario[VICTORY], auiScenario[VICTORY]);
		m_kGameOptions.Deserialize(apScenario[OPTIONS], auiScenario[OPTIONS]);

		// The five team relations.
		byte* apRelations[5] = {};
		for(int i = 0; i < 5; ++i)
		{
			if(!kBlock.Take(uiRelationBytes, apRelations[i]))
				return false;
		}
		m_kTeamsInContact = FRelationshipBitset<MaxTeams, true>();
		m_kTeamsAtWar = FRelationshipBitset<MaxTeams, false>();
		m_kTeamsAtPermanentWarOrPeace = FRelationshipBitset<MaxTeams, true>();
		m_kTeamsSharingOpenBorders = FRelationshipBitset<MaxTeams, true>();
		m_kTeamsSharingDefensivePacts = FRelationshipBitset<MaxTeams, true>();
		m_kTeamsInContact.Deserialize(apRelations[0], uiTeams);
		m_kTeamsAtWar.Deserialize(apRelations[1], uiTeams);
		m_kTeamsAtPermanentWarOrPeace.Deserialize(apRelations[2], uiTeams);
		m_kTeamsSharingOpenBorders.Deserialize(apRelations[3], uiTeams);
		m_kTeamsSharingDefensivePacts.Deserialize(apRelations[4], uiTeams);

		// City-state influence (versions 9 and up), then the visibility. In version 9 files the influence takes the
		// place of the visibility's tail, whose bytes then stay zero (product rule).
		memset(m_aiCityStateInfluence, 0, sizeof(m_aiCityStateInfluence));
		if(uiVersion >= 9)
		{
			const uint uiInfluence = uiVersion >= 10 ? uiInfluenceBytes
													 : static_cast<uint>(MIN(static_cast<size_t>(uiInfluenceBytes), kBlock.Left()));
			byte* pInfluence = NULL;
			if(!kBlock.Take(uiInfluence, pInfluence))
				return false;
			if(uiInfluence > 0)
				memcpy(m_aiCityStateInfluence, pInfluence, uiInfluence);
		}
		std::vector<byte> kVisibility(static_cast<size_t>(uiVisibilityBytes) + 1, 0);
		const uint uiVisibilityInFile = static_cast<uint>(MIN(static_cast<size_t>(uiVisibilityBytes), kBlock.Left()));
		byte* pVisibility = NULL;
		if(!kBlock.Take(uiVisibilityInFile, pVisibility))
			return false;
		if(uiVisibilityInFile > 0)
			memcpy(&kVisibility[0], pVisibility, uiVisibilityInFile);
		m_kVisibility.Reset();
		m_kVisibility.Deserialize(&kVisibility[0], static_cast<uint>(uiVisibilityBits));

		// Teams, players, city states, scenario plot records.
		const uint uiPlayerRecord = bLegacy ? kFileOldPlayer : kFilePlayer;
		byte* pTeams = NULL;
		byte* pPlayers = NULL;
		byte* pCityStates = NULL;
		byte* pScenarioPlots = NULL;
		if(!kIn.Take(static_cast<unsigned __int64>(uiTeams) * kFileTeam, pTeams) ||
		   !kIn.Take(static_cast<unsigned __int64>(uiPlayers) * uiPlayerRecord, pPlayers) ||
		   !kIn.Take(static_cast<unsigned __int64>(uiCityStates) * uiPlayerRecord, pCityStates) ||
		   !kIn.Take(static_cast<unsigned __int64>(uiPlots) * kFilePlot, pScenarioPlots))
			return false;
		for(uint i = 0; i < uiTeams; ++i)
			memcpy(static_cast<void*>(&m_akTeams[i]), pTeams + static_cast<size_t>(i) * kFileTeam, kFileTeam);
		for(uint i = 0; i < uiPlayers + uiCityStates; ++i)
		{
			Player& kPlayer = i < uiPlayers ? m_akPlayers[i] : m_akCityStates[i - uiPlayers];
			const byte* pRecord = i < uiPlayers ? pPlayers + static_cast<size_t>(i) * uiPlayerRecord
												: pCityStates + static_cast<size_t>(i - uiPlayers) * uiPlayerRecord;
			if(bLegacy)
			{
				OldPlayer kOld;
				memcpy(static_cast<void*>(&kOld), pRecord, kFileOldPlayer);
				memset(static_cast<void*>(&kPlayer), 0, sizeof(Player));
				new(&kPlayer) Player(kOld);
			}
			else
			{
				memcpy(static_cast<void*>(&kPlayer), pRecord, kFilePlayer);
			}
		}
		if(uiPlots > 0)
			memcpy(static_cast<void*>(m_akScenarioData), pScenarioPlots, static_cast<size_t>(uiPlots) * kFilePlot);
	}
	else if(bScenario)
	{
		ClearScenarioData(false);
	}

	// Type translation: the file's IDs become the game's.
	TranslateMapPlots(m_akMapData, uiPlots, kFileTypes, kTypeDesc);
	if(bReadScenario)
	{
		ScenarioRefs kRefs;
		kRefs.akPlots = m_akScenarioData;
		kRefs.uiPlots = uiPlots;
		kRefs.pUnits = &m_kUnits;
		kRefs.pCities = &m_kCities;
		kRefs.akTeams = m_akTeams;
		kRefs.uiTeams = m_kGameDesc.byTeamCount;
		kRefs.akPlayers = m_akPlayers;
		kRefs.uiPlayers = m_kGameDesc.byPlayerCount;
		TranslateScenario(kRefs, kFileTypes, kTypeDesc, bLegacy);
	}
	return true;
}

//---------------------------------------------------------------------------------------------------------------------
// Save (always version 12)

bool CvWorldBuilderMap::Save(const wchar_t* wszFilename, const CvWorldBuilderMapTypeDesc& kTypeDesc, bool bScenario) const
{
	if(wszFilename == NULL || wszFilename[0] == 0)
		return false;
	const uint uiPlots = MIN(GetPlotCount(), MaxMapSize);
	const uint uiPlayers = MIN(static_cast<uint>(m_kGameDesc.byPlayerCount), MaxPlayers);
	const uint uiCityStates = MIN(static_cast<uint>(m_kGameDesc.byCityStateCount), MaxCityStates);
	const uint uiTeams = MIN(static_cast<uint>(m_kGameDesc.byTeamCount), MaxTeams);
	std::vector<byte> kOut;
	kOut.reserve(4096 + static_cast<size_t>(uiPlots) * 2 * kFilePlot);

	// Header.
	AppendU8(kOut, static_cast<byte>(FileVersion | (bScenario ? 0x80 : 0)));
	AppendU32(kOut, m_kMapDesc.uiWidth);
	AppendU32(kOut, m_kMapDesc.uiHeight);
	byte byPlayable = 0;
	if(bScenario)
	{
		for(uint i = 0; i < uiPlayers; ++i)
		{
			if(m_akPlayers[i].m_bPlayable)
				++byPlayable;
		}
	}
	AppendU8(kOut, byPlayable);

	// Map header and sections; the lists are the game's, which the IDs in memory refer to.
	const bool bModData = m_kModData.m_kMapModData.GetFieldCount() > 0 || m_kModData.m_kPlotModData.GetFieldCount() > 0;
	const uint uiModData = bModData ? static_cast<uint>(m_kModData.GetSerializedSize()) : 0;
	AppendU32(kOut, m_uiFlags);
	AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kTerrainTypes.GetSerializedSize()));
	AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kFeatures.GetSerializedSize()));
	AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kNaturalWonders.GetSerializedSize()));
	AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kResources.GetSerializedSize()));
	AppendU32(kOut, uiModData);
	AppendU32(kOut, static_cast<uint>(m_sMapName.GetLength() + 1));
	AppendU32(kOut, static_cast<uint>(m_sMapDescription.GetLength() + 1));
	AppendTypeList(kOut, kTypeDesc.m_kTerrainTypes);
	AppendTypeList(kOut, kTypeDesc.m_kFeatures);
	AppendTypeList(kOut, kTypeDesc.m_kNaturalWonders);
	AppendTypeList(kOut, kTypeDesc.m_kResources);
	if(uiModData > 0)
	{
		const size_t uiStart = kOut.size();
		kOut.resize(uiStart + uiModData, 0);
		m_kModData.Serialize(&kOut[uiStart]);
	}
	AppendString(kOut, m_sMapName);
	AppendString(kOut, m_sMapDescription);
	AppendU32(kOut, kWorldTypeSize);
	Append(kOut, m_szWorldType, kWorldTypeSize);
	Append(kOut, m_akMapData, static_cast<size_t>(uiPlots) * kFilePlot);

	if(bScenario)
	{
		Append(kOut, &m_kGameDesc, kFileGameDescription);
		// Without unit records the unit-type and promotion lists are left out.
		const bool bUnits = EntryCount(m_kUnits) > 0;
		const uint uiUnits = bUnits ? static_cast<uint>(sizeof(int) + EntryCount(m_kUnits) * kFileUnit) : 0;
		AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kImprovements.GetSerializedSize()));
		AppendU32(kOut, bUnits ? static_cast<uint>(kTypeDesc.m_kUnits.GetSerializedSize()) : 0);
		AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kTechs.GetSerializedSize()));
		AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kPolicies.GetSerializedSize()));
		AppendU32(kOut, static_cast<uint>(kTypeDesc.m_kBuildingTypes.GetSerializedSize()));
		AppendU32(kOut, bUnits ? static_cast<uint>(kTypeDesc.m_kUnitPromotions.GetSerializedSize()) : 0);
		AppendU32(kOut, uiUnits);
		AppendU32(kOut, m_kUnitNames.GetSerializedSize());
		AppendU32(kOut, m_kCities.GetSerializedSize());
		AppendU32(kOut, m_kVictoryTypes.GetSerializedSize());
		AppendU32(kOut, m_kGameOptions.GetSerializedSize());

		AppendTypeList(kOut, kTypeDesc.m_kImprovements);
		if(bUnits)
			AppendTypeList(kOut, kTypeDesc.m_kUnits);
		AppendTypeList(kOut, kTypeDesc.m_kTechs);
		AppendTypeList(kOut, kTypeDesc.m_kPolicies);
		AppendTypeList(kOut, kTypeDesc.m_kBuildingTypes);
		if(bUnits)
			AppendTypeList(kOut, kTypeDesc.m_kUnitPromotions);
		SaveUnits(m_kUnits, kOut);
		if(m_kUnitNames.GetSerializedSize() > 0)
		{
			const size_t uiStart = kOut.size();
			kOut.resize(uiStart + m_kUnitNames.GetSerializedSize());
			m_kUnitNames.Serialize(&kOut[uiStart]);
		}
		if(m_kCities.GetSerializedSize() > 0)
		{
			const size_t uiStart = kOut.size();
			kOut.resize(uiStart + m_kCities.GetSerializedSize());
			m_kCities.Serialize(&kOut[uiStart]);
		}
		if(m_kVictoryTypes.GetSerializedSize() > 0)
		{
			const size_t uiStart = kOut.size();
			kOut.resize(uiStart + m_kVictoryTypes.GetSerializedSize());
			m_kVictoryTypes.Serialize(&kOut[uiStart]);
		}
		if(m_kGameOptions.GetSerializedSize() > 0)
		{
			const size_t uiStart = kOut.size();
			kOut.resize(uiStart + m_kGameOptions.GetSerializedSize());
			m_kGameOptions.Serialize(&kOut[uiStart]);
		}

		// Relations, influence, visibility.
		const uint uiRelationBytes = FRelationshipBitset<MaxTeams, true>::GetSerializedSize(uiTeams);
		if(uiRelationBytes > 0)
		{
			size_t uiStart = kOut.size();
			kOut.resize(uiStart + 5 * static_cast<size_t>(uiRelationBytes));
			m_kTeamsInContact.Serialize(&kOut[uiStart], uiTeams);
			m_kTeamsAtWar.Serialize(&kOut[uiStart + uiRelationBytes], uiTeams);
			m_kTeamsAtPermanentWarOrPeace.Serialize(&kOut[uiStart + 2 * uiRelationBytes], uiTeams);
			m_kTeamsSharingOpenBorders.Serialize(&kOut[uiStart + 3 * uiRelationBytes], uiTeams);
			m_kTeamsSharingDefensivePacts.Serialize(&kOut[uiStart + 4 * uiRelationBytes], uiTeams);
		}
		for(uint i = 0; i < uiPlayers; ++i)
			Append(kOut, m_aiCityStateInfluence[i], sizeof(m_aiCityStateInfluence[i]));
		const uint uiVisibilityBits = uiTeams * uiPlots;
		const uint uiVisibilityBytes = uiVisibilityBits / 8 + ((uiVisibilityBits % 8) ? 1 : 0);
		if(uiVisibilityBytes > 0)
		{
			const size_t uiStart = kOut.size();
			kOut.resize(uiStart + uiVisibilityBytes);
			m_kVisibility.Serialize(&kOut[uiStart], uiVisibilityBits);
		}

		// Teams, players, city states, scenario plot records.
		for(uint i = 0; i < uiTeams; ++i)
			Append(kOut, &m_akTeams[i], kFileTeam);
		for(uint i = 0; i < uiPlayers; ++i)
			Append(kOut, &m_akPlayers[i], kFilePlayer);
		for(uint i = 0; i < uiCityStates; ++i)
			Append(kOut, &m_akCityStates[i], kFilePlayer);
		Append(kOut, m_akScenarioData, static_cast<size_t>(uiPlots) * kFilePlot);
	}

	return WriteWholeFile(wszFilename, kOut);
}
