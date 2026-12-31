#include <algorithm>
#include <array>
#include <bit>
#include "Core/WinMatcher/Patterns/ZungJungPatterns.h"

namespace ZungJung {
namespace {
using C = CombinationType;
using P = Pattern;

struct Entry {
    std::string_view Name;
    int32 Points;
};
constexpr Entry Patterns[] = {
    {"Chicken Hand", 1},
    {"All Sequences", 5},
    {"Concealed Hand", 5},
    {"All Simples", 5},
    {"Half Flush", 40},
    {"Full Flush", 80},
    {"Nine Gates", 480},
    {"Value Honor", 10},
    {"Small Three Dragons", 40},
    {"Big Three Dragons", 130},
    {"Small Three Winds", 30},
    {"Big Three Winds", 120},
    {"Small Four Winds", 320},
    {"Big Four Winds", 400},
    {"All Honors", 320},
    {"All Triplets", 30},
    {"Two Concealed Triplets", 5},
    {"Three Concealed Triplets", 30},
    {"Four Concealed Triplets", 125},
    {"One Kong", 5},
    {"Two Kongs", 20},
    {"Three Kongs", 120},
    {"Four Kongs", 480},
    {"Two Identical Sequences", 10},
    {"Two Pairs of Identical Sequences", 60},
    {"Three Identical Sequences", 120},
    {"Four Identical Sequences", 480},
    {"Three Similar Sequences", 35},
    {"Small Three Similar Triplets", 30},
    {"Three Similar Triplets", 120},
    {"Nine-Tile Straight", 40},
    {"Three Consecutive Triplets", 100},
    {"Four Consecutive Triplets", 200},
    {"Half Outside Hand", 40},
    {"Full Outside Hand", 50},
    {"All Terminals and Honors", 100},
    {"All Terminals", 400},
    {"Final Draw", 10},
    {"Final Discard", 10},
    {"Win on Kong", 10},
    {"Robbing a Kong", 10},
    {"Blessing of Heaven", 155},
    {"Blessing of Earth", 155},
    {"Thirteen Orphans", 160},
    {"Seven Pairs", 30},
};
static_assert(std::size(Patterns) == static_cast<int32>(P::Count));

struct Scorecard {
    WinningCombination Win;
    void Add(P Pattern) {
        const auto Id = static_cast<int32>(Pattern);
        Win.Patterns.push_back({.PatternId = Id, .BaseScore = Patterns[Id].Points});
        Win.BaseScore += Patterns[Id].Points;
    }

    WinningCombination Finish() {
        if (Win.Patterns.empty())
            Add(P::Chicken);
        const auto Best =
            std::max_element(Win.Patterns.begin(), Win.Patterns.end(),
                             [](auto A, auto B) { return A.BaseScore < B.BaseScore; });
        if (Best->BaseScore >= 320) {
            // A listed limit stands alone, even when it exceeds the ordinary cap.
            Win.BaseScore = Best->BaseScore;
            Win.Patterns = {*Best};
        } else {
            Win.BaseScore = std::min(Win.BaseScore, 320);
        }
        return std::move(Win);
    }
};

// Index ranks directly from 1. The three suit bits also let us test for
// the same chow, triplet or pair across all three suits.
struct Shape {
    unsigned Suits = 0;
    bool Honors = false, Terminals = false, Simples = false;
    bool Closed = true, Outside = true;
    int Sequences = 0, Triplets = 0, Concealed = 0, Kongs = 0;
    int Dragons = 0, Winds = 0, ValueHonors = 0;
    bool DragonPair = false, WindPair = false;
    int Chows[3][10]{};
    unsigned ChowSuits[10]{}, TripletSuits[10]{}, PairSuits[10]{};
    std::array<int, 10> Ranks{};
    int WinningRank = 0;

    Shape(const CombinationSearchResult& Hand, const WinContext& Context) {
        for (const auto& Set : Hand.Combinations) {
            const auto First = Set.Tiles.front();
            const int Suit = static_cast<int>(First.Suit);
            const unsigned Bit = 1u << Suit;
            const int Rank = First.Rank;
            const bool Honor = First.Suit == TileSuit::Symbols;
            const bool Won = Set.Exposure == ExposureType::Win;
            const bool Hidden =
                Set.Exposure == ExposureType::None || Set.Exposure == ExposureType::ConcealedKong;
            Closed &= Hidden || Won;
            if (Won)
                WinningRank = Set.Tiles.at(Hand.LastTileIndexInCombination).Rank;

            bool HasOutside = false;
            for (auto T : Set.Tiles) {
                if (Honor) {
                    Honors = HasOutside = true;
                } else {
                    Suits |= Bit;
                    ++Ranks[T.Rank];
                    if (T.Rank == 1 || T.Rank == 9)
                        Terminals = HasOutside = true;
                    else
                        Simples = true;
                }
            }
            Outside &= HasOutside;
            if (Set.Type == C::Chow) {
                ++Sequences;
                ++Chows[Suit][Rank];
                ChowSuits[Rank] |= Bit;
            } else if (Set.Type == C::Pair) {
                if (!Honor)
                    PairSuits[Rank] |= Bit;
                else if (Rank <= 4)
                    WindPair = true;
                else
                    DragonPair = true;
            } else if (Set.Type == C::Pung || Set.Type == C::Kong) {
                ++Triplets;
                Kongs += Set.Type == C::Kong;
                Concealed += Hidden || (Won && Context.Tsumo);
                if (!Honor) {
                    TripletSuits[Rank] |= Bit;
                } else if (Rank <= 4) {
                    ++Winds;
                    ValueHonors += Rank == Context.Seat + 1;
                } else {
                    ++Dragons;
                    ++ValueHonors;
                }
            }
        }
    }

    void ScoreTiles(Scorecard& S, const WinContext& Context) const {
        if (!Terminals && !Honors)
            S.Add(P::AllSimples);
        if (!Suits)
            S.Add(P::AllHonors);
        if (std::has_single_bit(Suits)) {
            S.Add(Honors ? P::HalfFlush : P::FullFlush);
            if (Closed && !Honors && !Kongs && WinningRank && !(Context.Opening && Context.Tsumo)) {
                auto Before = Ranks;
                --Before[WinningRank];
                if (Before == std::array{0, 3, 1, 1, 1, 1, 1, 1, 1, 3})
                    S.Add(P::NineGates);
            }
        }
        if (!Simples)
            S.Add(Honors ? P::TerminalsAndHonors : P::AllTerminals);
        else if (Outside)
            S.Add(Honors ? P::HalfOutside : P::FullOutside);
    }

    void ScoreHonors(Scorecard& S) const {
        for (int i = 0; i < ValueHonors; ++i)
            S.Add(P::ValueHonor);
        if (Dragons == 3)
            S.Add(P::BigThreeDragons);
        else if (Dragons == 2 && DragonPair)
            S.Add(P::SmallThreeDragons);
        if (Winds == 4)
            S.Add(P::BigFourWinds);
        else if (Winds == 3)
            S.Add(WindPair ? P::SmallFourWinds : P::BigThreeWinds);
        else if (Winds == 2 && WindPair)
            S.Add(P::SmallThreeWinds);
    }

    void ScoreSets(Scorecard& S) const {
        if (Closed)
            S.Add(P::Concealed);
        if (Sequences == 4)
            S.Add(P::AllSequences);
        if (Triplets == 4)
            S.Add(P::AllTriplets);
        if (Concealed >= 2)
            S.Add(std::array{P::TwoConcealed, P::ThreeConcealed, P::FourConcealed}[Concealed - 2]);
        if (Kongs)
            S.Add(std::array{P::OneKong, P::TwoKongs, P::ThreeKongs, P::FourKongs}[Kongs - 1]);

        int Matches = 0, Most = 0, Longest = 0;
        for (int Suit = 0; Suit < 3; ++Suit) {
            const auto& Row = Chows[Suit];
            if (Row[1] && Row[4] && Row[7])
                S.Add(P::Straight);
            int Run = 0;
            for (int Rank = 1; Rank <= 9; ++Rank) {
                Matches += Row[Rank] == 2;
                Most = std::max(Most, Row[Rank]);
                Run = (TripletSuits[Rank] & (1u << Suit)) ? Run + 1 : 0;
                Longest = std::max(Longest, Run);
            }
        }
        if (Most >= 3)
            S.Add(Most == 4 ? P::FourIdenticalSequences : P::ThreeIdenticalSequences);
        else if (Matches)
            S.Add(Matches == 2 ? P::TwoPairsOfSequences : P::IdenticalSequences);
        if (Longest >= 3)
            S.Add(Longest == 4 ? P::FourConsecutive : P::ThreeConsecutive);
        for (int Rank = 1; Rank <= 9; ++Rank) {
            if (std::popcount(ChowSuits[Rank]) == 3)
                S.Add(P::SimilarSequences);
            if (std::popcount(TripletSuits[Rank]) == 3)
                S.Add(P::SimilarTriplets);
            else if (std::popcount(TripletSuits[Rank] | PairSuits[Rank]) == 3)
                S.Add(P::SmallSimilarTriplets);
        }
    }
};
} // namespace

std::string_view PatternName(int32 Id) {
    return Patterns[Id].Name;
}

WinningCombination Score(const CombinationSearchResult& Hand, const WinContext& Context) {
    Scorecard S;
    const auto Type = Hand.Combinations.front().Type;
    if (Type == C::Special_FourteenCardinalsPure || Type == C::Special_FourteenCardinalsRegular) {
        S.Add(P::ThirteenOrphans);
    } else {
        const Shape Tiles(Hand, Context);
        Tiles.ScoreTiles(S, Context);
        if (Hand.Combinations.size() == 7) {
            S.Add(P::SevenPairs);
        } else {
            Tiles.ScoreSets(S);
            Tiles.ScoreHonors(S);
        }
    }
    if (Context.Last)
        S.Add(Context.Tsumo ? P::FinalDraw : P::FinalDiscard);
    if (Context.KongDraw)
        S.Add(P::KongDraw);
    if (Context.RobbingKong)
        S.Add(P::RobbingKong);
    if (Context.Opening)
        S.Add(Context.Tsumo ? P::Heaven : P::Earth);
    return S.Finish();
}
} // namespace ZungJung
