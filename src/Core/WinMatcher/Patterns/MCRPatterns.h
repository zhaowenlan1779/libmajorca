#pragma once
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include "Core/MahjongRule.h"

enum class MCRPatterns {
    BigFourWinds,
    BigThreeDragons,
    AllGreen,
    NineGates,
    FourKongs,
    SevenShiftedPairs,
    ThirteenOrphans,
    AllTerminals,
    LittleFourWinds,
    LittleThreeDragons,
    AllHonors,
    FourConcealedPungs,
    PureTerminalChows,
    QuadrupleChow,
    FourPureShiftedPungs,
    FourPureShiftedChows,
    ThreeKongs,
    AllTerminalsAndHonors,
    SevenPairs,
    GreaterHonorsAndKnittedTiles,
    AllEvenPungs,
    FullFlush,
    PureTripleChow,
    PureShiftedPungs,
    UpperTiles,
    MiddleTiles,
    LowerTiles,
    PureStraight,
    ThreeSuitedTerminalChows,
    PureShiftedChows,
    AllFives,
    TriplePung,
    ThreeConcealedPungs,
    LesserHonorsAndKnittedTiles,
    KnittedStraight,
    UpperFour,
    LowerFour,
    BigThreeWinds,
    MixedStraight,
    ReversibleTiles,
    MixedTripleChow,
    MixedShiftedPungs,
    ChickenHand,
    LastTileDraw,
    LastTileClaim,
    OutWithReplacementTile,
    RobbingTheKong,
    AllPungs,
    HalfFlush,
    MixedShiftedChows,
    AllTypes,
    MeldedHand,
    TwoConcealedKongs,
    TwoDragonPungs,
    OutsideHand,
    FullyConcealedHand,
    TwoMeldedKongs,
    LastTile,
    DragonPung,
    PrevalentWind,
    SeatWind,
    ConcealedHand,
    AllChows,
    TileHog,
    DoublePung,
    TwoConcealedPungs,
    ConcealedKong,
    AllSimples,
    PureDoubleChow,
    MixedDoubleChow,
    ShortStraight,
    TwoTerminalChows,
    PungOfTerminalsOrHonors,
    MeldedKong,
    OneVoidedSuit,
    NoHonors,
    EdgeWait,
    ClosedWait,
    SingleWait,
    SelfDrawn,
    FlowerTiles,
    MixedKongs,
    Count
};

constexpr int32 ToPatternID(MCRPatterns Pattern) {
    return (3 << 16) + static_cast<int32>(Pattern);
}

struct MCRPatternOptions {
    std::set<MCRPatterns> SevenPairsExtensions;
    std::set<MCRPatterns> ExcludeFullyConcealedHand;
    int32 ChickenPoints = 8;
    int32 SevenPairsPoints = 24;
    int32 MixedKongPoints = 0; // Zero scores the two single kong fans separately.
    int32 TwoConcealedKongPoints = 6;
    bool bAddConcealedKongBonuses = false;
    bool bGreenHalfFlush = false;
    bool bTerminalsDoublePung = false;
    bool bTerminalsTriplePung = false;
    bool bNineGatesExtraTerminal = false;
    bool bKnittedAllChows = true;
    bool bKnittedWait = true;

    static MCRPatternOptions China1998();
    static MCRPatternOptions MIL2025();
    static MCRPatternOptions World();
};

struct Combination;
int32 CountMCRTileHogs(const std::vector<Combination>& Groups);
class MCRWinMatcher;
class PatternMatcher;
std::string_view MCRPatternName(int32 Id);
std::map<int32, std::unique_ptr<PatternMatcher>> CreateMCRPatterns(MCRWinMatcher&,
                                                                   const MCRPatternOptions&);
std::map<int32, std::vector<int32>> GetMCRPatternRelations(const MCRPatternOptions&);
