#include "Match/NMMatchData.h"

#include "Core/NMPaths.h"

const UNMMatchRulesData* UNMMatchRulesData::Get() { return Cast<UNMMatchRulesData>(LoadResident(NMPaths::MatchRules, StaticClass())); }

namespace
{
	const UNMMatchHudData& HudOrEmpty(UObject* Loaded)
	{
		const UNMMatchHudData* D = Cast<UNMMatchHudData>(Loaded);
		return D ? *D : *GetDefault<UNMMatchHudData>();
	}
}

const UNMMatchHudData& UNMMatchHudData::NoMercy() { return HudOrEmpty(LoadResident(NMPaths::MatchHudNoMercy, StaticClass())); }
const UNMMatchHudData& UNMMatchHudData::VPW2() { return HudOrEmpty(LoadResident(NMPaths::MatchHudVPW2, StaticClass())); }
const UNMMatchHudData& UNMMatchHudData::Revenge() { return HudOrEmpty(LoadResident(NMPaths::MatchHudRevenge, StaticClass())); }
const UNMMatchHudData& UNMMatchHudData::WM2000() { return HudOrEmpty(LoadResident(NMPaths::MatchHudWM2000, StaticClass())); }
