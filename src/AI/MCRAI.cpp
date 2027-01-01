#include "AI/MCRAI.h"

#include <algorithm>
#include <bit>
#include "Core/WinMatcher/MCRWinMatcher.h"
#include "Core/WinMatcher/RiichiShanten.h"

namespace MCRAI {
namespace {
using namespace RiichiHand;
using Event = TranscriptEventType;
using Sets = std::vector<FExposure>;

// The six ways to assign 147, 258 and 369 to the suits.
constexpr auto Knitted = [] {
    std::array<unsigned, 6> Masks{};
    std::array Suits{0, 9, 18};
    int I = 0;
    do {
        for (int Rank = 0; Rank < 9; ++Rank)
            Masks[I] |= 1u << (Suits[Rank % 3] + Rank);
        ++I;
    } while (std::next_permutation(Suits.begin(), Suits.end()));
    return Masks;
}();

int Distance(const Counts& Hand, int Fixed) {
    int Best = Shanten(Hand, Fixed);
    if (Fixed > 1 || Best < 0)
        return Best;
    unsigned Numbers = 0;
    int Honors = 0, Pairs = 0;
    for (int I = 0; I < 34; ++I) {
        if (!Hand[I])
            continue;
        if (I < 27)
            Numbers |= 1u << I;
        else
            ++Honors;
        Pairs += Hand[I] / 2;
    }
    if (!Fixed)
        Best = std::min(Best, 6 - Pairs); // A quad can supply two pairs.
    for (const auto Mask : Knitted) {
        const int Have = std::popcount(Mask & Numbers);
        if (!Fixed)
            Best = std::min(Best, 13 - Have - Honors);
        // Reserve each matching tile once. The other five tiles must
        // still supply a meld and pair, or just a pair after one exposure.
        const int Missing = 9 - Have;
        if (Missing - 1 >= Best)
            continue;
        auto Rest = Hand;
        for (auto Used = Mask & Numbers; Used; Used &= Used - 1)
            --Rest[std::countr_zero(Used)];
        Best = std::min(Best, Missing + Shanten(Rest, Fixed + 3));
    }
    return Best;
}

Counts Remaining(const FGameInfo& Info, const Counts& Held) {
    Counts Left;
    for (int I = 0; I < 34; ++I)
        Left[I] = 4 - Held[I];
    auto See = [&](FTile T) {
        if (int I = Index(T); I >= 0)
            Left[I] = std::max(0, Left[I] - 1);
    };
    for (const auto& State : Info.PlayerStates) {
        const auto& River = State.Discards;
        for (std::size_t I = 0; I < River.Tiles.size(); ++I)
            if (River.TileOrientations[I] != TileOrientation::Taken)
                See(River.Tiles[I]);
        for (const auto& A : State.Hand.Exposures)
            for (auto T : A.Tiles)
                See(T);
    }
    return Left;
}

struct ChowPlan {
    std::array<int, 3> Starts;
    int Fan;
};

const auto& ChowPlans() {
    static const auto Plans = [] {
        std::vector<ChowPlan> Out;
        for (int R = 0; R < 7; ++R)
            Out.push_back({{R, R + 9, R + 18}, 8}); // Mixed Triple Chow
        std::array Suits{0, 9, 18};
        do {
            const auto [A, B, C] = Suits;
            Out.push_back({{A, B + 3, C + 6}, 8}); // Mixed Straight
            for (int R = 0; R < 5; ++R)
                Out.push_back({{A + R, B + R + 1, C + R + 2}, 6});
        } while (std::next_permutation(Suits.begin(), Suits.end()));
        for (int S : Suits)
            for (int Step : {1, 2, 3}) // Pure Shifted Chows and Pure Straight
                for (int R = S; R + 2 * Step <= S + 6; ++R)
                    Out.push_back({{R, R + Step, R + 2 * Step}, 16});
        return Out;
    }();
    return Plans;
}

int Family(int I) {
    return I < 31 ? I / 9 : 4; // Three suits, winds, dragons
}

// All Types needs exactly one group in each family, including the pair.
// Try all five pair placements. A fixed meld already consumes its family.
int AllTypesNeed(const Counts& Hand, const Counts& Left, const int Fixed[5]) {
    int Pair[5], Meld[5];
    for (int F = 0; F < 5; ++F) {
        if (Fixed[F] > 1)
            return 14;
        Pair[F] = 14;
        Meld[F] = Fixed[F] ? 0 : 14;
    }
    for (int I = 0; I < 34; ++I) {
        const int F = Family(I);
        if (Fixed[F])
            continue;
        if (Hand[I] + Left[I] >= 2)
            Pair[F] = std::min(Pair[F], std::max(0, 2 - Hand[I]));
        if (Hand[I] + Left[I] >= 3)
            Meld[F] = std::min(Meld[F], std::max(0, 3 - Hand[I]));
        if (I < 27 && I % 9 < 7) {
            int Need = 0;
            for (int J = I; J <= I + 2; ++J)
                if (!Hand[J])
                    Need += Left[J] ? 1 : 14;
            Meld[F] = std::min(Meld[F], Need);
        }
    }
    int Best = 14;
    for (int Head = 0; Head < 5; ++Head) {
        int Need = 0;
        for (int F = 0; F < 5; ++F)
            Need += F == Head ? Pair[F] : Meld[F];
        Best = std::min(Best, Need);
    }
    return Best;
}

// Compare alternative routes rather than adding mutually exclusive fan.
// Need counts missing tiles in the target groups, not ordinary shanten.
double Plans(const Counts& Hand, const Sets& Fixed, const Counts& Left, int Minimum, int Seat,
             int Round) {
    int Locked[5]{}, Suits[5]{};
    unsigned Chows = 0;
    int Formed = 0, Pairs = 0, Trips = 0, HonorPoints = 0, LoneHonors = 0;
    bool Closed = true, AllChows = true;
    auto Honor = [&](int I) {
        if (I < 27)
            return 0;
        if (I >= 31)
            return 2;
        return std::max(1, 2 * ((I == Seat) + (I == Round)));
    };
    for (const auto& Set : Fixed) {
        if (Set.Type == ExposureType::Flowers)
            continue;
        const int I = Index(Set.Tiles.front());
        ++Formed;
        ++Locked[Family(I)];
        Suits[Family(I)] += 3;
        Closed &= Set.Type == ExposureType::ConcealedKong;
        if (Set.Type == ExposureType::Chow)
            Chows |= 1u << I;
        else {
            AllChows = false;
            ++Trips;
            HonorPoints += Honor(I);
        }
    }
    int LivePairs = 0;
    for (int I = 0; I < 34; ++I) {
        Suits[Family(I)] += Hand[I];
        Pairs += Hand[I] / 2;
        LivePairs += Hand[I] == 2 && Left[I];
        LoneHonors += I >= 27 && Hand[I] == 1;
        if (Hand[I] >= 3) {
            ++Trips;
            HonorPoints += Honor(I);
        }
    }

    double Best = 0, Next = 0;
    auto Route = [&](int Need, int Fan, int Extra = 0) {
        constexpr std::array Credit{100, 81, 60, 39, 22, 10, 3};
        if (Need >= static_cast<int>(Credit.size()))
            return;
        const int Points = Fan + HonorPoints + (Closed ? 2 : 0) + Extra;
        double Score = Credit[std::max(0, Need)] * (1 + .025 * std::min(16, Fan - 8));
        if (Points < Minimum)
            Score *= std::max(.25, 1 - .19 * (Minimum - Points));
        if (Score > Best)
            std::swap(Score, Best);
        Next = std::max(Next, Score);
    };
    for (const auto& [Starts, Fan] : ChowPlans()) {
        int Need = 0, Matched = 0;
        // Overlapping same-suit chows need separate physical copies.
        auto Rest = Hand;
        for (int Start : Starts) {
            if (Chows & (1u << Start)) {
                ++Matched;
                continue;
            }
            for (int I = Start; I < Start + 3; ++I) {
                if (--Rest[I] < 0)
                    Need += -Rest[I] <= Left[I] ? 1 : 7;
            }
        }
        if (Formed - Matched <= 1)
            Route(Need, Fan, AllChows ? 2 : 0);
    }
    // For a whole-hand target one tile is always missing after a discard.
    Route(AllTypesNeed(Hand, Left, Locked) - 1, 6);
    for (int S = 0; S < 3; ++S) {
        if (Locked[S] + Locked[3] + Locked[4] != Formed)
            continue;
        if (Locked[S] == Formed)
            Route(13 - Suits[S], 24);
        if (Suits[3] + Suits[4])
            Route(13 - Suits[S] - Suits[3] - Suits[4] + LoneHonors, 6);
    }
    if (!Formed)
        Route(7 - Pairs, 24);
    if (!Chows)
        Route(13 - 3 * Trips - 2 * LivePairs, 6);
    return Best + .18 * Next + 6 * HonorPoints;
}

// Score hypothetical ordinary wins on a separate view. In particular, never
// inherit a kong draw, a robbed kong or the current player's last-tile bonus.
struct WaitProjection : MahjongGameView {
    const MahjongGameView& Source;
    MCRWinMatcher Matcher;
    WaitProjection(const MahjongGameView& View, const MCRMahjongOptions& Rules)
        : Source(View), Matcher(*this, Rules) {
        Transcript.resize(1);
    }
    const std::vector<FTile>& AllTiles() const override {
        return Source.AllTiles();
    }
    const std::vector<FTile>& WallTiles() const override {
        return Source.WallTiles();
    }

    // The current discard will move into the claimed set. Count it once.
    void Prepare(int P, const Sets& Fixed, int Discard, bool Claim) {
        GameInfo = Source.GameInfo;
        GameInfo.PlayerStates[P].Hand.Exposures = Fixed;
        if (Claim) {
            auto& River = GameInfo.PlayerStates[Source.Transcript.back().Player].Discards;
            if (!River.TileOrientations.empty())
                River.TileOrientations.back() = TileOrientation::Taken;
        }
        auto& River = GameInfo.PlayerStates[P].Discards;
        if (Discard >= 0) {
            River.Tiles.push_back(TileAt(Discard));
            River.TileOrientations.push_back(TileOrientation::Normal);
        }
    }

    int Score(int P, const Counts& Complete, int Wait, bool Draw) {
        FHand Hand;
        Hand.Exposures = GameInfo.PlayerStates[P].Hand.Exposures;
        for (int I = 0; I < 34; ++I)
            Hand.PureHand.insert(Hand.PureHand.end(), Complete[I], TileAt(I));
        auto& River = GameInfo.PlayerStates[(P + 3) % 4].Discards;
        if (!Draw) {
            River.Tiles.push_back(TileAt(Wait));
            River.TileOrientations.push_back(TileOrientation::Normal);
        }
        Transcript.front().Type = Draw ? Event::Pick : Event::Discard;
        const auto Win = Matcher.ScoreWin(P, Hand, TileAt(Wait));
        if (!Draw) {
            River.Tiles.pop_back();
            River.TileOrientations.pop_back();
        }
        return Win ? Win->BaseScore : 0;
    }
};

// MCR has no furiten. A recently passed discard is evidence, never a guarantee.
// Look for exposed flushes, missing chows, and opponents down to a pair.
double Risk(int I, int P, const MahjongGameView& View, const Counts& Left) {
    double Total = 0;
    for (int Other = 0; Other < 4; ++Other) {
        const auto& Player = View.GameInfo.PlayerStates[Other];
        if (Other == P || Player.bDisqualified)
            continue;
        const auto& Hand = Player.Hand;
        const int Sets = ExposureCount(Hand);
        if (Sets == 4 && !Left[I])
            continue;
        double Danger = Left[I] ? 1 + .22 * Left[I] : .35;
        if (I >= 27 || Sets == 4)
            Danger = Left[I] ? .55 * Left[I] : 0;
        else if (I % 9 == 0 || I % 9 == 8)
            Danger *= .65;
        unsigned Suits = 0, Runs = 0;
        for (const auto& A : Hand.Exposures) {
            if (A.Type == ExposureType::Flowers)
                continue;
            const int J = Index(A.Tiles.front());
            if (J < 0 || J >= 27)
                continue;
            Suits |= 1u << (J / 9);
            if (A.Type == ExposureType::Chow)
                Runs |= 1u << J;
        }
        if (Sets >= 2 && std::has_single_bit(Suits))
            Danger *= (I >= 27 || Suits == (1u << (I / 9))) ? 1.7 : .75;
        if (I < 27 && Sets < 4 && std::popcount(Runs) >= 2) {
            for (const auto& Plan : ChowPlans()) {
                int Matched = 0;
                bool Needed = false;
                for (int J : Plan.Starts) {
                    if (Runs & (1u << J))
                        ++Matched;
                    else if (J <= I && I <= J + 2)
                        Needed = true;
                }
                if (Matched == 2 && Needed) {
                    Danger *= 1.8;
                    break;
                }
            }
        }
        Total += Danger * (1 + Sets * Sets);
    }
    int Age = 0;
    for (auto It = View.Transcript.rbegin(); It != View.Transcript.rend() && Age < 8; ++It) {
        if (It->Type != Event::Discard)
            continue;
        if (Index(It->Tiles.front()) == I)
            return Total * (.16 + .1 * Age);
        ++Age;
    }
    return Total;
}
} // namespace

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer& View, int32 P,
                                       MahjongFrontend::Command Cmd, const MCRMahjongOptions& Rules,
                                       const Weights& W) {
    using Command = MahjongFrontend::Command;
    if (Cmd == Command::ReadyForPatterns) {
        const auto& Matcher = static_cast<const MCRWinMatcher&>(View.GetWinMatcher());
        return FTranscriptEvent{.Type = Event::DeclarePatterns, .Player = P,
                                .Data = Matcher.BestDeclaration()};
    }
    if (Cmd == Command::ReadyForGameEnd)
        return FTranscriptEvent{.Type = Event::GameEndOk, .Player = P};
    if (Cmd != Command::ReadyForDiscard && Cmd != Command::ReadyForCall)
        return {};
    const auto Calls = View.GetAllowedCalls();
    for (const auto& [Type, Allowed] : Calls) {
        if (Type == CallType::Flower ||
            (IsWinDeclaration(Type) && View.GetWinMatcher().ScoreWin(P)))
            return Allowed.Calls.front().Event;
    }
    const auto& Info = View.GameInfo;
    const auto& Hand = Info.PlayerStates[P].Hand;
    const auto Held = CountTiles(Hand.PureHand);
    const auto Left = Remaining(Info, Held);
    const int Seat = 27 + Info.CommonData.PlayerSeats[P];
    const int Round = 27 + (Info.CommonData.SetIndex - 1) % 4;
    const int Wall = View.GetNumRemainingTiles();
    std::optional<WaitProjection> Projection;
    std::array<std::optional<double>, 34> Risks{};
    double Best = std::numeric_limits<double>::lowest();
    FTranscriptEvent Action{.Type = Event::Pass, .Player = P};

    auto Consider = [&](const FTranscriptEvent& E, Counts N, const Sets& Fixed, int Discard,
                        double Bonus) {
        const int Formed = std::ranges::count_if(
            Fixed, [](const auto& A) { return A.Type != ExposureType::Flowers; });
        const int Away = Distance(N, Formed);
        const double Plan = Plans(N, Fixed, Left, Rules.MinimumPoints, Seat, Round);
        double Value = -110 * Away + Bonus + W.Plans * Plan;
        const bool Open = std::ranges::any_of(Fixed, [](const auto& A) {
            return A.Type != ExposureType::Flowers && A.Type != ExposureType::ConcealedKong;
        });
        if (Open && Rules.MinimumPoints && Away > 0)
            Value -=
                W.OpeningCost * std::min(1., Rules.MinimumPoints / 8.) * std::max(0., 95 - Plan);
        if (Wall > 0 && Away > 0 && Value + W.Efficiency * 100 < Best)
            return;

        // Form tenpai can still be a dead end. Count live, scoring Ron and
        // Tsumo copies separately, including the table's minimum and flowers.
        int Live = 0, Ron = 0, Draw = 0, Points = 0;
        if (!Away && Wall > 0) {
            if (!Projection)
                Projection.emplace(View, Rules);
            Projection->Prepare(P, Fixed, Discard,
                                Cmd == Command::ReadyForCall && E.Type == Event::Call);
        }
        for (int I = 0; Wall > 0 && I < 34; ++I) {
            if (!Left[I])
                continue;
            ++N[I];
            if (Distance(N, Formed) < Away) {
                Live += Left[I];
                if (!Away) {
                    const int R = Projection->Score(P, N, I, false);
                    const int D = Projection->Score(P, N, I, true);
                    Ron += R ? Left[I] : 0;
                    Draw += D ? Left[I] : 0;
                    Points += Left[I] * (R + D);
                }
            }
            --N[I];
        }
        if (Ron + Draw) {
            const double Average = double(Points) / (Ron + Draw);
            Value = 120 + (Ron ? 85 : 0) + W.Efficiency * (11 * Ron + 7 * Draw) +
                    W.Value * 3 * std::min(Average, 50.);
        } else {
            if (!Away)
                Value -= 180;
            Value += W.Efficiency * std::min(100, 2 * Live);
        }
        if (Discard >= 0 && W.Caution) {
            if (!Risks[Discard])
                Risks[Discard] = Risk(Discard, P, View, Left);
            // Push any live scoring wait. Give up speed progressively with
            // more draws needed and less time to complete the hand.
            const double Pressure = std::clamp((60 - Wall) / 42., 0., 1.);
            double Caution = Away == 1 ? .65 : 2.6;
            if (Wall < 4)
                Caution = 5;
            if (Ron + Draw)
                Caution = .05;
            if (!Wall)
                Value = 0; // The last discard cannot improve our hand.
            Value -= W.Caution * Caution * Pressure * *Risks[Discard];
        }
        if (Value > Best) {
            Best = Value;
            Action = E;
        }
    };
    if (Cmd == Command::ReadyForCall) {
        Consider(Action, Held, Hand.Exposures, -1, 0);
    } else {
        for (const auto& D : View.GetValidDiscards(P)) {
            const int I = Index(D.Event.Tiles.front());
            if (I < 0)
                return D.Event;
            auto N = Held;
            --N[I];
            Consider(D.Event, N, Hand.Exposures, I, 0);
        }
    }
    for (const auto& [Type, Allowed] : Calls) {
        if (IsWinDeclaration(Type))
            continue;
        for (const auto& Choice : Allowed.Calls) {
            const auto& E = Choice.Event;
            auto N = Held;
            auto Fixed = Hand.Exposures;
            if (Type == CallType::SemiOpenKong) {
                auto& Pung = Fixed.at(E.Data[1]);
                Pung.Type = ExposureType::SemiOpenKong;
                Pung.Tiles.push_back(E.Tiles.front());
                Pung.OriginalTiles = Pung.Tiles;
            } else {
                const auto Kind = Type == CallType::Chow       ? ExposureType::Chow
                                  : Type == CallType::Pung     ? ExposureType::Pung
                                  : Type == CallType::OpenKong ? ExposureType::OpenKong
                                                               : ExposureType::ConcealedKong;
                Fixed.push_back({.Type = Kind, .Tiles = E.Tiles, .OriginalTiles = E.Tiles});
            }
            for (int J = 0; J < static_cast<int>(E.Tiles.size()); ++J)
                if (J != Choice.CalledTileIndex)
                    --N[Index(E.Tiles[J])];
            if (IsKongCall(Type)) {
                Consider(E, N, Fixed, -1, 20);
                continue;
            }
            for (int I = 0; I < 34; ++I)
                if (N[I]) {
                    --N[I];
                    Consider(E, N, Fixed, I, -22 * W.OpeningCost);
                    ++N[I];
                }
        }
    }
    return Action;
}
} // namespace MCRAI
