#include <algorithm>
#include <array>
#include <bit>
#include "Core/WinMatcher/Patterns/MCRPatterns.h"
#include "Core/WinMatcher/Patterns/Pattern.h"
#include "Core/WinMatcher/WinMatcher.h"

namespace {
using P = MCRPatterns;
using C = CombinationType;
using Sets = std::vector<Combination>;
using S = TileSuit;
using E = TranscriptEventType;
constexpr std::string_view Names[] = {"Big Four Winds",
                                      "Big Three Dragons",
                                      "All Green",
                                      "Nine Gates",
                                      "Four Kongs",
                                      "Seven Shifted Pairs",
                                      "Thirteen Orphans",
                                      "All Terminals",
                                      "Little Four Winds",
                                      "Little Three Dragons",
                                      "All Honors",
                                      "Four Concealed Pungs",
                                      "Pure Terminal Chows",
                                      "Quadruple Chow",
                                      "Four Pure Shifted Pungs",
                                      "Four Pure Shifted Chows",
                                      "Three Kongs",
                                      "All Terminals and Honors",
                                      "Seven Pairs",
                                      "Greater Honors and Knitted Tiles",
                                      "All Even Pungs",
                                      "Full Flush",
                                      "Pure Triple Chow",
                                      "Pure Shifted Pungs",
                                      "Upper Tiles",
                                      "Middle Tiles",
                                      "Lower Tiles",
                                      "Pure Straight",
                                      "Three-Suited Terminal Chows",
                                      "Pure Shifted Chows",
                                      "All Fives",
                                      "Triple Pung",
                                      "Three Concealed Pungs",
                                      "Lesser Honors and Knitted Tiles",
                                      "Knitted Straight",
                                      "Upper Four",
                                      "Lower Four",
                                      "Big Three Winds",
                                      "Mixed Straight",
                                      "Reversible Tiles",
                                      "Mixed Triple Chow",
                                      "Mixed Shifted Pungs",
                                      "Chicken Hand",
                                      "Last Tile Draw",
                                      "Last Tile Claim",
                                      "Out with Replacement Tile",
                                      "Robbing the Kong",
                                      "All Pungs",
                                      "Half Flush",
                                      "Mixed Shifted Chows",
                                      "All Types",
                                      "Melded Hand",
                                      "Two Concealed Kongs",
                                      "Two Dragon Pungs",
                                      "Outside Hand",
                                      "Fully Concealed Hand",
                                      "Two Melded Kongs",
                                      "Last Tile",
                                      "Dragon Pung",
                                      "Prevalent Wind",
                                      "Seat Wind",
                                      "Concealed Hand",
                                      "All Chows",
                                      "Tile Hog",
                                      "Double Pung",
                                      "Two Concealed Pungs",
                                      "Concealed Kong",
                                      "All Simples",
                                      "Pure Double Chow",
                                      "Mixed Double Chow",
                                      "Short Straight",
                                      "Two Terminal Chows",
                                      "Pung of Terminals or Honors",
                                      "Melded Kong",
                                      "One Voided Suit",
                                      "No Honors",
                                      "Edge Wait",
                                      "Closed Wait",
                                      "Single Wait",
                                      "Self-Drawn",
                                      "Flower Tiles",
                                      "Mixed Kongs"};
static_assert(std::size(Names) == static_cast<int>(P::Count));

const auto& First(const Combination& G) {
    return G.Tiles.front();
}
bool Pung(const Combination& G) {
    return G.Type == C::Pung || G.Type == C::Kong;
}
bool Honor(FTile T) {
    return T.Suit == S::Symbols;
}
bool Terminal(FTile T) {
    return !Honor(T) && (T.Rank == 1 || T.Rank == 9);
}
bool Cardinal(FTile T) {
    return Honor(T) || Terminal(T);
}
bool Wind(FTile T) {
    return Honor(T) && T.Rank <= 4;
}
bool Dragon(FTile T) {
    return Honor(T) && T.Rank >= 5;
}
bool Green(FTile T) {
    if (Honor(T))
        return T.Rank == 6;
    return T.Suit == S::Bamboos &&
           std::string_view("23468").find('0' + T.Rank) != std::string_view::npos;
}
bool Reversible(FTile T) {
    if (Honor(T))
        return T.Rank == 5;
    const std::string_view R = T.Suit == S::Dots ? "1234589" : T.Suit == S::Bamboos ? "245689" : "";
    return R.find('0' + T.Rank) != std::string_view::npos;
}
bool Has(const Sets& G, C Type) {
    return std::ranges::any_of(G, [=](auto& A) { return A.Type == Type; });
}
bool Regular(const Sets& G) {
    return G.size() == 5;
}
bool Pairs(const Sets& G) {
    return G.size() == 7 && std::ranges::all_of(G, [](auto& A) { return A.Type == C::Pair; });
}
bool EveryTile(const Sets& G, auto Test) {
    return std::ranges::all_of(G, [&](auto& A) { return std::ranges::all_of(A.Tiles, Test); });
}
int Suits(const Sets& G) {
    unsigned Mask = 0;
    for (auto& A : G)
        for (auto T : A.Tiles)
            if (IsNumberedSuit(T.Suit))
                Mask |= 1u << static_cast<int>(T.Suit);
    return std::popcount(Mask);
}
int CountSets(const Sets& G, auto Test) {
    return static_cast<int>(std::ranges::count_if(G, Test));
}
int CountPungs(const Sets& G, auto Test) {
    return CountSets(G, [&](auto& A) { return Pung(A) && Test(First(A)); });
}
bool PairIs(const Sets& G, auto Test) {
    return std::ranges::any_of(G, [&](auto& A) { return A.Type == C::Pair && Test(First(A)); });
}
int Kongs(const Sets& G) {
    return CountSets(G, [](auto& A) { return A.Type == C::Kong; });
}
int HiddenKongs(const Sets& G) {
    return CountSets(G, [](auto& A) { return A.Exposure == ExposureType::ConcealedKong; });
}
bool Progression(const Sets& G, int NumSuits, int Step) {
    if (Suits(G) != NumSuits || std::ranges::any_of(G, [](auto& A) { return Honor(First(A)); }))
        return false;
    std::vector<int> R(G.size());
    for (std::size_t i = 0; i < G.size(); ++i)
        R[i] = First(G[i]).Rank;
    std::ranges::sort(R);
    for (std::size_t i = 1; i < G.size(); ++i)
        if (R[i] - R[i - 1] != Step)
            return false;
    return true;
}
bool TerminalChows(const Sets& G, bool Pure) {
    if (!Regular(G) || Suits(G) != (Pure ? 1 : 3) ||
        !PairIs(G, [](auto T) { return !Honor(T) && T.Rank == 5; }))
        return false;
    std::map<S, std::pair<int, int>> Counts;
    for (const auto& A : G) {
        if (A.Type == C::Pair)
            continue;
        if (A.Type != C::Chow)
            return false;
        auto& [Low, High] = Counts[First(A).Suit];
        Low += First(A).Rank == 1;
        High += First(A).Rank == 7;
    }
    return Counts.size() == (Pure ? 1u : 2u) && std::ranges::all_of(Counts, [=](auto& X) {
               return X.second.first == (Pure ? 2 : 1) && X.second.second == X.second.first;
           });
}
bool IsOrphans(const Sets& G) {
    return Has(G, C::Special_FourteenCardinalsPure) || Has(G, C::Special_FourteenCardinalsRegular);
}
bool NineGateShape(const Sets& G, int Index) {
    if (!Regular(G) || Suits(G) != 1 || Index < 0)
        return false;
    std::array<int, 10> N{};
    for (const auto& A : G) {
        if (A.Exposure != ExposureType::None && A.Exposure != ExposureType::Win)
            return false;
        for (auto T : A.Tiles) {
            if (Honor(T))
                return false;
            ++N[T.Rank];
        }
        if (A.Exposure == ExposureType::Win)
            --N[A.Tiles[Index].Rank];
    }
    return N == std::array<int, 10>{0, 3, 1, 1, 1, 1, 1, 1, 1, 3};
}
bool LastVisible(const FGameInfo& Info, const FTile& Tile, bool Draw) {
    int Count = 0;
    for (auto& Player : Info.PlayerStates) {
        const auto& River = Player.Discards;
        for (std::size_t i = 0; i < River.Tiles.size(); ++i)
            if (River.TileOrientations[i] != TileOrientation::Taken &&
                IsSameSuitRank(Tile, River.Tiles[i]))
                ++Count;
        for (auto& A : Player.Hand.Exposures)
            if (A.Type != ExposureType::ConcealedKong && A.Type != ExposureType::Flowers)
                for (auto& T : A.Tiles)
                    Count += IsSameSuitRank(Tile, T);
    }
    return Count == (Draw ? 3 : 4);
}

class MCRPattern : public PatternMatcher {
protected:
    const MCRPatternOptions& Rules;
    MCRPattern(WinMatcher& Parent, const MCRPatternOptions& In)
        : PatternMatcher(Parent), Rules(In) {}
    int HiddenPungs(const Sets& G) const {
        return CountSets(G, [&](auto& A) { return Pung(A) && IsCombinationConcealed(A); });
    }
    bool AllowsForm(const Sets& G) const {
        if (Regular(G))
            return true;
        return Pairs(G) && Rules.SevenPairsExtensions.contains(
                               static_cast<P>(GetPatternID() - ToPatternID(P::BigFourWinds)));
    }
    bool Range(const Sets& G, int Lo, int Hi) const {
        return AllowsForm(G) &&
               EveryTile(G, [=](auto T) { return !Honor(T) && T.Rank >= Lo && T.Rank <= Hi; });
    }
    int Seat(int Player) const {
        return GameInfo().CommonData.PlayerSeats[Player] + 1;
    }
    int Round() const {
        return (GameInfo().CommonData.SetIndex - 1) % 4 + 1;
    }
    bool IsWind(int Rank, const Combination& A) const {
        return Wind(First(A)) && First(A).Rank == Rank;
    }
};

#define BEGIN_DEFINE_PATTERN(Name, Points, ...)                                                    \
    class Name final : public MCRPattern {                                                         \
    public:                                                                                        \
        Name(WinMatcher& Parent, const MCRPatternOptions& In) : MCRPattern(Parent, In) {}          \
        int32 GetPatternID() const override {                                                      \
            return ToPatternID(P::Name);                                                           \
        }                                                                                          \
        int32 GetBaseScore(int32) const override {                                                 \
            return Points;                                                                         \
        }                                                                                          \
        std::vector<C> GetTargetCombinations() const override {                                    \
            return {__VA_ARGS__};                                                                  \
        }                                                                                          \
        bool FindPattern([[maybe_unused]] int32 Player, const Sets& G,                             \
                         [[maybe_unused]] int32 Index) const override {
#define END_DEFINE_PATTERN()                                                                       \
    }                                                                                              \
    }                                                                                              \
    ;

BEGIN_DEFINE_PATTERN(BigFourWinds, 88)
return CountPungs(G, Wind) == 4;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(BigThreeDragons, 88)
return CountPungs(G, Dragon) == 3;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllGreen, 88)
return AllowsForm(G) && EveryTile(G, Green);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(NineGates, 88)
return NineGateShape(G, Index);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourKongs, 88)
return Kongs(G) == 4;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SevenShiftedPairs, 88)
return Pairs(G) && Progression(G, 1, 1);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThirteenOrphans, 88)
return IsOrphans(G);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllTerminals, 64)
return AllowsForm(G) && EveryTile(G, Terminal);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LittleFourWinds, 64)
return CountPungs(G, Wind) == 3 && PairIs(G, Wind);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LittleThreeDragons, 64)
return CountPungs(G, Dragon) == 2 && PairIs(G, Dragon);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllHonors, 64)
return AllowsForm(G) && EveryTile(G, Honor);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourConcealedPungs, 64)
return HiddenPungs(G) == 4;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureTerminalChows, 64)
return TerminalChows(G, true);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(QuadrupleChow, 48, C::Chow, C::Chow, C::Chow, C::Chow)
return Progression(G, 1, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourPureShiftedPungs, 48, C::PungKong, C::PungKong, C::PungKong, C::PungKong)
return Progression(G, 1, 1);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourPureShiftedChows, 32, C::Chow, C::Chow, C::Chow, C::Chow)
return Progression(G, 1, 1) || Progression(G, 1, 2);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeKongs, 32)
return Kongs(G) >= 3;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllTerminalsAndHonors, 32)
return AllowsForm(G) && EveryTile(G, Cardinal) && !EveryTile(G, Honor) && !EveryTile(G, Terminal);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SevenPairs, 24)
return Pairs(G);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(GreaterHonorsAndKnittedTiles, 24)
return Has(G, C::HonorsAndKnittedTiles) && std::ranges::count_if(G.front().Tiles, Honor) == 7;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllEvenPungs, 24)
return Regular(G) && EveryTile(G, [](auto T) { return !Honor(T) && T.Rank % 2 == 0; });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FullFlush, 24)
return Suits(G) == 1 && EveryTile(G, [](auto T) { return !Honor(T); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureTripleChow, 24, C::Chow, C::Chow, C::Chow)
return Progression(G, 1, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureShiftedPungs, 24, C::PungKong, C::PungKong, C::PungKong)
return Progression(G, 1, 1);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(UpperTiles, 24)
return Range(G, 7, 9);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MiddleTiles, 24)
return Range(G, 4, 6);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LowerTiles, 24)
return Range(G, 1, 3);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureStraight, 16, C::Chow, C::Chow, C::Chow)
return Progression(G, 1, 3);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeSuitedTerminalChows, 16)
return TerminalChows(G, false);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureShiftedChows, 16, C::Chow, C::Chow, C::Chow)
return Progression(G, 1, 1) || Progression(G, 1, 2);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllFives, 16)
return Regular(G) && std::ranges::all_of(G, [](auto& A) {
           return std::ranges::any_of(A.Tiles, [](auto T) { return !Honor(T) && T.Rank == 5; });
       });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TriplePung, 16, C::PungKong, C::PungKong, C::PungKong)
return Progression(G, 3, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeConcealedPungs, 16)
return HiddenPungs(G) >= 3;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LesserHonorsAndKnittedTiles, 12)
return Has(G, C::HonorsAndKnittedTiles) && std::ranges::count_if(G.front().Tiles, Honor) < 7;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(KnittedStraight, 12)
return Has(G, C::KnittedStraight) ||
       (Has(G, C::HonorsAndKnittedTiles) && std::ranges::count_if(G.front().Tiles, Honor) == 5);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(UpperFour, 12)
return Range(G, 6, 9);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LowerFour, 12)
return Range(G, 1, 4);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(BigThreeWinds, 12)
return CountPungs(G, Wind) >= 3;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedStraight, 8, C::Chow, C::Chow, C::Chow)
return Progression(G, 3, 3);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ReversibleTiles, 8)
return EveryTile(G, Reversible);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedTripleChow, 8, C::Chow, C::Chow, C::Chow)
return Progression(G, 3, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedShiftedPungs, 8, C::PungKong, C::PungKong, C::PungKong)
return Progression(G, 3, 1);
END_DEFINE_PATTERN()

// Chicken Hand and Flower Tiles are settled after comparing all forms.
BEGIN_DEFINE_PATTERN(LastTileDraw, 8)
return IsTsumo() && GetNumRemainingTiles() == 0;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LastTileClaim, 8)
return !IsTsumo() && GetNumRemainingTiles() == 0 && !Transcript().empty() &&
       Transcript().back().Type == E::Discard;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(OutWithReplacementTile, 8)
const auto History = Transcript();
if (!IsTsumo() || History.size() < 2)
    return false;
const auto& Prior = History[History.size() - 2];
return Prior.Type == E::Call && Prior.Player == Player &&
       IsKongCall(static_cast<CallType>(Prior.Data.front()));
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(RobbingTheKong, 8)
return !Transcript().empty() && Transcript().back().Type == E::CallFirstPhase &&
       Transcript().back().Data.front() == static_cast<int32>(CallType::SemiOpenKong);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllPungs, 6)
return Regular(G) && !Has(G, C::Chow);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(HalfFlush, 6)
return Suits(G) == 1 && !EveryTile(G, [](auto T) { return !Honor(T); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedShiftedChows, 6, C::Chow, C::Chow, C::Chow)
return Progression(G, 3, 1);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllTypes, 6)
return Suits(G) == 3 && !EveryTile(G, [](auto T) { return !Wind(T); }) &&
       !EveryTile(G, [](auto T) { return !Dragon(T); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MeldedHand, 6)
return !IsTsumo() && Regular(G) &&
       CountSets(G, [](auto& A) {
           return A.Type != C::Pair && A.Exposure != ExposureType::None &&
                  A.Exposure != ExposureType::Win && A.Exposure != ExposureType::ConcealedKong;
       }) == 4;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoConcealedKongs, Rules.TwoConcealedKongPoints)
return HiddenKongs(G) >= 2 && (Kongs(G) == 2 || Rules.bAddConcealedKongBonuses);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoDragonPungs, 6)
return CountPungs(G, Dragon) >= 2;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(OutsideHand, 4)
return Regular(G) &&
       std::ranges::all_of(G, [](auto& A) { return std::ranges::any_of(A.Tiles, Cardinal); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FullyConcealedHand, 4)
return IsTsumo() && IsHandConcealed(Player);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoMeldedKongs, 4)
return Kongs(G) == 2 && HiddenKongs(G) == 0;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LastTile, 4)
for (auto& A : G)
    if (A.Exposure == ExposureType::Win && Index >= 0)
        return LastVisible(GameInfo(), A.Tiles[Index], IsTsumo());
return false;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(DragonPung, 2, C::PungKong)
return Dragon(First(G.front()));
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PrevalentWind, 2, C::PungKong)
return IsWind(Round(), G.front());
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SeatWind, 2, C::PungKong)
return IsWind(Seat(Player), G.front());
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ConcealedHand, 2)
return !IsTsumo() && IsHandConcealed(Player);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllChows, 2)
return (Regular(G) || (Rules.bKnittedAllChows && Has(G, C::KnittedStraight))) &&
       CountSets(G, Pung) == 0 && !PairIs(G, Honor);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TileHog, 2)
return CountMCRTileHogs(G) > 0;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(DoublePung, 2, C::PungKong, C::PungKong)
return Progression(G, 2, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoConcealedPungs, 2)
return HiddenPungs(G) >= 2;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ConcealedKong, 2)
if (Kongs(G) == 1)
    return HiddenKongs(G) == 1;
if (Kongs(G) == 2)
    return HiddenKongs(G) == 1 && !Rules.MixedKongPoints;
return Rules.bAddConcealedKongBonuses && HiddenKongs(G) % 2 == 1;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllSimples, 2)
return EveryTile(G, [](auto T) { return !Cardinal(T); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PureDoubleChow, 1, C::Chow, C::Chow)
return Progression(G, 1, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedDoubleChow, 1, C::Chow, C::Chow)
return Progression(G, 2, 0);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ShortStraight, 1, C::Chow, C::Chow)
return Progression(G, 1, 3);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoTerminalChows, 1, C::Chow, C::Chow)
return Progression(G, 1, 6);
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PungOfTerminalsOrHonors, 1, C::PungKong)
const auto& A = G.front();
return Terminal(First(A)) || (Wind(First(A)) && !IsWind(Seat(Player), A) && !IsWind(Round(), A));
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MeldedKong, 1)
return Kongs(G) - HiddenKongs(G) == 1 &&
       (Kongs(G) == 1 || (Kongs(G) == 2 && !Rules.MixedKongPoints));
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(OneVoidedSuit, 1)
return Suits(G) == 2;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(NoHonors, 1)
return EveryTile(G, [](auto T) { return !Honor(T); });
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(EdgeWait, 1, C::Chow)
return G.front().Exposure == ExposureType::Win &&
       ((Index == 2 && First(G.front()).Rank == 1) || (Index == 0 && First(G.front()).Rank == 7));
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ClosedWait, 1, C::Chow)
return G.front().Exposure == ExposureType::Win && Index == 1;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SingleWait, 1, C::Pair)
return G.front().Exposure == ExposureType::Win;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SelfDrawn, 1)
return IsTsumo();
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MixedKongs, Rules.MixedKongPoints)
return Rules.MixedKongPoints && Kongs(G) == 2 && HiddenKongs(G) == 1;
END_DEFINE_PATTERN()
#undef BEGIN_DEFINE_PATTERN
#undef END_DEFINE_PATTERN
} // namespace

int32 CountMCRTileHogs(const std::vector<Combination>& Groups) {
    std::map<FTile, int, TileComparatorSuitRank> N;
    for (auto& A : Groups)
        if (A.Type != C::Kong)
            for (auto T : A.Tiles)
                ++N[T];
    return static_cast<int32>(
        std::ranges::count_if(N, [](auto& Item) { return Item.second == 4; }));
}

MCRPatternOptions MCRPatternOptions::China1998() {
    MCRPatternOptions O;
    O.ExcludeFullyConcealedHand = {
        P::SevenPairs, P::SevenShiftedPairs, P::ThirteenOrphans, P::GreaterHonorsAndKnittedTiles,
        P::LesserHonorsAndKnittedTiles, P::NineGates, P::FourConcealedPungs};
    return O;
}
MCRPatternOptions MCRPatternOptions::MIL2025() {
    auto O = China1998();
    O.SevenPairsExtensions = {
        P::AllGreen,   P::AllTerminals, P::AllHonors,  P::AllTerminalsAndHonors,
        P::UpperTiles, P::MiddleTiles,  P::LowerTiles, P::UpperFour,
        P::LowerFour};
    O.MixedKongPoints = 5;
    O.bTerminalsTriplePung = true;
    O.bNineGatesExtraTerminal = true;
    return O;
}
MCRPatternOptions MCRPatternOptions::World() {
    auto O = MIL2025();
    O.MixedKongPoints = 6;
    O.TwoConcealedKongPoints = 8;
    O.ExcludeFullyConcealedHand.clear();
    O.bAddConcealedKongBonuses = true;
    O.bGreenHalfFlush = true;
    O.bTerminalsDoublePung = true;
    O.bNineGatesExtraTerminal = false;
    return O;
}

std::string_view MCRPatternName(int32 Id) {
    const auto I = static_cast<unsigned>(Id - ToPatternID(P::BigFourWinds));
    return I < std::size(Names) ? Names[I] : "Unknown";
}

std::map<int32, std::unique_ptr<PatternMatcher>> CreateMCRPatterns(WinMatcher& Parent,
                                                                   const MCRPatternOptions& Rules) {
    return MakeMany<
        MCRPatternOptions, BigFourWinds, BigThreeDragons, AllGreen, NineGates, FourKongs,
        SevenShiftedPairs, ThirteenOrphans, AllTerminals, LittleFourWinds, LittleThreeDragons,
        AllHonors, FourConcealedPungs, PureTerminalChows, QuadrupleChow, FourPureShiftedPungs,
        FourPureShiftedChows, ThreeKongs, AllTerminalsAndHonors, SevenPairs,
        GreaterHonorsAndKnittedTiles, AllEvenPungs, FullFlush, PureTripleChow, PureShiftedPungs,
        UpperTiles, MiddleTiles, LowerTiles, PureStraight, ThreeSuitedTerminalChows,
        PureShiftedChows, AllFives, TriplePung, ThreeConcealedPungs, LesserHonorsAndKnittedTiles,
        KnittedStraight, UpperFour, LowerFour, BigThreeWinds, MixedStraight, ReversibleTiles,
        MixedTripleChow, MixedShiftedPungs, LastTileDraw, LastTileClaim, OutWithReplacementTile,
        RobbingTheKong, AllPungs, HalfFlush, MixedShiftedChows, AllTypes, MeldedHand,
        TwoConcealedKongs, TwoDragonPungs, OutsideHand, FullyConcealedHand, TwoMeldedKongs,
        LastTile, DragonPung, PrevalentWind, SeatWind, ConcealedHand, AllChows, TileHog, DoublePung,
        TwoConcealedPungs, ConcealedKong, AllSimples, PureDoubleChow, MixedDoubleChow,
        ShortStraight, TwoTerminalChows, PungOfTerminalsOrHonors, MeldedKong, OneVoidedSuit,
        NoHonors, EdgeWait, ClosedWait, SingleWait, SelfDrawn, MixedKongs>(Parent, Rules);
}

std::map<int32, std::vector<int32>> GetMCRPatternRelations(const MCRPatternOptions& O) {
    std::map<int32, std::vector<int32>> R;
    auto Exclude = [&](P Fan, std::initializer_list<P> Others) {
        for (auto X : Others)
            R[ToPatternID(Fan)].push_back(ToPatternID(X));
    };
    Exclude(P::BigFourWinds, {P::BigThreeWinds, P::AllPungs, P::SeatWind, P::PrevalentWind});
    Exclude(P::BigThreeDragons, {P::TwoDragonPungs, P::DragonPung});
    if (!O.bGreenHalfFlush)
        Exclude(P::AllGreen, {P::HalfFlush});
    Exclude(P::NineGates, {P::FullFlush, P::ConcealedHand, P::NoHonors});
    Exclude(P::FourKongs, {P::ThreeKongs, P::AllPungs, P::SingleWait});
    Exclude(P::SevenShiftedPairs,
            {P::FullFlush, P::SevenPairs, P::ConcealedHand, P::SingleWait, P::NoHonors});
    Exclude(P::ThirteenOrphans, {P::AllTypes, P::ConcealedHand});
    for (auto Fan : {P::AllTerminals, P::AllHonors, P::AllTerminalsAndHonors})
        Exclude(Fan, {P::AllPungs, P::OutsideHand, P::PungOfTerminalsOrHonors});
    Exclude(P::AllTerminals, {P::NoHonors});
    if (!O.bTerminalsDoublePung)
        Exclude(P::AllTerminals, {P::DoublePung});
    if (!O.bTerminalsTriplePung)
        Exclude(P::AllTerminals, {P::TriplePung});
    Exclude(P::LittleFourWinds, {P::BigThreeWinds});
    Exclude(P::LittleThreeDragons, {P::TwoDragonPungs, P::DragonPung});
    Exclude(P::FourConcealedPungs, {P::ThreeConcealedPungs, P::TwoConcealedPungs,
                                    P::ConcealedHand, P::AllPungs});
    Exclude(P::ThreeConcealedPungs, {P::TwoConcealedPungs});
    for (auto Fan : {P::PureTerminalChows, P::ThreeSuitedTerminalChows}) {
        Exclude(Fan, {P::AllChows, P::NoHonors, P::PureDoubleChow, P::MixedDoubleChow,
                      P::TwoTerminalChows});
    }
    Exclude(P::PureTerminalChows, {P::FullFlush});
    Exclude(P::QuadrupleChow, {P::TileHog});
    Exclude(P::FourPureShiftedPungs, {P::AllPungs});
    Exclude(P::SevenPairs, {P::ConcealedHand, P::SingleWait});
    for (auto Fan : {P::GreaterHonorsAndKnittedTiles, P::LesserHonorsAndKnittedTiles})
        Exclude(Fan, {P::AllTypes, P::ConcealedHand});
    Exclude(P::AllEvenPungs, {P::AllPungs, P::AllSimples, P::NoHonors});
    Exclude(P::FullFlush, {P::NoHonors});
    Exclude(P::UpperTiles, {P::UpperFour, P::NoHonors});
    Exclude(P::LowerTiles, {P::LowerFour, P::NoHonors});
    Exclude(P::MiddleTiles, {P::AllSimples, P::NoHonors});
    Exclude(P::AllFives, {P::AllSimples, P::NoHonors});
    for (auto Fan : {P::UpperFour, P::LowerFour, P::AllChows, P::AllSimples})
        Exclude(Fan, {P::NoHonors});
    Exclude(P::ReversibleTiles, {P::OneVoidedSuit});
    Exclude(P::LastTileDraw, {P::SelfDrawn});
    Exclude(P::OutWithReplacementTile, {P::SelfDrawn});
    Exclude(P::RobbingTheKong, {P::LastTile});
    Exclude(P::MeldedHand, {P::SingleWait});
    Exclude(P::TwoConcealedKongs, {P::TwoConcealedPungs});
    Exclude(P::TwoDragonPungs, {P::DragonPung});
    Exclude(P::FullyConcealedHand, {P::SelfDrawn});
    for (auto Fan : O.ExcludeFullyConcealedHand)
        Exclude(Fan, {P::FullyConcealedHand});
    return R;
}
