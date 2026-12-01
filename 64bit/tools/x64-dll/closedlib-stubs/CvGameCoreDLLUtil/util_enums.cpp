// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// CvGameCoreDLLUtil: the enum serializers of CvEnumSerialization.h, the two enum toString overloads and
// CvStringUtils::FromUTF8ToUTF16 (SPEC.md section 10).
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#include "sdk_prelude.h"
#include <FireWorks/FString.h>
#include "CvString.h"
#include "CvEnums.h"
#include <FireWorks/FAutoVariableBase.h>
#include <FireWorks/FStlContainerSerialization.h>
#include "CvEnumSerialization.h"
#include "CvStringUtils.h"

#include <string.h>

//---------------------------------------------------------------------------------------------------------------------
// Enum serializers: the value as a 4-byte int.

#define CV_INT_ENUM_SERIALIZATION(EnumType)                                     \
	FDataStream& operator<<(FDataStream& saveTo, const EnumType& value)       \
	{                                                                           \
		const int iValue = static_cast<int>(value);                             \
		saveTo << iValue;                                                       \
		return saveTo;                                                          \
	}                                                                           \
	FDataStream& operator>>(FDataStream& loadFrom, EnumType& value)           \
	{                                                                           \
		int iValue = 0;                                                         \
		loadFrom >> iValue;                                                     \
		value = static_cast<EnumType>(iValue);                                  \
		return loadFrom;                                                        \
	}

CV_INT_ENUM_SERIALIZATION(ActivityTypes)
CV_INT_ENUM_SERIALIZATION(AdvancedStartActionTypes)
CV_INT_ENUM_SERIALIZATION(ArtStyleTypes)
CV_INT_ENUM_SERIALIZATION(AutomateTypes)
CV_INT_ENUM_SERIALIZATION(BandwidthType)
CV_INT_ENUM_SERIALIZATION(BeliefTypes)
CV_INT_ENUM_SERIALIZATION(BuildTypes)
CV_INT_ENUM_SERIALIZATION(BuildingClassTypes)
CV_INT_ENUM_SERIALIZATION(BuildingTypes)
CV_INT_ENUM_SERIALIZATION(ButtonPopupTypes)
CV_INT_ENUM_SERIALIZATION(CalendarTypes)
CV_INT_ENUM_SERIALIZATION(ChatTargetTypes)
CV_INT_ENUM_SERIALIZATION(CityAIFocusTypes)
CV_INT_ENUM_SERIALIZATION(CitySpecializationTypes)
CV_INT_ENUM_SERIALIZATION(CivLoginStates)
CV_INT_ENUM_SERIALIZATION(CivilizationTypes)
CV_INT_ENUM_SERIALIZATION(ClimateTypes)
CV_INT_ENUM_SERIALIZATION(ColorTypes)
CV_INT_ENUM_SERIALIZATION(CommandTypes)
CV_INT_ENUM_SERIALIZATION(CultureLevelTypes)
CV_INT_ENUM_SERIALIZATION(DiploCommentTypes)
CV_INT_ENUM_SERIALIZATION(DiploUIStateTypes)
CV_INT_ENUM_SERIALIZATION(DirectionTypes)
CV_INT_ENUM_SERIALIZATION(EndTurnBlockingTypes)
CV_INT_ENUM_SERIALIZATION(EraTypes)
CV_INT_ENUM_SERIALIZATION(FromUIDiploEventTypes)
CV_INT_ENUM_SERIALIZATION(GameExecutableTypes)
CV_INT_ENUM_SERIALIZATION(GameMapTypes)
CV_INT_ENUM_SERIALIZATION(GameMode)
CV_INT_ENUM_SERIALIZATION(GameOptionTypes)
CV_INT_ENUM_SERIALIZATION(GameSpeedTypes)
CV_INT_ENUM_SERIALIZATION(GameStateTypes)
CV_INT_ENUM_SERIALIZATION(GreatPeopleDirectiveTypes)
CV_INT_ENUM_SERIALIZATION(HandicapTypes)
CV_INT_ENUM_SERIALIZATION(ImprovementTypes)
CV_INT_ENUM_SERIALIZATION(InterfaceMessageTypes)
CV_INT_ENUM_SERIALIZATION(InvisibleTypes)
CV_INT_ENUM_SERIALIZATION(LeaderHeadTypes)
CV_INT_ENUM_SERIALIZATION(LeaderheadAnimationTypes)
CV_INT_ENUM_SERIALIZATION(LeagueNameTypes)
CV_INT_ENUM_SERIALIZATION(LeagueProjectTypes)
CV_INT_ENUM_SERIALIZATION(LeagueSpecialSessionTypes)
CV_INT_ENUM_SERIALIZATION(LeagueTypes)
CV_INT_ENUM_SERIALIZATION(MinorCivTypes)
CV_INT_ENUM_SERIALIZATION(MissionAITypes)
CV_INT_ENUM_SERIALIZATION(MissionTypes)
CV_INT_ENUM_SERIALIZATION(NetContactTypes)
CV_INT_ENUM_SERIALIZATION(NotificationTypes)
CV_INT_ENUM_SERIALIZATION(OrderTypes)
CV_INT_ENUM_SERIALIZATION(PlayerColorTypes)
CV_INT_ENUM_SERIALIZATION(PlayerOptionTypes)
CV_INT_ENUM_SERIALIZATION(PlayerTypes)
CV_INT_ENUM_SERIALIZATION(PlayerVoteTypes)
CV_INT_ENUM_SERIALIZATION(PolicyBranchTypes)
CV_INT_ENUM_SERIALIZATION(PolicyTypes)
CV_INT_ENUM_SERIALIZATION(ReligionTypes)
CV_INT_ENUM_SERIALIZATION(ReplayMessageTypes)
CV_INT_ENUM_SERIALIZATION(ResolutionDecisionTypes)
CV_INT_ENUM_SERIALIZATION(ResolutionTypes)
CV_INT_ENUM_SERIALIZATION(ResourceTypes)
CV_INT_ENUM_SERIALIZATION(RouteTypes)
CV_INT_ENUM_SERIALIZATION(SaveGameTypes)
CV_INT_ENUM_SERIALIZATION(SeaLevelTypes)
CV_INT_ENUM_SERIALIZATION(SlotClaim)
CV_INT_ENUM_SERIALIZATION(SlotStatus)
CV_INT_ENUM_SERIALIZATION(SmallAwardTypes)
CV_INT_ENUM_SERIALIZATION(StorageLocation)
CV_INT_ENUM_SERIALIZATION(TaskTypes)
CV_INT_ENUM_SERIALIZATION(TeamTypes)
CV_INT_ENUM_SERIALIZATION(TechTypes)
CV_INT_ENUM_SERIALIZATION(TurnTimerTypes)
CV_INT_ENUM_SERIALIZATION(UnitAITypes)
CV_INT_ENUM_SERIALIZATION(UnitClassTypes)
CV_INT_ENUM_SERIALIZATION(UnitTypes)
CV_INT_ENUM_SERIALIZATION(VersionTypes)
CV_INT_ENUM_SERIALIZATION(VictoryTypes)
CV_INT_ENUM_SERIALIZATION(VoteSourceTypes)
CV_INT_ENUM_SERIALIZATION(VoteTypes)
CV_INT_ENUM_SERIALIZATION(WorldSizeTypes)

#undef CV_INT_ENUM_SERIALIZATION

// GameTypes is one byte: the low byte of the value, read back sign-extended.
FDataStream& operator<<(FDataStream& saveTo, const GameTypes& value)
{
	const char cValue = static_cast<char>(static_cast<int>(value));
	saveTo << cValue;
	return saveTo;
}

FDataStream& operator>>(FDataStream& loadFrom, GameTypes& value)
{
	char cValue = 0;
	loadFrom >> cValue;
	value = static_cast<GameTypes>(static_cast<int>(static_cast<signed char>(cValue)));
	return loadFrom;
}

//---------------------------------------------------------------------------------------------------------------------
// Debug text of two enums. The names are fixed text (SPEC.md 10.2), independent of the enums' values in CvEnums.h.

namespace FSerialization
{
std::string toString(const ActivityTypes& value)
{
	switch(static_cast<int>(value))
	{
	case -1: return "NO_ACTIVITY";
	case 0: return "ACTIVITY_AWAKE";
	case 1: return "ACTIVITY_HOLD";
	case 2: return "ACTIVITY_SLEEP";
	case 3: return "ACTIVITY_HEAL";
	case 4: return "ACTIVITY_SENTRY";
	case 5: return "ACTIVITY_INTERCEPT";
	case 6: return "ACTIVITY_MISSION";
	case 7: return "NUM_ACTIVITY_TYPES";
	default: return "INVALID ENUM VALUE";
	}
}

std::string toString(const DirectionTypes& value)
{
	switch(static_cast<int>(value))
	{
	case -1: return "NO_DIRECTION";
	case 0: return "DIRECTION_NORTHEAST";
	case 1: return "DIRECTION_EAST";
	case 2: return "DIRECTION_SOUTHEAST";
	case 3: return "DIRECTION_SOUTHWEST";
	case 4: return "DIRECTION_WEST";
	case 5: return "DIRECTION_NORTHWEST";
	case 6: return "NUM_DIRECTION_TYPES";
	default: return "INVALID ENUM VALUE";
	}
}
}

//---------------------------------------------------------------------------------------------------------------------
// CvStringUtils

std::wstring CvStringUtils::FromUTF8ToUTF16(const std::string& strUTF8String)
{
	// The string up to its first NUL.
	const int iBytes = static_cast<int>(strlen(strUTF8String.c_str()));
	if(iBytes == 0)
		return std::wstring();
	const int iChars = MultiByteToWideChar(CP_UTF8, 0, strUTF8String.c_str(), iBytes, NULL, 0);
	if(iChars <= 0)
		return std::wstring();
	std::wstring kResult(static_cast<size_t>(iChars), L'\0');
	if(MultiByteToWideChar(CP_UTF8, 0, strUTF8String.c_str(), iBytes, &kResult[0], iChars) != iChars)
		return std::wstring();
	return kResult;
}
