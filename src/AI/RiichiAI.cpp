#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>
#include "AI/Projection.h"
#include "AI/RiichiAI.h"

namespace RiichiAI {
namespace {
using Event = TranscriptEventType;
using Command = MahjongFrontend::Command;
using Choices = std::vector<std::pair<CallType, AllowedEvents>>;

const FTranscriptEvent* First(const Choices& Calls, CallType Type) {
    for (const auto& [Kind, Allowed] : Calls)
        if (Kind == Type && !Allowed.Calls.empty())
            return &Allowed.Calls.front().Event;
    return nullptr;
}
bool IsClosed(const FHand& Hand) {
    return std::all_of(Hand.Exposures.begin(), Hand.Exposures.end(), [](const auto& Exposure) {
        return Exposure.Type == ExposureType::ConcealedKong ||
               Exposure.Type == ExposureType::Flowers;
    });
}

struct Situation {
    int Place = 1;
    bool Final = false;
    int Gap = 0;
    bool Dealer = false;
    bool CanFinishFirst = false;
    int KnownDora = 0;
    Situation(const CommonMahjongPlayer& View, int Self, const CommonMahjongOptions& Rules) {
        const auto& G = View.GameInfo;
        const auto& C = G.CommonData;
        Dealer = C.PlayerSeats[Self] == 0;
        Final = C.SetIndex > Rules.RegularNumSets ||
                (C.SetIndex == Rules.RegularNumSets && C.GameIndex >= Rules.NumGamesPerSet);
        const int Mine = G.PlayerPersistentStates[Self].Score;
        for (int I = 0; I < static_cast<int>(G.PlayerStates.size()); ++I) {
            int Delta = G.PlayerPersistentStates[I].Score - Mine;
            if (View.RanksAhead(I, Self)) {
                ++Place;
                if (!Gap || Delta < Gap)
                    Gap = Delta;
            }
        }
        const bool LastSet = C.SetIndex == Rules.MaxNumSets && C.GameIndex >= Rules.NumGamesPerSet;
        CanFinishFirst = Place == 1 && (LastSet || (Final && Mine >= Rules.TopMinScore));
    }
};

// Estimate value away from tenpai, rewarding credible yaku and retained dora.
double Potential(const FHand& Hand, const Counts& Bonus, int Seat, int Round,
                 bool AllowOpenSimple) {
    int Suits[3]{}, Simple = 0, Honors = 0, DoraCount = 0, Sets = 0, Chow = 0;
    auto See = [&](FTile T) {
        int I = Index(T);
        if (I < 0)
            return;
        DoraCount += Bonus[I] + IsAka(T.Type);
        if (I >= 27)
            ++Honors;
        else {
            ++Suits[I / 9];
            Simple += I % 9 > 0 && I % 9 < 8;
        }
    };
    const auto Pure = CountTiles(Hand.PureHand);
    for (auto T : Hand.PureHand)
        See(T);
    for (const auto& Exposure : Hand.Exposures) {
        if (Exposure.Type == ExposureType::Flowers || Exposure.Tiles.empty())
            continue;
        Chow += Exposure.Type == ExposureType::Chow;
        Sets += ValueHonorHan(Index(Exposure.Tiles.front()), Seat, Round);
        for (auto T : Exposure.Tiles)
            See(T);
    }
    double Han = Sets;
    for (int I = 27; I < 34; ++I)
        Han += ValueHonorHan(I, Seat, Round) * (Pure[I] >= 3 ? 1.0 : Pure[I] == 2 ? 0.46 : 0);
    const bool Closed = IsClosed(Hand);
    if (Closed)
        Han += 0.85;
    if (Closed || AllowOpenSimple)
        Han += std::max(0, Simple - 10) * 0.28;
    if (!Chow)
        Han += std::max(0, ExposureCount(Hand) +
                               static_cast<int>(std::count_if(Pure.begin(), Pure.end(),
                                                              [](int N) { return N >= 2; })) -
                               3) *
               0.4;
    int Dominant = *std::max_element(Suits, Suits + 3);
    if (Dominant >= 7)
        Han += std::max(0, Dominant + Honors - 10) * 0.4 + std::max(0, Dominant - 10) * 0.55;
    return Han + DoraCount * 0.85;
}

// For a one-shanten plan, count live winning copies available after each
// improvement, choosing the best subsequent discard. Only a few discards
// can improve a given draw, so reuse the suit cache and skip non-tenpai hands.
double NextWait(Counts Hand, int NumExposures, const Progress& P, Counts Left) {
    if (P.Shanten != 1 || !P.Ukeire)
        return 0;
    double Total = 0;
    for (int Draw = 0; Draw < 34; ++Draw) {
        if (!P.Improvements[Draw])
            continue;
        ++Hand[Draw];
        --Left[Draw];
        double Best = 0;
        for (int D = 0; D < 34; ++D)
            if (D != Draw && Hand[D]) {
                --Hand[D];
                if (Shanten(Hand, NumExposures) == 0)
                    Best = std::max(
                        Best, WaitQuality(Analyze(Hand, NumExposures, Left).Improvements, Left));
                ++Hand[D];
            }
        --Hand[Draw];
        ++Left[Draw];
        Total += P.Improvements[Draw] * Best;
    }
    return Total / P.Ukeire;
}

// Assess real Ron value for tenpai, including open-hand yaku restrictions.
// Return mean han across legal wins, weighted by the unseen copies of each tile.
double ScoreWaits(Projection& Trial, int Self, const FHand& Hand, const Counts& Left,
                  Evaluation& Out) {
    auto& Mine = Trial.GameInfo.PlayerStates[Self];
    Mine.Hand = Hand;
    // Evaluate furiten with the same matcher as a real Ron, including the
    // proposed discard, exhausted waits and tile-specific furiten variants.
    Mine.Discards.Tiles.push_back(Out.Discard.Tiles.front());
    Trial.Transcript.push_back(Out.Discard);
    Trial.Transcript.push_back({.Type = Event::Discard, .Player = Trial.GetNextPlayer(Self)});
    const FTranscriptEvent Ron{.Type = Event::Call, .Player = Self,
                               .Data = {static_cast<int>(CallType::Ron)},
                               .WinSourceIndex = static_cast<int>(Trial.Transcript.size()) - 1};
    double Sum = 0, Han = 0, Points = 0;
    int Valid = 0;
    Counts Live = Out.Hand.Improvements;
    int Blocked = 0;
    for (int I = 0; I < 34; ++I) {
        if (!Live[I])
            continue;
        Trial.Transcript.back().Tiles = {TileAt(I)};
        if (Trial.Scorer().IsRonAutomaticChonbo(Self)) {
            Blocked += Live[I];
            Live[I] = 0;
            continue;
        }
        if (auto Win = Trial.Scorer().ScoreWin(Self)) {
            Valid += Out.Hand.Improvements[I];
            Han += Win->Han * Out.Hand.Improvements[I];
            Sum += Win->BaseScore * Live[I];
            Points += Trial.Scorer().CalculateScoreChanges(Ron, *Win)[Self] * Live[I];
        } else if (!IsClosed(Hand)) {
            Live[I] = 0;
        }
    }
    Mine.Discards.Tiles.pop_back();
    Trial.Transcript.resize(Trial.Transcript.size() - 2);
    Out.Furiten = Blocked > 0 && Blocked == Out.Hand.Ukeire;
    const int Declaration = Trial.UseSuji && IsClosed(Hand) ? Index(Out.Discard.Tiles.front()) : -1;
    Out.WaitQuality = Out.Furiten ? 0 : WaitQuality(Live, Left, Declaration);
    Out.HasYaku = Valid > 0;
    Out.MeanRonPoints = Valid ? Points / Valid : 0;
    if (Valid)
        Out.Value = std::log2(1 + Sum / Valid / 200.0);
    if (!IsClosed(Hand))
        Out.Hand.Ukeire = Valid + Blocked; // Blocked copies can still be self-drawn.
    return Valid ? Han / Valid : 0;
}

double Utility(const Evaluation& E, const Situation& S, int TilesLeft, Style Policy,
               Weights Tuning) {
    const int Steps = E.Hand.Shanten;
    double Speed = -3.1 * Steps + std::min(E.Hand.Ukeire, 40) * 0.075 * Tuning.Ukeire;
    if (Policy == Style::Efficiency)
        return -150 * Steps + E.Hand.Ukeire;
    // Reward live winning copies separately. Increasing ukeire at every
    // shanten can make a step backwards look like an improvement.
    if (Policy == Style::Balanced && Steps == 0 && !E.Furiten)
        Speed += 0.16 * Tuning.Wait * std::min(8.0, E.WaitQuality);
    if (!E.Hand.Ukeire)
        Speed -= 2.9;
    if (!Steps && E.Furiten)
        Speed -= 1.15;
    double ValueWeight = S.Final && S.Place >= 3 && S.Gap > 3900 ? 0.83 : 0.42;
    double Attack = Speed + E.Shape * 0.12 +
                    Tuning.Value * ValueWeight * std::min(E.Value + E.FutureValue, 7.0);
    if (Policy == Style::Attack)
        return Attack;
    // The dealer pays more on a Tsumo. A fast cheap win can also
    // prevent an expensive hand, even when our own point upside is small.
    double Caution = (S.Dealer ? 0.75 : 1.0) * (1 + 0.48 * Steps) / (1 + 0.14 * E.Value);
    if (!Steps)
        Caution *= 1.0 - 0.10 * std::clamp(E.WaitQuality - 3.0, 0.0, 5.0);
    if (TilesLeft <= 16 && Steps > 0)
        Caution *= 1.35;
    if (S.Final)
        Caution *= S.Place == 1 ? 1.95 : S.Place == 4 ? 0.54 : 1.0;
    const double RonCost = E.Danger.Ron * (1 - 0.055 * std::min(S.KnownDora, 4));
    return Attack + E.EarlyHonor - E.ReserveCost -
           Tuning.Caution * Caution * (1.25 * RonCost + 0.6 * E.Danger.Call) -
           2.5 * E.Danger.Responsibility;
}

// Compare the live draws that improve a narrow wait with the copies that
// already win. A draw counts once, even if several discards improve the hand.
bool PostponeRiichi(const MahjongGameView& View, int Self, const RiichiMahjongOptions& Rules,
                    const FHand& After, const Evaluation& Best) {
    const auto& G = View.GameInfo;
    if (Best.Hand.Ukeire > 4 || G.GetNumRemainingTiles() <= 16 ||
        std::any_of(G.PlayerStates.begin(), G.PlayerStates.end(),
                    [](const auto& P) { return P.bRiichi; }))
        return false;

    auto Left = Unseen(G, Self, Rules.CommonOptions.WallTiles);
    Projection Trial(View, Rules);
    auto& Mine = Trial.GameInfo.PlayerStates[Self];
    // Compare ordinary Riichi on both shapes, without ippatsu or hidden dora.
    // This scores PinHu, other yaku and net dora gains even on a yaku-less wait.
    Mine.bRiichi = true;
    auto Current = Best;
    const double CurrentHan = ScoreWaits(Trial, Self, After, Left, Current);
    Mine.Discards.Tiles.push_back(Best.Discard.Tiles.front());
    Trial.Transcript.push_back(Best.Discard);

    const auto Pure = CountTiles(After.PureHand);
    const int NumExposures = ExposureCount(After);
    const std::set<FTile> Discards(After.PureHand.begin(), After.PureHand.end());
    double Improvements = 0;
    for (int Draw = 0; Draw < 34; ++Draw) {
        if (!Left[Draw] || Best.Hand.Improvements[Draw])
            continue;
        --Left[Draw];
        double Gain = 0;
        for (auto Tile : Discards) {
            const int D = Index(Tile);
            if (D == Draw || D < 0)
                continue;
            auto C = Pure;
            ++C[Draw];
            --C[D];
            if (Shanten(C, NumExposures) != 0)
                continue;
            const auto P = Analyze(C, NumExposures, Left);
            if (P.Ukeire <= Best.Hand.Ukeire)
                continue;
            auto Next = After;
            EraseSingle(Next.PureHand, Tile);
            Next.PureHand.push_back(TileAt(Draw));
            Evaluation Future{.Discard = {.Type = Event::Discard, .Player = Self, .Tiles = {Tile}},
                              .Hand = P};
            const double Han = ScoreWaits(Trial, Self, Next, Left, Future);
            if (Future.Furiten || !Future.HasYaku)
                continue;
            // Three additional weighted copies earn full credit. Smaller
            // improvements count proportionally. Cap the effect of extra han.
            const double Width = std::clamp((Future.WaitQuality - Best.WaitQuality) / 3, 0., 1.);
            Gain = std::max(Gain, Width * (1 + 0.20 * std::clamp(Han - CurrentHan, -2., 2.)));
        }
        ++Left[Draw];
        Improvements += Left[Draw] * Gain;
    }
    // A roughly even race favors declaring now, especially late in the hand.
    const double Time = std::min(1., (G.GetNumRemainingTiles() - 16) / 16.);
    // Preserve equality at the threshold when fractional han weights round down.
    return Time * Improvements + 1e-9 >= 1.5 * Best.Hand.Ukeire;
}

bool Simple(int I) {
    return I >= 0 && I < 27 && I % 9 != 0 && I % 9 != 8;
}

// Compare each call with passing. Require an actual legal follow-up discard
// and a credible yaku after opening the hand.
FTranscriptEvent Respond(CommonMahjongPlayer& View, int Self, const RiichiMahjongOptions& Rules,
                         Style Policy, const Choices& Calls) {
    FTranscriptEvent Result{.Type = Event::Pass, .Player = Self};
    if (Policy == Style::Efficiency)
        return Result;
    const auto& G = View.GameInfo;
    const auto& Hand = G.PlayerStates[Self].Hand;
    const auto Left = Unseen(G, Self, Rules.CommonOptions.WallTiles);
    const auto Before = Analyze(CountTiles(Hand.PureHand), ExposureCount(Hand), Left);
    if (Before.Shanten == 0)
        return Result;
    if (Policy == Style::Balanced && std::any_of(G.PlayerStates.begin(), G.PlayerStates.end(),
                                                 [](const auto& P) { return P.bRiichi; }))
        return Result;
    const int Seat = G.CommonData.PlayerSeats[Self], Round = G.CommonData.SetIndex;
    const auto Timing = Rules.NoGame.KongDrawTiming(G, Self);
    double Best = 0;
    const RiichiDiscardRules Discards(Rules);
    for (const auto& [Type, Allowed] : Calls) {
        if (Type != CallType::Chow && Type != CallType::Pung && Type != CallType::OpenKong)
            continue;
        for (const auto& A : Allowed.Calls) {
            auto New = Hand;
            const auto& E = A.Event;
            for (int I = 0; I < static_cast<int>(E.Tiles.size()); ++I)
                if (I != A.CalledTileIndex)
                    EraseSingle(New.PureHand, E.Tiles[I]);
            const auto Kind = Type == CallType::Pung       ? ExposureType::Pung
                              : Type == CallType::OpenKong ? ExposureType::OpenKong
                                                           : ExposureType::Chow;
            New.Exposures.push_back({.Type = Kind,
                                     .Tiles = E.Tiles,
                                     .OriginalTiles = E.Tiles,
                                     .CalledTileIndex = A.CalledTileIndex});
            int Value = 0;
            bool AllSimple = Rules.PatternOptions.AllowExposedDanyao;
            bool Opened = false;
            const bool FirstOnly = Rules.WinOptions.bRequireNonAtoTsukeMinHan &&
                                   Rules.WinOptions.bYakuHaiAtoTsukeUnlessInFirstExposure;
            for (const auto& Exposure : New.Exposures) {
                if (Exposure.Type == ExposureType::Flowers || Exposure.Tiles.empty())
                    continue;
                if (Exposure.Type != ExposureType::Chow && (!FirstOnly || !Opened))
                    Value += ValueHonorHan(Index(Exposure.Tiles.front()), Seat, Round);
                Opened |= Exposure.Type != ExposureType::ConcealedKong;
                for (auto T : Exposure.Tiles)
                    AllSimple &= Simple(Index(T));
            }
            if (Type == CallType::OpenKong) {
                // The extra indicator is a risk. Prefer a pung unless we already
                // opened, have a yaku and can keep pace, or this is our fourth.
                if (Timing == NoGameOptions::FourKongsTiming::Immediately)
                    continue;
                if (New.CountKongs() == 4)
                    return E;
                if (Timing == NoGameOptions::FourKongsTiming::AfterDiscard)
                    continue;
                if (!IsClosed(Hand) && Value && G.GetNumRemainingTiles() > 16 &&
                    Shanten(CountTiles(New.PureHand), ExposureCount(New)) <= Before.Shanten)
                    return E;
                continue;
            }
            Projection Trial(View, Rules);
            Trial.GameInfo.PlayerStates[Self].Hand = New;
            Trial.Transcript.push_back(E);
            for (auto Tile : New.PureHand) {
                if (Discards.ValidateDiscardAfterExposure(New.Exposures.back(), Tile) !=
                    Penalty{PenaltyType::Allowed})
                    continue;
                auto After = New;
                EraseSingle(After.PureHand, Tile);
                auto C = CountTiles(After.PureHand);
                if (Shanten(C, ExposureCount(After)) >= Before.Shanten)
                    continue;
                auto P = Analyze(C, ExposureCount(After), Left);
                if (!P.Ukeire)
                    continue;
                // In tenpai the matcher can also identify less common yaku.
                // Further away, require a credible route to the minimum.
                if (P.Shanten > 0) {
                    const bool SimpleHand = AllSimple &&
                        std::all_of(After.PureHand.begin(), After.PureHand.end(),
                                    [](auto T) { return Simple(Index(T)); });
                    if (Value + SimpleHand < Rules.WinOptions.MinRequiredHan)
                        continue;
                } else {
                    Evaluation Future{
                        .Discard = {.Type = Event::Discard, .Player = Self, .Tiles = {Tile}},
                        .Hand = P};
                    ScoreWaits(Trial, Self, After, Left, Future);
                    Trial.GameInfo.PlayerStates[Self].Hand = New;
                    if (!Future.HasYaku || Future.Furiten)
                        continue;
                }
                if (IsClosed(Hand) && !Value && P.Shanten > 0 && G.GetNumRemainingTiles() > 38)
                    continue;
                double Gain = 3 * (Before.Shanten - P.Shanten) + 0.09 * (P.Ukeire - Before.Ukeire) +
                              Value - 0.7 * IsAka(Tile.Type);
                if (Gain > Best) {
                    Best = Gain;
                    Result = E;
                }
            }
        }
    }
    return Result;
}
} // namespace

std::vector<Evaluation> RankDiscards(CommonMahjongPlayer& View, int Self,
                                     const RiichiMahjongOptions& Rules, Style Policy,
                                     Weights Tuning) {
    const auto& G = View.GameInfo;
    const auto& State = G.PlayerStates[Self];
    const auto& Hand = State.Hand;
    const auto Left = Unseen(G, Self, Rules.CommonOptions.WallTiles);
    Counts Bonus{};
    for (auto T : G.DoraIndicators)
        if (int I = Dora(Index(T)); I >= 0)
            ++Bonus[I];
    Situation S(View, Self, Rules.CommonOptions);
    S.KnownDora = UnavailableDora(G, Self, Bonus);
    std::vector<Opponent> Others;
    if (Policy == Style::Balanced && !State.bRiichi) {
        for (int P = 0; P < static_cast<int>(G.PlayerStates.size()); ++P)
            if (P != Self)
                Others.push_back(Estimate(View, Rules, Left, Self, P));
    }
    const bool UnderPressure = std::any_of(Others.begin(), Others.end(),
                                           [](const Opponent& O) { return O.Readiness >= 0.35; });
    const auto Turn = State.Discards.Tiles.size();
    const bool Opening = Policy == Style::Balanced && Turn < 5 &&
                         std::all_of(
                             G.PlayerStates.begin(), G.PlayerStates.end(),
                             [](const auto& P) { return !P.bRiichi && !ExposureCount(P.Hand); });
    std::optional<Projection> Trial;
    std::vector<Evaluation> Out;
    std::set<FTile> Tried;
    for (const auto& Discard : View.GetValidDiscards(Self)) {
        const auto T = Discard.Event.Tiles.front();
        if (Discard.Consequence != Penalty{PenaltyType::Allowed} || !Tried.insert(T).second)
            continue;
        Evaluation E;
        E.Discard = Discard.Event;
        auto After = Hand;
        EraseSingle(After.PureHand, T);
        auto C = CountTiles(After.PureHand);
        const int NumExposures = ExposureCount(After);
        E.Hand = Analyze(C, NumExposures, Left);
        const int I = Index(T);
        if (Policy != Style::Efficiency && I >= 0) {
            E.Value = Potential(After, Bonus, G.CommonData.PlayerSeats[Self], G.CommonData.SetIndex,
                                Rules.PatternOptions.AllowExposedDanyao);
            if (E.Hand.Shanten > 0) {
                E.FutureValue = SequencePotential(After, C, Left) + DoraSupport(C, Left, Bonus);
            }
            if (!E.Hand.Shanten && E.Hand.Ukeire) {
                if (!Trial)
                    Trial.emplace(View, Rules);
                ScoreWaits(*Trial, Self, After, Left, E);
            }
            for (const auto& Other : Others) {
                const auto& Risk = Other.Danger[I];
                // Prefer efficient tiles early, but fold against credible threats.
                E.Danger.Ron += Risk.Ron * (0.25 + 0.75 * Other.Readiness);
                E.Danger.Call += Risk.Call;
                E.Danger.Responsibility += Risk.Responsibility;
                // Reserve the last permanent safe tile against each opponent.
                // Once under pressure, use it instead of saving it for later.
                if (!UnderPressure && E.Hand.Shanten >= 2 && Other.Genbutsu[I] && !C[I] &&
                    std::none_of(After.PureHand.begin(), After.PureHand.end(), [&](FTile X) {
                        const int J = Index(X);
                        return J >= 0 && Other.Genbutsu[J];
                    })) {
                    E.ReserveCost += 0.08 * Tuning.Caution * Tuning.Caution;
                }
            }
        }
        // Waiting to shed a lone honor gives opponents time to pair it.
        // Prefer releasing a guest wind first. Phase in the usual call cost
        // after the first two discards, without discounting Ron or liability.
        if (Opening && I >= 27 && !C[I] && !Bonus[I] && E.Hand.Shanten > 0) {
            const bool Value = ValueHonor(I, G.CommonData.PlayerSeats[Self], G.CommonData.SetIndex);
            E.EarlyHonor = 0.20 * E.Danger.Call + (Value ? 0.0 : 0.12);
            E.Danger.Call *= Turn < 2 ? 0.0 : (Turn - 1) / 4.0;
        }
        E.Utility = Utility(E, S, G.GetNumRemainingTiles(), Policy, Tuning);
        Out.push_back(E);
    }
    const auto Better = [](const Evaluation& A, const Evaluation& B) {
        return A.Utility > B.Utility;
    };
    std::stable_sort(Out.begin(), Out.end(), Better);
    if (Policy != Style::Efficiency && !State.bRiichi) {
        for (std::size_t J = 0; J < std::min<std::size_t>(3, Out.size()); ++J) {
            auto& E = Out[J];
            if (E.Hand.Shanten != 1)
                continue;
            auto C = CountTiles(Hand.PureHand);
            int I = Index(E.Discard.Tiles.front());
            if (I < 0)
                continue;
            --C[I];
            E.Shape = NextWait(C, ExposureCount(Hand), E.Hand, Left);
            E.Utility = Utility(E, S, G.GetNumRemainingTiles(), Policy, Tuning);
        }
        std::stable_sort(Out.begin(), Out.end(), Better);
    }
    return Out;
}

FTranscriptEvent Decide(CommonMahjongPlayer& View, int Self, const RiichiMahjongOptions& Rules,
                        Style Policy, Command Cmd, Weights Tuning) {
    const auto& G = View.GameInfo;
    const auto& Scorer = View.GetWinMatcher();
    const Situation S(View, Self, Rules.CommonOptions);
    if (Cmd == Command::ReadyForGameEnd)
        return {.Type = Event::GameEndOk, .Player = Self, .Data = {!S.CanFinishFirst}};
    if (Cmd == Command::ReadyForWallGameDeclaration)
        return {.Type = Event::WallGameDeclaration,
                .Player = Self,
                .Data = {Scorer.IsTenPaiAtWallGame(Self)}};
    const auto Calls = View.GetAllowedCalls();
    const bool Discard = Cmd == Command::ReadyForDiscard;
    if (auto Win = First(Calls, Discard ? CallType::Tsumo : CallType::Ron)) {
        if (!(Discard ? Scorer.IsTsumoAutomaticChonbo(Self) : Scorer.IsRonAutomaticChonbo(Self)) &&
            Scorer.ScoreWin(Self))
            return *Win;
    }
    // Under the local rule the replacement draw itself wins, even without a pair.
    if (Rules.WinOptions.bAllowFourKongsTsumoWithoutPair &&
        G.PlayerStates[Self].Hand.CountKongs() == 3 &&
        Rules.NoGame.KongDrawTiming(G, Self) != NoGameOptions::FourKongsTiming::Immediately) {
        for (auto Type : {CallType::ConcealedKong, CallType::SemiOpenKong, CallType::OpenKong})
            if (auto Kong = First(Calls, Type))
                return *Kong;
    }
    if (!Discard)
        return Respond(View, Self, Rules, Policy, Calls);
    auto Ranked = RankDiscards(View, Self, Rules, Policy, Tuning);
    if (Ranked.empty())
        throw std::logic_error("No penalty-free Riichi discard");
    const auto& Best = Ranked.front();
    for (const auto& [Type, Allowed] : Calls) {
        if (Type != CallType::Flower)
            continue;
        for (const auto& Candidate : Allowed.Calls) {
            auto Hand = G.PlayerStates[Self].Hand;
            EraseSingle(Hand.PureHand, Candidate.Event.Tiles.front());
            if (Shanten(CountTiles(Hand.PureHand), ExposureCount(Hand)) <= Best.Hand.Shanten)
                return Candidate.Event;
        }
    }
    if (auto Abort = First(Calls, CallType::DeclareNoGame);
        Abort && Best.Hand.Shanten >= 3 && !(S.Final && S.Place == 4))
        return *Abort;
    // With a yaku, staying flexible is useful late or on a valuable narrow
    // wait. Keep the option to chase a comeback in the final hand.
    const bool Expensive = Rules.Riichi.Price > Best.MeanRonPoints ||
                           G.PlayerPersistentStates[Self].Score - Rules.Riichi.Price <
                               Rules.CommonOptions.MinScore;
    const bool PreferFlexibility =
        Tuning.PreferDama &&
        (G.GetNumRemainingTiles() <= 15 || (Best.WaitQuality <= 3.5 && Best.Value >= 2.5));
    const bool Dama = Best.HasYaku && !(S.Final && S.Place >= 3) &&
                      (Expensive || PreferFlexibility);
    // A fourth declaration would end play before a single winning draw.
    const bool FourRiichi = Rules.NoGame.bAbortOnFourRiichi &&
        std::count_if(G.PlayerStates.begin(), G.PlayerStates.end(),
                      [](const auto& P) { return P.bRiichi; }) == 3;
    if (auto Riichi = First(Calls, CallType::Riichi);
        Riichi && !FourRiichi && !Dama && Best.Hand.Shanten == 0 && Best.Hand.Ukeire > 0 &&
        !Best.Furiten && !(S.CanFinishFirst && Best.HasYaku) &&
        (!Best.HasYaku || Best.Value < 4.4) &&
        Best.Danger.Ron < 3.0 + 0.12 * std::min(8.0, Best.WaitQuality)) {
        auto After = G.PlayerStates[Self].Hand;
        EraseSingle(After.PureHand, Best.Discard.Tiles.front());
        SortHand(After);
        const auto Waits = Scorer.GetWaitingTilesInForm(After);
        if (!Waits.empty() && Scorer.CanDeclareRiichi(Self, After, Waits, Best.Discard.Tiles)) {
            if (Rules.WinOptions.MinRequiredHan > 1 && !Best.HasYaku) {
                // Do not count a hoped-for ippatsu, ura or dora toward a yaku minimum.
                Projection Trial(View, Rules);
                Trial.GameInfo.PlayerStates[Self].bRiichi = true;
                Trial.Transcript.push_back(*Riichi);
                auto Declared = Best;
                const auto Left = Unseen(G, Self, Rules.CommonOptions.WallTiles);
                ScoreWaits(Trial, Self, After, Left, Declared);
                if (!Declared.HasYaku)
                    return Best.Discard;
            }
            if (Policy != Style::Efficiency && PostponeRiichi(View, Self, Rules, After, Best))
                return Best.Discard;
            return *Riichi;
        }
    }
    const auto Timing = Rules.NoGame.KongDrawTiming(G, Self);
    const bool FourthOwn = G.PlayerStates[Self].Hand.CountKongs() == 3;
    if (Policy != Style::Efficiency && Timing != NoGameOptions::FourKongsTiming::Immediately &&
        (Timing == NoGameOptions::FourKongsTiming::Disabled || FourthOwn) &&
        std::none_of(G.PlayerStates.begin(), G.PlayerStates.end(),
                     [](const auto& P) { return P.bRiichi; })) {
        for (auto Type : {CallType::ConcealedKong, CallType::SemiOpenKong}) {
            if (auto Kong = First(Calls, Type)) {
                auto After = G.PlayerStates[Self].Hand;
                for (auto T : Kong->Tiles)
                    EraseSingle(After.PureHand, T);
                const int NumExposures = ExposureCount(After) + (Type == CallType::ConcealedKong);
                if (NumExposures <= 4 &&
                    Shanten(CountTiles(After.PureHand), NumExposures) <= Best.Hand.Shanten)
                    return *Kong;
            }
        }
    }
    return Best.Discard;
}

Frontend::Frontend(CommonMahjongPlayer& Player, int Seat, const RiichiMahjongOptions& Rules,
                   Style Policy, Weights Tuning)
    : View(Player), Self(Seat), Options(Rules), Strategy(Policy), Parameters(Tuning) {}

void Frontend::ProcessEvent(const FTranscriptEvent& E) {
    if (E.Type == Event::CallAnnouncement)
        return; // An opponent's announcement leaves our response window open.
    PreparedCall.reset();
    if (E.Type != Event::RevealDora && E.Type != Event::RevealUraDora &&
        E.Type != Event::RevealWinSnapshot)
        Ready = Command::None;
}
void Frontend::ProcessCommand(Command Next) {
    PreparedCall.reset();
    Ready = Next == Command::CancelReady ? Command::None : Next;
}
std::optional<FTranscriptEvent> Frontend::TakePass() {
    if (Ready != Command::ReadyForCall || PreparedCall)
        return {};
    PreparedCall = Decide(View, Self, Options, Strategy, Ready, Parameters);
    if (PreparedCall->Type == Event::Pass)
        return TakeAction();
    return {};
}
std::optional<FTranscriptEvent> Frontend::TakeAction() {
    if (PreparedCall) {
        Ready = Command::None;
        return std::exchange(PreparedCall, std::nullopt);
    }
    if (Ready == Command::None)
        return {};
    return Decide(View, Self, Options, Strategy, std::exchange(Ready, Command::None), Parameters);
}
} // namespace RiichiAI
