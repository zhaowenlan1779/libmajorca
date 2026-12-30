#include "AI/SichuanAI.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/Patterns/SichuanPatterns.h"
#include "Core/WinMatcher/RiichiShanten.h"

namespace SichuanAI {
namespace {
using namespace RiichiHand;
using Rules = SichuanMahjongOptions;
using Event = TranscriptEventType;
using Suits = std::array<int, 3>;

struct Table {
    const Weights& Tuning;
    Counts Unseen{};
    Suits Excluded{};
    Suits Exposed{};
    int Opponents = 0;
    int Active = 0;
    int Partner;
    int Remaining;

    Table(const CommonMahjongPlayer& View, int P, const Counts& Held, const Weights& Tuning,
          const Rules& Config)
        : Tuning(Tuning), Partner(Config.Partner(View.GameInfo.CommonData, P)),
          Remaining(View.GetNumRemainingTiles()) {
        for (int I = 0; I < 27; ++I)
            Unseen[I] = 4 - Held[I];
        const auto& Players = View.GameInfo.PlayerStates;
        for (int Other = 0; Other < static_cast<int>(Players.size()); ++Other) {
            const auto& State = Players[Other];
            if (!State.bSkipped)
                ++Active;
            if (Other != P && Other != Partner && !State.bSkipped) {
                ++Opponents;
                if (State.ExcludeSuit >= 0)
                    ++Excluded[State.ExcludeSuit];
            }
            // A claimed discard is already counted in the exposure.
            const auto& River = State.Discards;
            for (std::size_t I = 0; I < River.Tiles.size(); ++I)
                if (River.TileOrientations[I] != TileOrientation::Taken)
                    --Unseen[Index(River.Tiles[I])];
            for (const auto& Set : State.Hand.Exposures) {
                if (Other == P)
                    ++Exposed[static_cast<int>(Set.Tiles.front().Suit)];
                for (auto Tile : Set.Tiles)
                    --Unseen[Index(Tile)];
            }
        }
    }

    int Danger(int I) const {
        const int Threats = Opponents - Excluded[I / 9];
        // Three other copies still unaccounted for can be a concealed pung.
        // Even a fourth visible copy can still complete a sequence.
        const int Risk = 1 + Unseen[I] + (Unseen[I] == 3 && Remaining > 0 ? 3 : 0);
        return Threats * Risk * (Remaining <= 12 ? 3 : Remaining <= 24 ? 2 : 1) / 2;
    }
};

int Distance(const Counts& Hand, int Exposed) {
    int Best = Shanten(Hand, Exposed);
    if (!Exposed) {
        // Sichuan allows a quad to supply two pairs.
        int Pairs = 0;
        for (int N : Hand)
            Pairs += N / 2;
        Best = std::min(Best, 6 - Pairs);
    }
    return Best;
}

double Value(Counts Hand, const Suits& Exposed, int Void, const Table& Board) {
    int ToClear = 0;
    if (Void >= 0) {
        const auto First = Hand.begin() + 9 * Void;
        ToClear = std::accumulate(First, First + 9, 0);
        std::fill_n(First, 9, 0);
    }
    const int Sets = std::accumulate(Exposed.begin(), Exposed.end(), 0);
    const int Steps = std::max(Distance(Hand, Sets), ToClear);
    // Retain tenpai even when a different discard looks considerably safer.
    double Score = -100 * Steps + (Steps == 0 ? 200 : 0);
    // A flower pig pays even with a safe discard. Budget two spare turns
    // for skipped draws and drawing back into the suit we need to clear.
    if (ToClear && Board.Tuning.Clear > 0) {
        const int Turns = Board.Remaining / Board.Active;
        const int Shortfall = std::max(0, ToClear + 2 - Turns);
        Score -= Board.Tuning.Clear * (8 * ToClear + 400 * Shortfall);
    }
    int PairValue = 0;
    for (int S = 0; S < 3; ++S) {
        int Total = 3 * Exposed[S];
        const int Supply = Board.Excluded[S];
        for (int I = 9 * S; I < 9 * S + 9; ++I) {
            const int N = Hand[I];
            if (!N)
                continue;
            Total += N;
            if (N >= 2)
                PairValue += 6 + std::min(Board.Unseen[I], 2) * (2 + Supply);
            if (N >= 3)
                PairValue += 7 + (Board.Unseen[I] ? 5 + Supply : 0);
            if (N == 4)
                PairValue += 6;
            if (I % 9 < 8 && Hand[I + 1])
                Score += 4;
            if (I % 9 < 7 && Hand[I + 2])
                Score += 2;
        }
        // As we approach tenpai, require a correspondingly closer flush.
        // A mixed hand already in tenpai cannot win as a flush on this wait.
        if (Exposed[S] == Sets && Total >= std::max(7, 13 - 2 * Steps))
            Score += Board.Tuning.Flush * (Total - 6) * (2 + 3 * Supply);
    }
    // Compare tenpai shapes by copies still unaccounted for. The discard
    // stays visible, so it doesn't return to the pool of available tiles.
    if (Steps == 0 && Board.Tuning.Wait > 0 &&
        std::accumulate(Hand.begin(), Hand.end(), 3 * Sets) == 13) {
        int Outs = 0;
        for (int I = 0; I < 27; ++I) {
            if (I / 9 == Void || Board.Unseen[I] <= 0)
                continue;
            ++Hand[I];
            if (Distance(Hand, Sets) == -1)
                Outs += Board.Unseen[I];
            --Hand[I];
        }
        Score += Board.Tuning.Wait * std::min(Outs, 12) * std::min(1.0, Board.Remaining / 12.0);
    }
    return Score + Board.Tuning.Pairs * PairValue;
}

// Greedily remove the least useful tile, recomputing connections after
// each removal. Compare just one proposed exchange per eligible suit.
std::optional<FTranscriptEvent> Exchange(const FHand& Hand, int P, const Counts& Held,
                                         const CharlestonRoundOptions& Options,
                                         const Table& Board) {
    std::optional<FTranscriptEvent> Best;
    double BestValue = std::numeric_limits<double>::lowest();
    for (int S = 0; S < (Options.bSameSuit ? 3 : 1); ++S) {
        auto After = Held;
        FTranscriptEvent E{.Type = Event::CharlestonDiscard, .Player = P};
        for (int N = 0; N < Options.ExchangeCount; ++N) {
            int Lowest = 100, Drop = -1;
            for (int I = 0; I < 27; ++I) {
                if (!After[I] || (Options.bSameSuit && I / 9 != S))
                    continue;
                int Keep = 7 * (After[I] - 1);
                for (int D : {-2, -1, 1, 2})
                    if (I % 9 + D >= 0 && I % 9 + D < 9 && After[I + D])
                        Keep += std::abs(D) == 1 ? 3 : 1;
                if (Keep < Lowest) {
                    Lowest = Keep;
                    Drop = I;
                }
            }
            if (Drop < 0)
                break;
            --After[Drop];
        }
        auto Keep = After;
        for (auto Tile : Hand.PureHand) {
            const int I = Index(Tile);
            if (Keep[I] > 0)
                --Keep[I];
            else
                E.Tiles.push_back(Tile);
        }
        if (static_cast<int>(E.Tiles.size()) != Options.ExchangeCount)
            continue;
        const double Score = Value(After, {}, -1, Board);
        if (Score > BestValue) {
            BestValue = Score;
            Best = std::move(E);
        }
    }
    return Best;
}

// Estimate the chance of seeing at least one out in a limited number of draws.
double Chance(int Outs, int Unknown, int Draws) {
    double Miss = 1;
    for (int I = 0; I < Draws && Unknown > 0; ++I, --Unknown)
        Miss *= std::max(0, Unknown - Outs) / double(Unknown);
    return 1 - Miss;
}

bool PassRon(const CommonMahjongPlayer& View, int P, const Counts& Held, const Table& Board,
             const Rules& Config) {
    if (Board.Partner >= 0) {
        if (View.GameInfo.PlayerStates[Board.Partner].bSkipped)
            return false; // Finish the deal before another opponent can score.
        if (View.Transcript.back().Player == Board.Partner) {
            // A partner's discard pays nothing. Do not rob their added kong.
            return View.Transcript.back().Type != Event::Discard || Board.Remaining >= Board.Active;
        }
    }
    if (!Board.Tuning.PassRon || Board.Remaining < 18 || Board.Opponents < 2 ||
        View.Transcript.back().Type != Event::Discard)
        return false;
    const auto& Matcher = View.GetWinMatcher();
    const auto Ron = Matcher.ScoreWin(P);
    if (!Ron)
        return false;
    for (const auto& Pattern : Ron->Patterns)
        if (Pattern.PatternId == ToPatternID(SichuanPattern::KongDealIn) ||
            Pattern.PatternId == ToPatternID(SichuanPattern::EarthlyWin))
            return false; // The immediate bonus and any kong transfer can expire.

    const auto& State = View.GameInfo.PlayerStates[P];
    int Outs = 0;
    Counts Winning{};
    double DrawPoints = 0;
    for (auto Tile : Matcher.GetWaitingTilesInForm(State.Hand)) {
        const int Left = Board.Unseen[Index(Tile)];
        if (Left <= 0 || static_cast<int>(Tile.Suit) == State.ExcludeSuit)
            continue;
        auto Hand = State.Hand;
        Hand.PureHand.push_back(Tile);
        SortHand(Hand);
        const auto Win = Matcher.ScoreWin(P, Hand, Tile);
        if (!Win)
            continue;
        const bool ExtraHan = Config.SelfDraw == Rules::Tsumo::ExtraHan;
        const int Payment =
            ExtraHan ? 1 << std::min(Config.MaxHan, Win->Han + 1) : Win->BaseScore + 1;
        Winning[Index(Tile)] = 1;
        Outs += Left;
        DrawPoints += Left * double(Payment) * Board.Opponents;
    }
    if (Outs < 4)
        return false;

    // Discount later opportunities as rivals go out. A missed-Ron restriction
    // also removes opportunities before our next draw.
    const int Unknown = std::accumulate(Board.Unseen.begin(), Board.Unseen.end(), 0);
    const int Draws = std::min(9, Board.Remaining / Board.Active);
    const double Self = Chance(Outs, Unknown, Draws);
    int Offers = Draws * Board.Opponents / 3;
    if (Config.HuriTen != Rules::RecentRound::Disabled)
        Offers = std::max(0, Offers - 1);
    const double LaterRon = (1 - Self) * Chance(Outs, Unknown, Offers);
    double Continuation = Self * DrawPoints / Outs + LaterRon * Ron->BaseScore;
    for (int I = 0; I < 27; ++I)
        if (Held[I] == 3 && Board.Unseen[I] == 1 && !Winning[I])
            Continuation += Chance(1, Unknown, Draws) * Config.ConcealedKong * Board.Opponents;
    // Require a margin for deal-in risk and losing payers to earlier wins.
    return Board.Tuning.PassRon * Continuation > 1.55 * Ron->BaseScore + .5;
}
} // namespace

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer& View, int32 P,
                                       MahjongFrontend::Command Cmd, const Rules& Config,
                                       const Weights& Tuning) {
    using Command = MahjongFrontend::Command;
    if (Cmd == Command::None || Cmd == Command::CancelReady)
        return {};
    if (Cmd == Command::ReadyForGameEnd)
        return FTranscriptEvent{.Type = Event::GameEndOk, .Player = P};
    const auto& State = View.GameInfo.PlayerStates[P];
    const auto& Hand = State.Hand;
    const auto Held = CountTiles(Hand.PureHand);
    const Table Board(View, P, Held, Tuning, Config);
    if (Cmd == Command::ReadyForExchange) {
        const auto Options = View.GetExchangeOptions(P);
        return Options ? Exchange(Hand, P, Held, *Options, Board) : std::nullopt;
    }

    double Best = std::numeric_limits<double>::lowest();
    std::optional<FTranscriptEvent> Action;
    auto Consider = [&](const FTranscriptEvent& E, double Score) {
        if (Score > Best) {
            Best = Score;
            Action = E;
        }
    };
    if (Cmd == Command::ReadyForSuit) {
        for (const auto& E : View.GetCharlestonChoices(P))
            Consider(E, Value(Held, {}, E.Data.front(), Board));
        return Action;
    }
    const auto Calls = View.GetAllowedCalls();
    for (const auto& [Type, Choices] : Calls) {
        if (Type == CallType::Ron && PassRon(View, P, Held, Board, Config))
            return FTranscriptEvent{.Type = Event::Pass, .Player = P};
        if (IsWinDeclaration(Type))
            return Choices.Calls.front().Event;
    }

    int Void = State.ExcludeSuit;
    if (Void < 0) {
        double Highest = std::numeric_limits<double>::lowest();
        for (int S = 0; S < 3; ++S) {
            if (Board.Exposed[S])
                continue;
            const double Score = Value(Held, Board.Exposed, S, Board);
            if (Score > Highest) {
                Highest = Score;
                Void = S;
            }
        }
    }
    const auto DiscardValue = [&](Counts After, const Suits& Sets, int I) {
        --After[I];
        return Value(After, Sets, Void, Board) + (I / 9 == Void ? 2 : 0) -
               Tuning.Caution * Board.Danger(I);
    };
    if (Cmd == Command::ReadyForCall) {
        Consider({.Type = Event::Pass, .Player = P}, Value(Held, Board.Exposed, Void, Board));
    } else {
        for (const auto& D : View.GetValidDiscards(P))
            Consider(D.Event, DiscardValue(Held, Board.Exposed, Index(D.Event.Tiles.front())));
    }

    for (const auto& [Type, Choices] : Calls) {
        for (const auto& Choice : Choices.Calls) {
            const auto& E = Choice.Event;
            const int I = Index(E.Tiles.front());
            if (I / 9 == Void)
                continue;
            auto After = Held;
            auto Sets = Board.Exposed;
            if (Type == CallType::Pung) {
                After[I] -= 2;
                ++Sets[I / 9];
                for (int J = 0; J < 27; ++J) {
                    if (!After[J])
                        continue;
                    if (Config.bRequireExcludedSuitFirst && State.ExcludeSuit >= 0 &&
                        J / 9 != Void &&
                        std::any_of(After.begin() + 9 * Void, After.begin() + 9 * Void + 9,
                                    [](int N) { return N > 0; }))
                        continue;
                    const int Upgrade = Board.Unseen[I] > 0 && Config.AddedKong > 0 ? 5 : 0;
                    Consider(E, DiscardValue(After, Sets, J) + Tuning.Pung * (8 + Upgrade));
                }
            } else if (IsKongCall(Type)) {
                const bool Added = Type == CallType::SemiOpenKong;
                After[I] -= Added ? 1 : Type == CallType::OpenKong ? 3 : 4;
                if (!Added)
                    ++Sets[I / 9];
                int Points = Config.OpenKong;
                if (Added) {
                    const auto Draw = View.GetLastPickedTiles();
                    const bool Immediate =
                        std::find(Draw.begin(), Draw.end(), E.Tiles[0]) != Draw.end();
                    Points =
                        (Immediate ? Config.AddedKong : Config.DelayedAddedKong) * Board.Opponents;
                } else if (Type == CallType::ConcealedKong) {
                    Points = Config.ConcealedKong * Board.Opponents;
                } else if (Board.Partner >= 0 && View.Transcript.back().Player == Board.Partner) {
                    Points = 0;
                }
                Consider(E, Value(After, Sets, Void, Board) + 23 + 4 * std::min(Points, 8));
            }
        }
    }
    return Action;
}
} // namespace SichuanAI
