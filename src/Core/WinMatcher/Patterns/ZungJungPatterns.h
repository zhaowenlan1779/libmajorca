#pragma once

#include <string_view>
#include "Core/WinMatcher/WinMatcher.h"

namespace ZungJung {
enum class Pattern {
    Chicken,
    AllSequences,
    Concealed,
    AllSimples,
    HalfFlush,
    FullFlush,
    NineGates,
    ValueHonor,
    SmallThreeDragons,
    BigThreeDragons,
    SmallThreeWinds,
    BigThreeWinds,
    SmallFourWinds,
    BigFourWinds,
    AllHonors,
    AllTriplets,
    TwoConcealed,
    ThreeConcealed,
    FourConcealed,
    OneKong,
    TwoKongs,
    ThreeKongs,
    FourKongs,
    IdenticalSequences,
    TwoPairsOfSequences,
    ThreeIdenticalSequences,
    FourIdenticalSequences,
    SimilarSequences,
    SmallSimilarTriplets,
    SimilarTriplets,
    Straight,
    ThreeConsecutive,
    FourConsecutive,
    HalfOutside,
    FullOutside,
    TerminalsAndHonors,
    AllTerminals,
    FinalDraw,
    FinalDiscard,
    KongDraw,
    RobbingKong,
    Heaven,
    Earth,
    ThirteenOrphans,
    SevenPairs,
    Count
};

std::string_view PatternName(int32 Id);

// Score a single interpretation, including the position of the winning tile.
struct WinContext {
    int32 Seat;
    bool Tsumo;
    bool Opening;
    bool Last;
    bool KongDraw;
    bool RobbingKong;
};

WinningCombination Score(const CombinationSearchResult& Hand, const WinContext& Context);
} // namespace ZungJung
