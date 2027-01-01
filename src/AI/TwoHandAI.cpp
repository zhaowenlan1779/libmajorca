#include "AI/MCRStrategy.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace MCRAI::Strategy {
namespace {
using namespace RiichiHand;

struct Remainder {
    int Discard = -1;
    int Away = 8;
    int Live = 0;
    double Fan = 0;
    double Quality = -1000;
};

// Evaluate the second hand after spending the exact tiles in a candidate.
// Form tenpai is only useful if at least one live tile clears the minimum.
Remainder PlanRemainder(WaitProjection& Projection, int P, const FHand& Other, const FHand& First,
                        bool Ron, const Counts& Left, const MCRMahjongOptions& Rules) {
    const auto& Info = Projection.Source.GameInfo.CommonData;
    const int Fixed = ExposureCount(Other);
    auto N = CountTiles(Other.PureHand);
    Remainder Best;
    for (int D = 0; D < 34; ++D) {
        if (!N[D])
            continue;
        --N[D];
        Remainder R{D, Distance(N, Fixed)};
        int Improvements = 0;
        if (R.Away == 0) {
            Projection.Prepare(P, Other.Exposures, D, Ron, &First);
            for (int I = 0; I < 34; ++I) {
                if (!Left[I])
                    continue;
                ++N[I];
                if (Distance(N, Fixed) < 0) {
                    for (bool Draw : {false, true}) {
                        const int Fan = Projection.Score(P, N, I, Draw);
                        if (Fan) {
                            R.Live += Left[I];
                            R.Fan += Fan * Left[I];
                        }
                    }
                }
                --N[I];
            }
            if (R.Live)
                R.Fan /= R.Live;
            else
                R.Away = 1;
        } else if (R.Away <= Best.Away) {
            // Prefer a discard with more live improvements at equal distance.
            // A dead or below-minimum wait is not improved by every draw.
            for (int I = 0; I < 34; ++I) {
                if (!Left[I])
                    continue;
                ++N[I];
                if (Distance(N, Fixed) < R.Away)
                    Improvements += Left[I];
                --N[I];
            }
        }
        const double Plan =
            Plans(N, Other.Exposures, Left, Rules.MinimumPoints, 27 + Info.PlayerSeats[P],
                  27 + (Info.SetIndex - 1) % 4, Rules.Patterns.SevenPairsPoints);
        R.Quality = R.Live ? 12 + std::min(16, R.Live) + .65 * R.Fan
                           : .085 * Plan - 9 * R.Away + .24 * std::min(35, Improvements);
        ++N[D];
        if (R.Quality > Best.Quality)
            Best = R;
    }
    return Best;
}

// Only public information: a first win alone need not mean a good second
// hand. More sets and repeated draw-and-discard turns raise the urgency.
double Pressure(const CommonMahjongPlayer& View, const TwoHandMatcher& Matcher, int P) {
    const int Seats = static_cast<int>(View.GameInfo.PlayerStates.size());
    const double Turns = double(View.GetNumRemainingTiles()) / Seats;
    double Risk = std::clamp((9 - Turns) / 7, 0., 1.);
    for (int I = 0; I < Seats; ++I) {
        if (I == P || !Matcher.Wins(I))
            continue;
        int TurnsSince = 0, Unchanged = 0;
        for (auto It = View.Transcript.rbegin(); It != View.Transcript.rend(); ++It) {
            if (It->Player != I)
                continue;
            if (It->Type == Event::Win)
                break;
            if (It->Type == Event::Discard) {
                Unchanged += TurnsSince < 3 && It->bIsLastPickedTile;
                ++TurnsSince;
            }
        }
        const int Open = ExposureCount(View.GameInfo.PlayerStates[I].Hand);
        Risk = std::max(Risk, .18 + .18 * Open + .045 * std::min(10, TurnsSince) + .12 * Unchanged);
    }
    return std::min(1., Risk);
}

FHand Partition(const FHand& Pool, MCRSelection Mask, bool Selected) {
    FHand Other;
    for (std::size_t I = 0; I < Pool.PureHand.size(); ++I)
        if (bool(Mask.Loose & (1 << I)) == Selected)
            Other.PureHand.push_back(Pool.PureHand[I]);
    for (std::size_t I = 0; I < Pool.Exposures.size(); ++I)
        if (Pool.Exposures[I].Type == ExposureType::Flowers ||
            bool(Mask.Exposed & (1 << I)) == Selected)
            Other.Exposures.push_back(Pool.Exposures[I]);
    return Other;
}

// On someone else's turn a ready hand can already be in the pool. A
// cheap Ron must not break it up just because the tile is hard to replace.
struct SavedHand {
    int Points = 0;
    MCRSelection Used;
};
SavedHand Reserve(WaitProjection& Projection, int P, const FHand& Pool) {
    SavedHand Best;
    int Checked = 0;
    TwoHandMatcher::Search(Pool, {}, false, [&](MCRSelection S) {
        const auto Hand = Partition(Pool, S, true);
        Projection.Prepare(P, Hand.Exposures, -1, false);
        const int Points = Projection.Score(P, CountTiles(Hand.PureHand), -1, true);
        if (Points > Best.Points)
            Best = {Points, S};
        return ++Checked == 32;
    });
    return Best;
}

struct Candidate {
    FTranscriptEvent Call;
    FHand First, Other;
    int Points;
    int Away;
};

// A Chow or Pung can secure the offered tile while retaining the freedom
// to repartition. Opening must still leave a qualifying held hand.
std::optional<FTranscriptEvent> KeepByCalling(WaitProjection& Projection, int P,
                                              const Offers& Calls, const FHand& First) {
    int Best = 0;
    std::optional<FTranscriptEvent> Action;
    for (const auto& [Type, Offered] : Calls) {
        if (Type != CallType::Chow && Type != CallType::Pung)
            continue;
        for (const auto& Choice : Offered.Calls) {
            auto N = CountTiles(First.PureHand);
            const auto& Tiles = Choice.Event.Tiles;
            for (auto T : Tiles)
                --N[Index(T)];
            if (std::ranges::min(N) < 0)
                continue;
            auto Fixed = First.Exposures;
            Fixed.push_back(
                {.Type = Type == CallType::Chow ? ExposureType::Chow : ExposureType::Pung,
                 .Tiles = Tiles,
                 .OriginalTiles = Tiles});
            Projection.Prepare(P, Fixed, -1, true);
            const int Points = Projection.Score(P, N, -1, true);
            if (Points > Best) {
                Best = Points;
                Action = Choice.Event;
            }
        }
    }
    return Action;
}

int AlternativeWaits(WaitProjection& Projection, int P, const FHand& First, const Counts& Left) {
    auto N = CountTiles(First.PureHand);
    --N[Index(First.PureHand.back())]; // the offered tile
    Projection.Prepare(P, First.Exposures, -1, false);
    int Live = 0;
    for (int I = 0; I < 34; ++I) {
        if (!Left[I])
            continue;
        ++N[I];
        if (Distance(N, ExposureCount(First)) < 0 && Projection.Score(P, N, I, false))
            Live += Left[I];
        --N[I];
    }
    return Live;
}

std::optional<FTranscriptEvent> ChooseHand(const CommonMahjongPlayer& View,
                                           const TwoHandMatcher& Matcher, int P, CallType Type,
                                           const Offers& Calls, const Counts& Left,
                                           const MCRMahjongOptions& Rules) {
    const auto& Pool = View.GameInfo.PlayerStates[P].Hand;
    const bool Ron = Type == CallType::Ron;
    std::optional<FTranscriptEvent> Finish;
    int BestTotal = -1;
    std::optional<WaitProjection> Projection;
    std::vector<Candidate> Candidates;
    Matcher.VisitCandidates(P, Type, [&](const FTranscriptEvent& Call) {
        auto Score = Matcher.Evaluate(Call);
        if (!Score || !Matcher.MeetsMinimum(*Score))
            return false;
        if (!Projection)
            Projection.emplace(View, Rules);
        auto Rest = Partition(Pool, {Call.Data[1], Call.Data[2]}, false);
        auto N = CountTiles(Rest.PureHand);
        const int Away = Distance(N, ExposureCount(Rest));
        if (Away < 0) {
            // After Ron the complement has no real winning tile. After
            // Tsumo score both orders with the actual draw in its own hand.
            int Other = 0;
            if (Ron) {
                Projection->Prepare(P, Rest.Exposures, -1, true);
                Other = Projection->Score(P, N, -1, true);
            } else {
                auto Reverse = Call;
                Reverse.Data[1] ^= (1 << Pool.PureHand.size()) - 1;
                for (std::size_t I = 0; I < Pool.Exposures.size(); ++I)
                    if (Pool.Exposures[I].Type != ExposureType::Flowers)
                        Reverse.Data[2] ^= 1 << I;
                if (auto W = Matcher.Evaluate(Reverse); W && Matcher.MeetsMinimum(*W)) {
                    Other = W->BaseScore;
                    if (Other + 2 * Score->BaseScore > BestTotal) {
                        BestTotal = Other + 2 * Score->BaseScore;
                        Finish = Reverse;
                    }
                }
            }
            if (Other && Score->BaseScore + 2 * Other > BestTotal) {
                BestTotal = Score->BaseScore + 2 * Other;
                Finish = Call;
            }
        }
        Candidates.push_back(
            {Call, Matcher.Select(Call)->Hand, std::move(Rest), Score->BaseScore, Away});
        return Candidates.size() >= 64;
    });
    if (Finish || Candidates.empty())
        return Finish;

    // Spend the detailed wait checks on promising splits. The player's
    // legal Ron search and scoring remain exhaustive and independent.
    auto Estimate = [](const Candidate& C) { return C.Points - 12 * std::max(0, C.Away); };
    std::ranges::stable_sort(Candidates, std::greater{}, Estimate);
    const double Urgency = Pressure(View, Matcher, P);
    const Candidate* Preferred = &Candidates.front();
    Remainder Rest;
    int LastTileRisks = 0;
    double Best = std::numeric_limits<double>::lowest();
    for (std::size_t I = 0; I < std::min<std::size_t>(6, Candidates.size()); ++I) {
        const auto& C = Candidates[I];
        auto Plan = PlanRemainder(*Projection, P, C.Other, C.First, Ron, Left, Rules);
        // Revealing three public copies can enable Last Tile for another
        // player. Ignore tiles whose remaining copy is in our other hand.
        int Risks = 0;
        auto Reveal = CountTiles(C.First.PureHand);
        if (Ron)
            --Reveal[Index(C.First.PureHand.back())];
        for (int J = 0; J < 34; ++J)
            if (Reveal[J] && Left[J] && Matcher.VisibleCopies(TileAt(J)) + Reveal[J] == 3)
                ++Risks;
        const double Value =
            C.Points + 2 * (1 - .85 * Urgency) * Plan.Quality - (1 - Urgency) * Risks;
        if (Value > Best) {
            Best = Value;
            Preferred = &C;
            Rest = Plan;
            LastTileRisks = Risks;
        }
    }
    const auto& C = *Preferred;
    if (Urgency >= .8 || Rest.Discard < 0 || (Rest.Live && C.Points <= Rest.Fan + 5))
        return C.Call;

    // Keep a repeatable win private while developing the other hand,
    // especially if the saved hand is the more valuable of the two.
    const double Premium =
        std::clamp((C.Points - std::max(Rest.Fan, Rules.MinimumPoints + 5.)) / 40., 0., .45);
    const double Patience =
        (Rest.Live ? .24 : .42 + .07 * std::min(3, Rest.Away)) + Premium + .05 * LastTileRisks;
    if (Ron) {
        const int HeldValue = Urgency < .65 ? Reserve(*Projection, P, Pool).Points : 0;
        if (HeldValue && ((!Rest.Live && Rest.Away >= 2 && C.Points < HeldValue + 6) ||
                          HeldValue > C.Points + 10))
            return FTranscriptEvent{.Type = Event::Pass, .Player = P};
        if (Urgency < Patience)
            if (auto Meld = KeepByCalling(*Projection, P, Calls, C.First))
                return Meld;
        if (Urgency < .25 && !Rest.Live && Rest.Away >= 2 &&
            AlternativeWaits(*Projection, P, C.First, Left) >= 5)
            return FTranscriptEvent{.Type = Event::Pass, .Player = P};
        return C.Call;
    }
    if (Urgency >= Patience)
        return C.Call;
    Projection->Prepare(P, C.First.Exposures, -1, false);
    const int Saved = Projection->Score(P, CountTiles(C.First.PureHand), -1, true);
    if (!Saved || Saved + 4 < C.Points)
        return C.Call;
    for (const auto& [Kind, Offered] : Calls)
        if (Kind == CallType::Flower)
            return Offered.Calls.front().Event;
    for (const auto& D : View.GetValidDiscards(P))
        if (Index(D.Event.Tiles.front()) == Rest.Discard)
            return D.Event;
    return C.Call;
}

// Keep suited blocks together by trying each suit as the start of the
// first hand. Estimate the combined distance after each possible discard.
// Each shanten calculation sees at most fourteen effective tiles.
Counts SplitCosts(const Counts& Held, const FHand& Pool, const Counts& Left,
                  const MCRMahjongOptions& Rules, int Seat, int Round) {
    Counts Best;
    Best.fill(1000);
    const int Fixed = ExposureCount(Pool);
    for (int First : {0, 9, 18}) {
        const int Open[] = {Fixed / 2, Fixed - Fixed / 2};
        Sets Groups[2];
        for (const auto& A : Pool.Exposures) {
            if (A.Type == ExposureType::Flowers)
                continue;
            const int Suit = Index(A.Tiles.front()) / 9;
            int Row = Suit == First / 9 ? 0 : 1;
            if (static_cast<int>(Groups[Row].size()) == Open[Row])
                Row = 1 - Row;
            Groups[Row].push_back(A);
        }
        Counts Rows[2]{};
        int Room = 14 - 3 * Open[0];
        for (int I = 0; I < 34; ++I) {
            const int J = I < 27 ? (First + I) % 27 : I;
            Rows[0][J] = std::min(Room, Held[J]);
            Room -= Rows[0][J];
            Rows[1][J] = Held[J] - Rows[0][J];
        }
        auto Cost = [&](int Row) {
            const auto Plan = Plans(Rows[Row], Groups[Row], Left, Rules.MinimumPoints, Seat, Round,
                                    Rules.Patterns.SevenPairsPoints);
            return 10 * Distance(Rows[Row], Open[Row]) - static_cast<int>(Plan * .095);
        };
        for (int Row : {0, 1}) {
            const int Other = Cost(1 - Row);
            for (int I = 0; I < 34; ++I) {
                if (!Rows[Row][I])
                    continue;
                --Rows[Row][I];
                Best[I] = std::min(Best[I], Other + Cost(Row));
                ++Rows[Row][I];
            }
        }
    }
    return Best;
}
} // namespace

FTranscriptEvent ChooseFromPool(const CommonMahjongPlayer& View, const TwoHandMatcher& Matcher,
                                int P, MahjongFrontend::Command Cmd, const Offers& Calls,
                                const Counts& Held, const Counts& Left,
                                const MCRMahjongOptions& Rules) {
    using Command = MahjongFrontend::Command;
    const auto& Hand = View.GameInfo.PlayerStates[P].Hand;
    const int Seat = 27 + View.GameInfo.CommonData.PlayerSeats[P];
    const int Round = 27 + (View.GameInfo.CommonData.SetIndex - 1) % 4;
    for (const auto& [Type, Allowed] : Calls) {
        if (Type == CallType::Flower)
            return Allowed.Calls.front().Event;
        if (IsWinDeclaration(Type)) {
            if (auto Action = ChooseHand(View, Matcher, P, Type, Calls, Left, Rules))
                return *Action;
        }
    }
    // Chow/Pung requires a discard before the next win opportunity.
    // Keep the qualifying selection intact, including the called set.
    if (Cmd == Command::ReadyForDiscard && !View.Transcript.empty() &&
        View.Transcript.back().Type == Event::Call) {
        WaitProjection Projection(View, Rules);
        const auto Saved = Reserve(Projection, P, Hand);
        if (Saved.Points) {
            auto First = Partition(Hand, Saved.Used, true);
            const auto Rest = PlanRemainder(Projection, P, Partition(Hand, Saved.Used, false),
                                            First, false, Left, Rules);
            for (const auto& D : View.GetValidDiscards(P))
                if (Index(D.Event.Tiles.front()) == Rest.Discard)
                    return D.Event;
        }
    }
    for (const auto& [Type, Allowed] : Calls) {
        if (IsKongCall(Type))
            return Allowed.Calls.front().Event;
        if (Type == CallType::Pung && ExposureCount(Hand) < 4) {
            const int I = Index(Allowed.Calls.front().Event.Tiles.front());
            if (I >= 31 || I == Seat || I == Round)
                return Allowed.Calls.front().Event;
        }
    }
    if (Cmd == Command::ReadyForCall)
        return FTranscriptEvent{.Type = Event::Pass, .Player = P};
    auto Discards = View.GetValidDiscards(P);
    const auto Cost = SplitCosts(Held, Hand, Left, Rules, Seat, Round);
    auto Value = [&](const ValidDiscard& D) {
        int I = Index(D.Event.Tiles.front());
        if (I < 0)
            return -100;
        int V = -Cost[I] + 12 * (Held[I] - 1) + Left[I];
        if (I >= 27)
            return V + 3 * (I >= 31 || I == Seat || I == Round);
        for (int J : {-2, -1, 1, 2})
            if (I + J >= 0 && (I + J) / 9 == I / 9 && Held[I + J])
                V += std::abs(J) == 1 ? 6 : 4;
        for (int Suit = 0; Suit < 3; ++Suit)
            if (I / 9 != Suit && Held[9 * Suit + I % 9])
                V += 2;
        return V;
    };
    return std::ranges::min_element(Discards, {}, Value)->Event;
}
} // namespace MCRAI::Strategy
