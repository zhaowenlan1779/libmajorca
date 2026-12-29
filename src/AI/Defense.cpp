#include <algorithm>
#include <bit>
#include <cmath>
#include "AI/Projection.h"

namespace RiichiAI {
namespace {
using Pattern = RiichiPatterns;
bool Terminal(int I) {
    return I < 27 && (I % 9 == 0 || I % 9 == 8);
}
bool Green(int I) {
    return I == 32 || I == 10 || I == 11 || I == 12 || I == 14 || I == 16;
}

// A suji eliminates one two-sided shape. Edges, gaps and pairs remain possible.
// Evaluate the two required tiles together so a wall and a suji do not
// independently discount the same wait.
double SequenceRisk(int I, const Counts& Left, const Counts& Safe, bool Suji) {
    if (I >= 27)
        return 0;
    const int Rank = I % 9;
    auto Weight = [&](int A, int B) {
        const int Copies = std::min(Left[A], Left[B]);
        return Copies == 0 ? 0.0 : Copies == 1 ? 0.45 : 1.0;
    };
    double Risk = 0;
    if (Rank >= 2 && !(Rank >= 3 && Suji && Safe[I - 3]))
        Risk += Weight(I - 2, I - 1) * (Rank == 2 ? 0.34 : 1.0);
    if (Rank <= 6 && !(Rank <= 5 && Suji && Safe[I + 3]))
        Risk += Weight(I + 1, I + 2) * (Rank == 6 ? 0.34 : 1.0);
    if (Rank >= 1 && Rank <= 7)
        Risk += Weight(I - 1, I + 1) * 0.45;
    return Risk;
}

Counts SafeTiles(const MahjongGameView& View, int Other, const RiichiWinOptions& Options) {
    using Event = TranscriptEventType;
    const auto& State = View.GameInfo.PlayerStates[Other];
    Counts Safe{};
    if (Options.bHuriTenByDiscard)
        Safe = CountTiles(State.Discards.Tiles);
    const bool Locked = State.bRiichi && Options.bHuriTenByRiichi;
    if (!Locked && !Options.bHuriTenByRecentRound)
        return Safe;
    for (auto It = View.Transcript.rbegin(); It != View.Transcript.rend(); ++It) {
        if (It->Player == Other) {
            if (Locked && It->Type == Event::Call &&
                It->Data.front() == static_cast<int>(CallType::Riichi))
                break;
            if (!Locked &&
                (It->Type == Event::Pick || It->Type == Event::Discard || It->Type == Event::Call))
                break;
        }
        if (It->Type == Event::Discard && It->Player != Other) {
            for (auto T : It->Tiles)
                if (Index(T) >= 0)
                    Safe[Index(T)] = 1;
        }
    }
    return Safe;
}

// Look for consecutive deliberate safe discards following an opponent's
// Riichi. Only use tiles known safe at the time, never later discards.
bool LooksFolded(const MahjongGameView& View, int Other, const RiichiWinOptions& W) {
    using Event = TranscriptEventType;
    if (!W.bHuriTenByDiscard)
        return false;
    for (int P = 0; P < static_cast<int>(View.GameInfo.PlayerStates.size()); ++P) {
        if (!View.GameInfo.PlayerStates[P].bRiichi || P == Other)
            continue;
        Counts Safe{};
        int Run = 0;
        bool Locked = false;
        for (const auto& E : View.Transcript) {
            if (E.Type == Event::Call) {
                if (E.Player == P && E.Data.front() == static_cast<int>(CallType::Riichi))
                    Locked = true;
                if (E.Player == Other)
                    Run = 0;
            }
            if (E.Type != Event::Discard || E.Tiles.empty())
                continue;
            const int I = Index(E.Tiles.back());
            if (I < 0)
                continue;
            if (Locked && E.Player == Other)
                Run = Safe[I] && !E.bIsLastPickedTile ? Run + 1 : 0;
            if (E.Player == P || (Locked && W.bHuriTenByRiichi))
                Safe[I] = 1;
        }
        if (Run >= 2)
            return true;
    }
    return false;
}

// A player shedding two suits while keeping the third may be building a
// flush. A later middle tile in that suit suggests the hand has filled up.
bool ReadFlush(Opponent& Out, std::span<const FTile> River, int SuitMask) {
    for (int Suit = 0; Suit < 3; ++Suit) {
        if ((SuitMask & ~(1 << Suit)) || (Out.FlushSuit >= 0 && Out.FlushSuit != Suit))
            continue;
        int A = 0, B = 0, InSuit = 0;
        bool Signal = false, Turned = false;
        for (auto T : River) {
            const int I = Index(T);
            if (I < 0 || I >= 27)
                continue;
            if (I / 9 == Suit) {
                ++InSuit;
                Turned |= Signal && I % 9 >= 2 && I % 9 <= 6;
            } else if (I / 9 == (Suit + 1) % 3) {
                ++A;
            } else {
                ++B;
            }
            Signal |= !InSuit && A >= 2 && B >= 2 && A + B >= 6;
        }
        if (Signal && InSuit <= 2) {
            Out.FlushSuit = Suit;
            return Turned;
        }
    }
    return false;
}

// A called declaration tile is marked Taken in the river. Its original
// orientation remains in the public transcript, even if a later tile turns sideways.
std::size_t DeclarationIndex(const MahjongGameView& View, int Other) {
    const auto& River = View.GameInfo.PlayerStates[Other].Discards;
    if (!View.GameInfo.PlayerStates[Other].bRiichi)
        return River.Tiles.size();
    std::size_t Index = 0;
    for (const auto& E : View.Transcript) {
        if (E.Type != TranscriptEventType::Discard || E.Player != Other)
            continue;
        if (!E.Data.empty() && IsSideways(static_cast<TileOrientation>(E.Data.front())))
            return std::min(Index, River.Tiles.size());
        Index += E.Tiles.size();
    }
    const auto& Directions = River.TileOrientations;
    const auto It = std::find_if(Directions.begin(), Directions.end(), IsSideways);
    return It == Directions.end() ? River.Tiles.size()
                                  : static_cast<std::size_t>(It - Directions.begin());
}

Counts OutsideEarlyDiscards(const FDiscards& River, std::size_t Before) {
    Counts Out{};
    if (Before < 7)
        return Out;
    for (std::size_t J = 0; J < 3 && J < River.Tiles.size(); ++J) {
        const int I = Index(River.Tiles[J]);
        if (I < 0 || I >= 27)
            continue;
        if (I % 9 >= 1 && I % 9 <= 3)
            Out[I - 1] = 1;
        if (I % 9 >= 5 && I % 9 <= 7)
            Out[I + 1] = 1;
    }
    return Out;
}

struct Evidence {
    int NumExposures = 0, Chows = 0, Dragons = 0, Winds = 0, ValueSets = 0, Terminals = 0,
        Honors = 0, Greens = 0;
    int SuitMask = 0;
    bool Simple = true, Outside = true, Known = true;
    Counts Sets{}, Runs{};
};

Evidence Read(const FHand& Hand, int Seat, int Round) {
    Evidence E;
    for (const auto& Exposure : Hand.Exposures) {
        if (Exposure.Type == ExposureType::Flowers)
            continue;
        ++E.NumExposures;
        if (Exposure.Tiles.empty() || Index(Exposure.Tiles.front()) < 0) {
            E.Known = false;
            continue;
        }
        int I = Index(Exposure.Tiles.front());
        bool Chow = Exposure.Type == ExposureType::Chow;
        E.Chows += Chow;
        if (Chow)
            ++E.Runs[I];
        else
            ++E.Sets[I];
        if (I < 27)
            E.SuitMask |= 1 << (I / 9);
        E.Dragons += I >= 31;
        E.Winds += I >= 27 && I < 31;
        E.ValueSets += ValueHonorHan(I, Seat, Round);
        E.Terminals += !Chow && Terminal(I);
        E.Honors += I >= 27;
        E.Greens += std::all_of(Exposure.Tiles.begin(), Exposure.Tiles.end(),
                                [](auto T) { return Green(Index(T)); });
        const bool Outside = Chow ? (I % 9 == 0 || I % 9 == 6) : Terminal(I) || I >= 27;
        E.Simple &= !Outside;
        E.Outside &= Outside;
    }
    return E;
}

// With one group left to complete these patterns require at least two compatible exposures.
bool CanCompleteSetYaku(const Evidence& E) {
    if (E.Chows == 0)
        return true;
    for (int I = 0; I < 9; ++I) {
        if ((E.Runs[I] > 0) + (E.Runs[I + 9] > 0) + (E.Runs[I + 18] > 0) >= 2)
            return true;
        if ((E.Sets[I] > 0) + (E.Sets[I + 9] > 0) + (E.Sets[I + 18] > 0) >= 2)
            return true;
    }
    for (int I : {0, 9, 18}) {
        if ((E.Runs[I] > 0) + (E.Runs[I + 3] > 0) + (E.Runs[I + 6] > 0) >= 2)
            return true;
    }
    return false;
}

double Responsibility(const Evidence& E, bool CanCompleteFourKongs, int I, int Copies,
                      const RiichiWinOptions& W) {
    auto Enabled = [&](Pattern P) {
        const auto& List = W.YakumanResponsibility;
        return std::find(List.begin(), List.end(), ToPatternID(P)) != List.end();
    };
    if (Copies >= 2 && E.Dragons == 2 && I >= 31 && !E.Sets[I] && Enabled(Pattern::MajorDragons))
        return 6;
    if (E.NumExposures != 3)
        return 0;
    if (CanCompleteFourKongs && Copies >= 3 && Enabled(Pattern::FourKongs))
        return 4;
    if (Copies < 2)
        return 0;
    if (E.Winds == 3 && I >= 27 && I < 31 && Enabled(Pattern::MajorWinds))
        return W.bAllowDoubleYakuman ? 7 : 5;
    if (E.Honors == 3 && I >= 27 && Enabled(Pattern::AllSymbols))
        return 5;
    if (E.Terminals == 3 && Terminal(I) && Enabled(Pattern::AllCardinalsStrong))
        return 5;
    if (E.Greens == 3 && Green(I) && Enabled(Pattern::AllGreen))
        return 4;
    return 0;
}
} // namespace

Opponent Estimate(const MahjongGameView& View, const RiichiMahjongOptions& Rules,
                  const Counts& Left, int Self, int Other) {
    Opponent Out;
    const auto& G = View.GameInfo;
    const auto& State = G.PlayerStates[Other];
    if (State.bSkipped || State.bDisqualified || Self == Other)
        return Out;
    const auto& W = Rules.WinOptions;
    const int Seat = G.CommonData.PlayerSeats[Other], Round = G.CommonData.SetIndex;
    const auto E = Read(State.Hand, Seat, Round);
    const auto Safe = SafeTiles(View, Other, W);
    if (W.bHuriTenByDiscard)
        Out.Genbutsu = CountTiles(State.Discards.Tiles);
    if (State.bRiichi && W.bHuriTenByRiichi)
        Out.Genbutsu = Safe;
    const auto& River = State.Discards.Tiles;
    const auto Before = DeclarationIndex(View, Other);
    const int Declaration = Before < River.size() ? Index(River[Before]) : -1;
    const auto Outside = OutsideEarlyDiscards(State.Discards, Before);
    const auto Choices = std::span(River).first(std::min(Before + 1, River.size()));
    int SuitDiscards[3]{}, SimpleDiscards = 0;
    for (auto T : Choices) {
        int I = Index(T);
        if (I < 0 || I >= 27)
            continue;
        ++SuitDiscards[I / 9];
        SimpleDiscards += !Terminal(I);
    }
    const bool OneSuit = (E.SuitMask & (E.SuitMask - 1)) == 0;
    if (OneSuit && E.SuitMask) {
        int Suit = std::countr_zero(static_cast<unsigned>(E.SuitMask));
        const int InSuit = E.NumExposures - E.Honors;
        if (InSuit >= 2 || (InSuit == 1 && Choices.size() >= 6 && !SuitDiscards[Suit]))
            Out.FlushSuit = Suit;
    }
    Out.Readiness = State.bRiichi || E.NumExposures == 4
                        ? 1.0
                        : std::min(0.94, 0.01 + 0.0012 * River.size() * River.size() +
                                             0.042 * E.NumExposures * E.NumExposures);
    if (ReadFlush(Out, Choices, E.SuitMask))
        Out.Readiness = std::max(Out.Readiness, 0.65);
    Out.Folding = !State.bRiichi && E.NumExposures < 3 && LooksFolded(View, Other, W);
    if (Out.Folding)
        Out.Readiness *= 0.35;
    Out.Tanyao = E.NumExposures >= 2 && E.Simple && Rules.PatternOptions.AllowExposedDanyao;
    Out.Cardinals = E.NumExposures >= 2 && E.Outside;
    Out.AllPungs = E.NumExposures >= 2 && E.Chows == 0;
    Out.YakuhaiBack = E.Known && E.NumExposures == 3 && !E.ValueSets && !OneSuit && !Out.Tanyao &&
                      !E.Outside && !CanCompleteSetYaku(E);
    const bool BackAllowed =
        !(W.bRequireNonAtoTsukeMinHan && W.bYakuHaiAtoTsukeUnlessInFirstExposure);
    const bool Last = G.GetNumRemainingTiles() == 0;
    const bool PossibleOrphans = E.NumExposures == 0 && Choices.size() >= 6 &&
                                 SimpleDiscards + 1 >= static_cast<int>(Choices.size());
    const int Kongs = State.Hand.CountKongs();
    const bool CanCompleteFourKongs = Kongs == 3 &&
        Rules.NoGame.KongDrawTiming(G, Other) != NoGameOptions::FourKongsTiming::Immediately;
    const bool CanChow = View.GetNextPlayer(Self) == Other;
    const bool CanCall = !State.bRiichi && !Last && E.NumExposures < 4;
    Counts Bonus{};
    for (auto Tile : G.DoraIndicators)
        if (int I = Dora(Index(Tile)); I >= 0)
            ++Bonus[I];
    int ExposedDora = 0;
    for (const auto& Exposure : State.Hand.Exposures)
        for (auto T : Exposure.Tiles)
            if (const int I = Index(T); I >= 0)
                ExposedDora += Bonus[I] + IsAka(T.Type);
    const double Value =
        (Seat == 0 ? 1.5 : 1.0) * (1 + 0.35 * E.ValueSets + 0.25 * Out.AllPungs +
                                   0.45 * (Out.FlushSuit >= 0) + 0.25 * ExposedDora);

    // With four sets only the pair remains. For a yakuhai back with three
    // sets, enumerate the two possible assignments of the winning tile:
    // completing the value set or completing the pair beside a hidden set.
    std::optional<Projection> Trial;
    if ((E.Known && E.NumExposures == 4) || Out.YakuhaiBack) {
        Trial.emplace(View, Rules);
        Trial->Transcript.push_back({.Type = TranscriptEventType::Discard, .Player = Self});
    }
    auto Score = [&](int I, std::vector<FTile> Concealed) {
        Trial->GameInfo.PlayerStates[Other].Hand.PureHand = std::move(Concealed);
        Trial->Transcript.back().Tiles = {TileAt(I)};
        return Trial->Scorer().ScoreWin(Other);
    };
    auto YakuhaiWait = [&](int I) {
        const auto T = TileAt(I);
        if (ValueHonor(I, Seat, Round) && Left[I] >= 2) {
            for (int J = 0; J < 34; ++J) {
                if (J != I && Left[J] >= 2 && Score(I, {T, T, TileAt(J), TileAt(J)}))
                    return true;
            }
        }
        if (Left[I]) {
            for (int J = 27; J < 34; ++J) {
                if (J != I && ValueHonor(J, Seat, Round) && Left[J] >= 3 &&
                    Score(I, {T, TileAt(J), TileAt(J), TileAt(J)}))
                    return true;
            }
        }
        return false;
    };
    for (int I = 0; I < 34; ++I) {
        auto& Risk = Out.Danger[I];
        const bool Honor = I >= 27, Cardinal = Honor || Terminal(I);
        const bool ValueTile = ValueHonor(I, Seat, Round);
        const bool InFlush = Out.FlushSuit >= 0 && I / 9 == Out.FlushSuit;
        const bool Dragon = I >= 31 && E.Dragons == 2 && !E.Sets[I];
        const bool Wind = I >= 27 && I < 31 && E.Winds >= 2 && !E.Sets[I];
        const bool Big = Dragon || Wind || (E.Honors >= 2 && Honor) ||
                         (E.Terminals >= 2 && Terminal(I)) || (E.Greens >= 2 && Green(I));
        const double Sequence = SequenceRisk(I, Left, Safe, !W.bPartialHuriTen);
        if (CanCall) {
            const bool Pung = Left[I] >= 2;
            if (Pung || (CanChow && SequenceRisk(I, Left, Safe, false) > 0)) {
                Risk.Call = (Big         ? 0.85
                             : InFlush   ? 0.30
                             : ValueTile ? 0.20
                                         : 0.028) *
                            (1 + 0.18 * E.NumExposures);
                if (Out.YakuhaiBack && ValueTile && BackAllowed)
                    Risk.Call += 0.35;
            }
            Risk.Responsibility = Responsibility(E, CanCompleteFourKongs, I, Left[I], W) *
                                  (W.YakumanBaseScore / 8000.0);
            if (CanCompleteFourKongs && Left[I] >= 3 && W.bAllowFourKongsTsumoWithoutPair)
                Risk.Call += 3.0;
        }
        if (Safe[I])
            continue;
        const double Pair = Left[I] >= 2 ? 0.55 : Left[I] == 1 ? 0.18 : 0;
        double RiskWeight = Pair + Sequence * (Out.AllPungs ? 0.3 : 1);
        // A soft discount only. The outside tile can still complete a pair,
        // closed wait or a hand that changed after the early discard.
        if (Outside[I] && !Out.AllPungs && E.NumExposures < 4)
            RiskWeight *= 0.72;
        // Riichi on 6 from 246 can hide a closed 3 wait. Discarding 8
        // from 788 can leave 69. Only boost shapes still possible after suji
        // and wall checks. Genbutsu already exited above.
        if (!Honor && Declaration >= 0 && I / 9 == Declaration / 9) {
            const int Distance = std::abs(I - Declaration);
            if (Distance == 3 && W.bHuriTenByDiscard && !W.bPartialHuriTen)
                RiskWeight *= 1.12;
            else if (Distance == 1 || Distance == 2)
                RiskWeight *= 1.08;
        }
        if (Trial && E.NumExposures == 4) {
            if (Left[I] == 0)
                continue;
            const auto Win = Score(I, {TileAt(I)});
            if (!Win)
                continue;
            RiskWeight = Left[I] * 0.33 * std::clamp(Win->BaseScore / 1000.0, 0.6, 6.0);
        }
        if (Out.Tanyao && Cardinal)
            RiskWeight *= 0.47;
        if (Out.Cardinals && !Honor && I % 9 >= 3 && I % 9 <= 5)
            RiskWeight *= 0.28;
        if (Out.FlushSuit >= 0)
            RiskWeight *= InFlush ? 1.9 : Honor ? 1.25 : 0.47;
        if (Out.YakuhaiBack && !Last) {
            if (!YakuhaiWait(I))
                continue;
            RiskWeight = Pair * (ValueTile && Left[I] >= 2 ? 2.8 : 1.0);
        }
        if (PossibleOrphans && Cardinal)
            RiskWeight += 0.65;
        if (Big && Left[I] > 0)
            RiskWeight += 1.8;
        if (Kongs >= 3)
            RiskWeight *= 1.65;
        Risk.Ron = RiskWeight * Out.Readiness * Value * (1 + 0.35 * Bonus[I]);
    }
    return Out;
}
} // namespace RiichiAI
