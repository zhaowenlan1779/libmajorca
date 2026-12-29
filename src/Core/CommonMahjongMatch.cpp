// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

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
        if (static_cast<int32>(i) == Player) {
            continue;
        }
        if (Score(i) > Score(Player)) {
            return false;
        }
        if (Score(i) == Score(Player) &&
            (!Options.bTopGoesToFirstPlayer || static_cast<int32>(i) < Player)) {
            return false;
        }
    }
    return true;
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
    std::vector<int32> Winners;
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
    Event.Data.emplace_back(static_cast<int32>(PendingDecision.Optional));

    Game->PublishEvent(Event);

    bWaitingForGameEndOk = true;
}

void CommonMahjongMatch::EndMatch() {
    bMatchEnded = true;
    for (int32 Player = 0; Player < static_cast<int32>(Options.NumPlayers); ++Player) {
        System.Server->SendEvent(Player, {.Type = TranscriptEventType::MatchEnd});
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

    bMatchEnded = false;
    bWaitingForGameEndOk = false;
    GameEndOkPlayers.clear();
    MatchTranscript.clear();
    Gen.seed(Options.Seed ? *Options.Seed : std::random_device{}());
    std::shuffle(PlayerSeats.begin(), PlayerSeats.end(), Gen);

    SPDLOG_INFO("Starting match, player seats={}", fmt::join(PlayerSeats, ", "));

    FGameInfo GameInfo{
        .CommonData =
            {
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
    const auto& LastTranscript = MatchTranscript.back().Transcript;
    const auto Reason = static_cast<GameEndReason>(LastTranscript.back().Data.front());
    // A special draw or Chonbo configured to advance always passes to the next seat.
    if (Options.SeatChange == CommonMahjongOptions::GameSeatChange::Rotation ||
        (Reason != GameEndReason::Normal && Reason != GameEndReason::WallGame)) {
        for (auto& Seat : Seats) {
            Seat = (Seat + Seats.size() - 1) % Seats.size();
        }
        return;
    }

    int32 FirstWinner = -1;
    for (const auto& Event : LastTranscript) {
        if (Event.Type == TranscriptEventType::Win) {
            FirstWinner = Event.Player;
            break;
        }
    }
    if (FirstWinner == -1) {
        return;
    }

    const int32 Offset = Seats[FirstWinner];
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
