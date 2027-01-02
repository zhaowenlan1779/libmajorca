// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <spdlog/fmt/ranges.h>
#include <spdlog/spdlog.h>
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"

CommonMahjongMatch::CommonMahjongMatch(MahjongServerSystem& InSystem,
                                       CommonMahjongOptions InOptions)
    : System(InSystem), Options(std::move(InOptions)) {}
CommonMahjongMatch::~CommonMahjongMatch() = default;

bool CommonMahjongMatch::IsPlayerTop(int32 Player,
                                     const std::vector<int32>& PendingScores) const {
    const auto& PlayerStates = Game->GameInfo.PlayerPersistentStates;
    // Wall payments are applied when GameEnd is published, after the repeat decision.
    const auto Score = [&](std::size_t i) {
        return PlayerStates[i].Score + (PendingScores.empty() ? 0 : PendingScores[i]);
    };
    for (std::size_t i = 0; i < PlayerStates.size(); ++i) {
        if (Options.RanksAhead(Score(i), StartingSeats[i], Score(Player), StartingSeats[Player])) {
            return false;
        }
    }
    return !Options.bRequireTargetForDealerStop || Score(Player) >= Options.TopMinScore;
}

CommonMahjongMatch::OyaDecision CommonMahjongMatch::CheckOyaRepeat(
    const FTranscriptEvent& Event) const {
    const int32 OyaPlayer = Game->GetStartingPlayer();
    const auto Reason = static_cast<GameEndReason>(Event.Data.front());
    if (Reason != GameEndReason::Normal && Reason != GameEndReason::WallGame) {
        auto Action = Options.AfterNoGame;
        if (Reason == GameEndReason::Chonbo) {
            const bool DealerPenalized = std::any_of(
                Game->Transcript.begin(), Game->Transcript.end(), [OyaPlayer](const auto& E) {
                    return E.Type == TranscriptEventType::Chonbo && E.Player == OyaPlayer;
                });
            Action = DealerPenalized ? Options.AfterOyaChonbo : Options.AfterOtherChonbo;
        }
        OyaDecision Decision{Action};
        Decision.Optional = Options.bIsOyaRepeatOptional && Decision.Repeats();
        return Decision;
    }

    const OyaDecision Repeat{Deal::RepeatIncrement, Options.bIsOyaRepeatOptional};
    const bool bIsTop = IsPlayerTop(OyaPlayer, Event.ScoreChanges);
    auto Winners = Game->WallGameWinners;
    for (const auto& E : Game->Transcript) {
        if (E.Type == TranscriptEventType::Win)
            Winners.emplace_back(E.Player);
    }

    const auto CurOyaRepeatRequirement = Options.OyaRepeat[Game->GameInfo.CommonData.SetIndex - 1];
    if (CurOyaRepeatRequirement == CommonMahjongOptions::OyaRepeatOption::NoRepeat) {
        return {Deal::AdvanceReset};
    }

    if (Winners.empty()) {
        const bool bIsTenPai =
            std::find(Game->TenPaiDeclarations.begin(), Game->TenPaiDeclarations.end(),
                      OyaPlayer) != Game->TenPaiDeclarations.end();
        if (static_cast<int32>(CurOyaRepeatRequirement) >=
            static_cast<int32>(CommonMahjongOptions::OyaRepeatOption::WinAny)) {
            return {Options.bIncrementRepeatOnNoWin ? Deal::AdvanceIncrement : Deal::AdvanceReset};
        }

        if (!bIsTenPai && CurOyaRepeatRequirement != CommonMahjongOptions::OyaRepeatOption::NoTen) {
            return {Options.bIncrementRepeatOnNoTen ? Deal::AdvanceIncrement : Deal::AdvanceReset};
        }
        if (IsAllLast()) {
            if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::AlwaysIfTop &&
                bIsTop) {
                return {Deal::AdvanceReset};
            }
            if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::Optional ||
                (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::OptionalIfTop &&
                 bIsTop)) {
                return {Deal::RepeatIncrement, true};
            }
        }
        return Repeat;
    }

    if (std::find(Winners.begin(), Winners.end(), OyaPlayer) == Winners.end()) {
        return {Deal::AdvanceReset};
    }

    auto MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::WinAny;
    if (Winners.size() == 1) {
        MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::SoleWinner;
    } else if (Winners[0] == OyaPlayer) {
        MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::WinFirst;
    }

    if (static_cast<int32>(CurOyaRepeatRequirement) > static_cast<int32>(MaxSatisfiedOption)) {
        return {Deal::AdvanceReset};
    }

    if (IsAllLast()) {
        if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::AlwaysIfTop && bIsTop) {
            return {Deal::AdvanceReset};
        }
        if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::Optional ||
            (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::OptionalIfTop &&
             bIsTop)) {
            return {Deal::RepeatIncrement, true};
        }
    }
    return Repeat;
}

CommonMahjongMatch::MatchEnd CommonMahjongMatch::ShouldMatchEnd() const {
    bool bHasMetTopMinScore = false;
    for (const auto& PlayerState : Game->GameInfo.PlayerPersistentStates) {
        if (PlayerState.Score < Options.MinScore || PlayerState.Score > Options.MaxScore) {
            return MatchEnd::Always;
        }
        if (PlayerState.Score >= Options.TopMinScore) {
            bHasMetTopMinScore = true;
        }
    }

    if (Game->GameInfo.CommonData.SetIndex == Options.MaxNumSets &&
        Game->GameInfo.CommonData.GameIndex >= Options.NumGamesPerSet) {
        return MatchEnd::IfNoRepeat;
    }
    if (IsAllLast() && bHasMetTopMinScore) {
        return MatchEnd::IfNoRepeat;
    }
    return MatchEnd::Never;
}

bool CommonMahjongMatch::IsAllLast() const {
    const auto& CommonData = Game->GameInfo.CommonData;
    return CommonData.SetIndex > Options.RegularNumSets ||
           (CommonData.SetIndex == Options.RegularNumSets &&
            CommonData.GameIndex >= Options.NumGamesPerSet);
}

void CommonMahjongMatch::OnGameEnd(FTranscriptEvent Event) {
    Game->RevealWinSnapshots();

    PendingDecision = CheckOyaRepeat(Event);
    // GameEnd carries the reason, repeat prompt flag, then any wall awardees.
    Event.Data.insert(Event.Data.begin() + 1, static_cast<int32>(PendingDecision.Optional));

    if (Options.bRevealAllHandsAtGameEnd)
        for (std::size_t P = 0; P < Options.NumPlayers; ++P)
            Game->RevealHand(static_cast<int32>(P));
    Game->PublishEvent(Event);

    bWaitingForGameEndOk = true;
}

// Distribute indivisible points in opening seat order without losing any to rounding.
static int32 Share(int32 Total, int32 Count, int32 Index) {
    const auto Remainder = Total % Count;
    return Total / Count + (Index < Remainder) - (Index < -Remainder);
}

void CommonMahjongMatch::EndMatch() {
    bMatchEnded = true;
    const auto& Info = Game->GameInfo;
    const auto Score = [&](int32 P) { return Info.PlayerPersistentStates[P].Score; };
    std::vector<int32> Order(Options.NumPlayers);
    for (int32 P = 0; P < static_cast<int32>(Order.size()); ++P)
        Order[StartingSeats[P]] = P;
    std::stable_sort(Order.begin(), Order.end(), [&](int32 A, int32 B) {
        return Options.RanksAhead(Score(A), StartingSeats[A], Score(B), StartingSeats[B]);
    });
    FTranscriptEvent End{.Type = TranscriptEventType::MatchEnd};
    const auto Deposits = Options.bAwardFinalDeposits ? Info.CommonData.RiichiAmount : 0;
    if (Deposits)
        End.ScoreChanges.resize(Order.size());
    const bool HasBonuses = Options.PlacementBonus.size() == Order.size();
    const auto Oka = static_cast<int32>(Order.size()) * Options.ReturnScore -
                     std::accumulate(Options.StartScore.begin(), Options.StartScore.end(), 0);
    // Determine tied places before awarding deposits, including any rounding remainder.
    for (std::size_t I = 0, J; I < Order.size(); I = J) {
        J = I + 1;
        while (Options.Ties == CommonMahjongOptions::TiePolicy::SplitTies && J < Order.size() &&
               Score(Order[J]) == Score(Order[I]))
            ++J;
        if (I == 0 && Deposits) {
            for (auto K = I; K < J; ++K)
                End.ScoreChanges[Order[K]] = Share(Deposits, J - I, K - I);
        }
        if (!HasBonuses)
            break;
        const auto Bonus = std::accumulate(Options.PlacementBonus.begin() + I,
                                           Options.PlacementBonus.begin() + J, I == 0 ? Oka : 0);
        for (auto K = I; K < J; ++K) {
            const auto P = Order[K];
            const auto Final = Score(P) + (Deposits ? End.ScoreChanges[P] : 0);
            End.Data.insert(End.Data.end(), {P, Final - Options.ReturnScore + Share(Bonus, J - I, K - I)});
        }
    }
    Game->RecordEventAndScore(End);
    for (int32 Player = 0; Player < static_cast<int32>(Options.NumPlayers); ++Player) {
        System.Server->SendEvent(Player, End);
    }
}

void CommonMahjongMatch::ProcessGameEnd(OyaDecision Decision) {
    bWaitingForGameEndOk = false;
    GameEndOkPlayers.clear();

    const auto MatchEnd = ShouldMatchEnd();
    MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = Game->GameInfo.CommonData,
        .Transcript = std::move(Game->Transcript),
        .FullTranscript = std::move(Game->FullTranscript),
    });
    if (MatchEnd == MatchEnd::Always || (MatchEnd == MatchEnd::IfNoRepeat && !Decision.Repeats())) {
        EndMatch();
        return;
    }

    FGameInfo GameInfo{
        .CommonData = std::move(Game->GameInfo.CommonData),
        .TotalNumTiles = static_cast<int32>(Options.WallTiles.size()),
        .PlayerPersistentStates = std::move(Game->GameInfo.PlayerPersistentStates),
    };
    GameInfo.PlayerStates.resize(Game->GameInfo.PlayerStates.size());

    ++GameInfo.CommonData.TotalGameIndex;
    if (Decision.Action == Deal::AdvanceReset) {
        GameInfo.CommonData.GameRepeatIndex = 0;
    } else if (Decision.Action != Deal::RepeatUnchanged) {
        ++GameInfo.CommonData.GameRepeatIndex;
    }
    if (!Decision.Repeats()) {
        ++GameInfo.CommonData.GameIndex;
        if (GameInfo.CommonData.GameIndex > Options.NumGamesPerSet) {
            GameInfo.CommonData.GameIndex = 1;
            ++GameInfo.CommonData.SetIndex;
        }

        RotatePlayerSeats(GameInfo.CommonData.PlayerSeats);
    }
    CreateGame(std::move(GameInfo));
    Game->OnGameStart();
}

void CommonMahjongMatch::StartMatch() {
    std::vector<int32> PlayerSeats(Options.NumPlayers);
    std::iota(PlayerSeats.begin(), PlayerSeats.end(), 0);

    Gen.seed(Options.Seed ? *Options.Seed : std::random_device{}());
    std::shuffle(PlayerSeats.begin(), PlayerSeats.end(), Gen);
    BeginMatch(1, std::move(PlayerSeats));
}

void CommonMahjongMatch::StartCycle(int32 Wind, std::vector<int32> Seats) {
    auto Sorted = Seats;
    std::sort(Sorted.begin(), Sorted.end());
    if (Options.NumPlayers != 4 || Sorted != std::vector<int32>{0, 1, 2, 3} ||
        Wind < 1 || Wind > 4 || Options.OyaRepeat.size() < static_cast<std::size_t>(Wind))
        throw std::invalid_argument("Invalid cycle wind or seats");
    Options.RegularNumSets = Options.MaxNumSets = Wind;
    Gen.seed(Options.Seed ? *Options.Seed : std::random_device{}());
    BeginMatch(Wind, std::move(Seats));
}

void CommonMahjongMatch::BeginMatch(int32 Wind, std::vector<int32> PlayerSeats) {
    bMatchEnded = false;
    bWaitingForGameEndOk = false;
    GameEndOkPlayers.clear();
    MatchTranscript.clear();
    StartingSeats = PlayerSeats;

    SPDLOG_INFO("Starting match, player seats={}", fmt::join(PlayerSeats, ", "));

    FGameInfo GameInfo{
        .CommonData =
            {
                .SetIndex = Wind,
                .PlayerSeats = std::move(PlayerSeats),
            },
        .TotalNumTiles = static_cast<int32>(Options.WallTiles.size()),
    };
    GameInfo.PlayerStates.resize(Options.NumPlayers);
    GameInfo.PlayerPersistentStates.resize(Options.NumPlayers);
    for (std::size_t i = 0; i < GameInfo.PlayerPersistentStates.size(); ++i) {
        GameInfo.PlayerPersistentStates[i].Score = Options.StartScore[i];
    }

    CreateGame(std::move(GameInfo));
    Game->OnGameStart();
}

void CommonMahjongMatch::RotatePlayerSeats(std::vector<int32>& Seats) const {
    using SeatChange = CommonMahjongOptions::GameSeatChange;
    const auto& Events = MatchTranscript.back().Transcript;
    const auto Reason = static_cast<GameEndReason>(Events.back().Data.front());
    // A special draw or Chonbo configured to advance always passes to the next seat.
    int32 Offset = 1;
    if (Options.SeatChange != SeatChange::Rotation &&
        (Reason == GameEndReason::Normal || Reason == GameEndReason::WallGame)) {
        const auto IsWin = [](const auto& E) { return E.Type == TranscriptEventType::Win; };
        const auto First = std::find_if(Events.begin(), Events.end(), IsWin);
        if (First == Events.end())
            return;

        int32 Dealer = First->Player;
        if (Options.SeatChange == SeatChange::FirstWinnerOrDiscarderOnMultiRon) {
            // Only a tie for the first win matters, even if play continues.
            const auto Second = std::find_if(First + 1, Events.end(), IsWin);
            if (Second != Events.end() && Second->WinSourceIndex == First->WinSourceIndex) {
                const auto Source = First->CheckedWinSourceIndex(First - Events.begin());
                Dealer = Events[Source].Player;
            }
        }
        Offset = Seats[Dealer];
    }

    for (auto& Seat : Seats) {
        Seat = (Seat - Offset + Seats.size()) % Seats.size();
    }
}

bool CommonMahjongMatch::ProcessInput(int32 Player, FTranscriptEvent Event) {
    if (!Game || bMatchEnded || Event.Player != Player || Player < 0 ||
        static_cast<std::size_t>(Player) >= Game->GameInfo.PlayerStates.size()) {
        return false;
    }

    if (bWaitingForGameEndOk) {
        if (Event.Type != TranscriptEventType::GameEndOk) {
            return false;
        }
        return HandleGameEndOk(Event);
    }

    return Game->ProcessInput(Player, std::move(Event));
}

bool CommonMahjongMatch::HandleGameEndOk(const FTranscriptEvent& Event) {
    if (GameEndOkPlayers.count(Event.Player) || !Event.Tiles.empty() || Event.Data.size() > 1 ||
        (!Event.Data.empty() && Event.Data[0] != 0 && Event.Data[0] != 1)) {
        return false;
    }

    if (Game->GameInfo.CommonData.PlayerSeats[Event.Player] == 0 && PendingDecision.Optional) {
        if (Event.Data.size() != 1) {
            return false;
        }
        if (Event.Data[0] == 0) {
            PendingDecision.Action =
                Options.bIncrementRepeatOnDecline ? Deal::AdvanceIncrement : Deal::AdvanceReset;
        }
        PendingDecision.Optional = false;
    }
    GameEndOkPlayers.emplace(Event.Player);

    if (GameEndOkPlayers.size() == Game->GameInfo.PlayerStates.size()) {
        ProcessGameEnd(PendingDecision);
    }
    return true;
}
