#pragma once

#include "Core/WinMatcher/Patterns/Pattern.h"

struct SichuanMahjongOptions;
enum class SichuanPattern {
    Root,
    AllPungs,
    GoldenHook,
    FullFlush,
    SevenPairs,
    OutsideHand,
    AllPungs258,
    ConcealedHand,
    AllSimples,
    HeavenlyWin,
    EarthlyWin,
    KongTsumo,
    KongDealIn,
    RobbingKong,
    LastTile,
    SelfDraw,
    Count
};
std::string_view SichuanPatternName(int32 Id);

constexpr int32 ToPatternID(SichuanPattern Pattern) {
    return static_cast<int32>(Pattern);
}

std::map<int32, std::unique_ptr<PatternMatcher>> CreateSichuanHandPatterns(
    WinMatcher& Parent, const SichuanMahjongOptions& Options);
std::map<int32, std::unique_ptr<PatternMatcher>> CreateSichuanWinPatterns(
    WinMatcher& Parent, const SichuanMahjongOptions& Options);
std::map<int32, std::vector<int32>> GetSichuanPatternRelations();
