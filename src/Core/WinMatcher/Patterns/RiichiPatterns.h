// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <map>
#include <memory>
#include <vector>
#include "Core/Rules/RiichiInterruption.h"

enum class RiichiPatterns {
    // Yakumans
    FourteenCardinals,
    FourteenCardinalsPure,
    FourConcealedPungs,
    FourConcealedPungsFinalPair,
    MajorDragons,
    MinorWinds,
    MajorWinds,
    AllSymbols,
    AllGreen,
    AllCardinalsStrong,
    ChuRen,
    ChuRenPure,
    FourKongs,
    HeavenWin,
    EarthWin,
    
    // Local-rule yakumans
    HumanWin,

    // Yakus
    Riichi,
    YiPaTsu,
    Tsumo,
    PinHu,
    DanYao,
    YiPeiKo,
    YakuP,
    YakuF,
    YakuC,
    YakuRoundWind,
    YakuSelfWind,
    YakuHaiGeneral,
    KongTsumo,
    StealKong,
    LastTsumo,
    LastRon,
    ThreeSuitChows,
    OneSuitStraight,
    ContainsCardinalsWeak,
    SevenPairs,
    AllPungKong,
    ThreeConcealedPung,
    ThreeKongs,
    ThreeSuitPungs,
    AllCardinalsWeak,
    MinorDragons,
    DoubleRiichi,
    OneSuitWeak,
    ContainsCardinalsStrong,
    TwoPeiKo,
    OneSuitStrong,
    
    // Local-rule yakus
    StealRiichi,
    AllBorrow,

    // Non yakus
    Dora,
    UraDora,
    AkaDora,
    AllAkaBonus,
    FlowerBonus,
};

constexpr int32 RiichiPatternGroupID = 0;

constexpr int32 ToPatternID(RiichiPatterns Pattern) {
    return (RiichiPatternGroupID << 16) + static_cast<int16>(Pattern);
}

struct RiichiPatternOptions {
    bool AllowExposedDanyao = true;
    bool AllowPinHuTsumo = true;
    bool AllGreenRequiresDragon = false;
    bool UseLocalPatterns = false;
    int32 HumanWinHan = -1;

    bool FlowerCountsAsStealKong = false;
    bool FlowerCountsAsKongTsumo = false;

    RiichiInterruptionRules YiPaTsuInterruptions;
    RiichiInterruptionRules DoubleRiichiInterruptions;
    RiichiInterruptionRules YakumanInterruptions;
};

struct Combination;
bool IsTwoSidedWait(const Combination& Comb, int32 LastTileIndex);

class WinMatcher;
class PatternMatcher;
std::map<int32, std::unique_ptr<PatternMatcher>> CreateRiichiPatterns( 
    WinMatcher& Parent, const RiichiPatternOptions& Options);

// (PatternID, Children pattern IDs)
std::map<int32, std::vector<int32>> GetRiichiPatternRelations(const RiichiPatternOptions& Options);
