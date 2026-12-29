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

CommonMahjongMatch::OyaRepeat CommonMahjongMatch::CheckOyaRepeat(
    const FTranscriptEvent& Event) const {
    const auto OyaRepeat = Options.bIsOyaRepeatOptional ? OyaRepeat::Optional : OyaRepeat::Always;

    const auto& PlayerSeats = Game->GameInfo.CommonData.PlayerSeats;
    const int32 OyaPlayer =
        std::find(PlayerSeats.begin(), PlayerSeats.end(), 0) - PlayerSeats.begin();
    const bool bIsTop = IsPlayerTop(OyaPlayer, Event.ScoreChanges);

    std::vector<int32> Winners;
    std::vector<int32> Chonbos;
    for (const auto& Event : Game->Transcript) {
        if (Event.Type == TranscriptEventType::Win) {
            Winners.emplace_back(Event.Player);
        } else if (Event.Type == TranscriptEventType::Chonbo) {
            Chonbos.emplace_back(Event.Player);
        }
    }

    if (Event.Data[0] == static_cast<int32>(GameEndReason::Chonbo)) {
        if (std::find(Chonbos.begin(), Chonbos.end(), OyaPlayer) == Chonbos.end()) {
            return Options.bOyaRepeatsOnOtherChonbo ? OyaRepeat : OyaRepeat::Never;
        } else {
            return Options.bOyaRepeatsOnSelfChonbo ? OyaRepeat : OyaRepeat::Never;
        }
    }

    if (Event.Data[0] != static_cast<int32>(GameEndReason::Normal) &&
        Event.Data[0] != static_cast<int32>(GameEndReason::WallGame)) {

        return Options.bOyaRepeatsOnSpecialNoGame ? OyaRepeat : OyaRepeat::Never;
    }

    const auto CurOyaRepeatRequirement = Options.OyaRepeat[Game->GameInfo.CommonData.SetIndex - 1];
    if (CurOyaRepeatRequirement == CommonMahjongOptions::OyaRepeatOption::NoRepeat) {
        return OyaRepeat::Never;
    }

    if (Winners.empty()) {
        const bool bIsTenPai =
            std::find(Game->TenPaiDeclarations.begin(), Game->TenPaiDeclarations.end(),
                      OyaPlayer) != Game->TenPaiDeclarations.end();
        if (static_cast<int32>(CurOyaRepeatRequirement) >=
            static_cast<int32>(CommonMahjongOptions::OyaRepeatOption::WinAny)) {
            return Options.bIncrementRepeatOnNoWin ? OyaRepeat::Never_IncrementRepeat
                                                   : OyaRepeat::Never;
        }

        if (!bIsTenPai && CurOyaRepeatRequirement != CommonMahjongOptions::OyaRepeatOption::NoTen) {
            return Options.bIncrementRepeatOnNoTen ? OyaRepeat::Never_IncrementRepeat
                                                   : OyaRepeat::Never;
        }
        if (IsAllLast()) {
            if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::AlwaysIfTop &&
                bIsTop) {
                return OyaRepeat::Never;
            }
            if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::Optional ||
                (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::OptionalIfTop &&
                 bIsTop)) {
                return OyaRepeat::Optional;
            }
        }
        return OyaRepeat;
    }

    if (std::find(Winners.begin(), Winners.end(), OyaPlayer) == Winners.end()) {
        return OyaRepeat::Never;
    }

    auto MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::WinAny;
    if (Winners.size() == 1) {
        MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::SoleWinner;
    } else if (Winners[0] == OyaPlayer) {
        MaxSatisfiedOption = CommonMahjongOptions::OyaRepeatOption::WinFirst;
    }

    if (static_cast<int32>(CurOyaRepeatRequirement) > static_cast<int32>(MaxSatisfiedOption)) {
        return OyaRepeat::Never;
    }

    if (IsAllLast()) {
        if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::AlwaysIfTop && bIsTop) {
            return OyaRepeat::Never;
        }
        if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::Optional ||
            (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::OptionalIfTop &&
             bIsTop)) {
            return OyaRepeat::Optional;
        }
    }
    return OyaRepeat;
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

    const auto Repeat = CheckOyaRepeat(Event);
    Event.Data.emplace_back(static_cast<int32>(Repeat == OyaRepeat::Optional));

    Game->PublishEvent(Event);

    bWaitingForGameEndOk = true;
    RepeatType = Repeat;
}

void CommonMahjongMatch::EndMatch() {
    bMatchEnded = true;
    for (int32 Player = 0; Player < static_cast<int32>(Options.NumPlayers); ++Player) {
        System.Server->SendEvent(Player, {.Type = TranscriptEventType::MatchEnd});
    }
}

void CommonMahjongMatch::ProcessGameEnd(OyaRepeat Repeat) {
    bWaitingForGameEndOk = false;
    GameEndOkPlayers.clear();

    const auto MatchEnd = ShouldMatchEnd();
    MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = Game->GameInfo.CommonData,
        .Transcript = std::move(Game->Transcript),
        .FullTranscript = std::move(Game->FullTranscript),
    });
    if (MatchEnd == MatchEnd::Always ||
        (MatchEnd == MatchEnd::IfNoRepeat &&
         (Repeat == OyaRepeat::Never || Repeat == OyaRepeat::Never_IncrementRepeat))) {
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
    if (Repeat == OyaRepeat::Always) {
        ++GameInfo.CommonData.GameRepeatIndex;
    } else {
        ++GameInfo.CommonData.GameIndex;
        if (GameInfo.CommonData.GameIndex > Options.NumGamesPerSet) {
            GameInfo.CommonData.GameIndex = 1;
            ++GameInfo.CommonData.SetIndex;
        }

        if (Repeat == OyaRepeat::Never_IncrementRepeat) {
            ++GameInfo.CommonData.GameRepeatIndex;
        } else {
            GameInfo.CommonData.GameRepeatIndex = 0;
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
    if (Options.SeatChange == CommonMahjongOptions::GameSeatChange::Rotation) {
        for (auto& Seat : Seats) {
            Seat = (Seat + Seats.size() - 1) % Seats.size();
        }
        return;
    }

    const auto& LastTranscript = MatchTranscript.back().Transcript;
    int32 FirstWinner = -1;
    for (const auto& Event : LastTranscript) {
        if (Event.Type == TranscriptEventType::Win) {
            FirstWinner = Event.Player;
            break;
        }
    }
    if (FirstWinner == -1) {
        // Do not rotate seat if there's no first winner?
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

    if (Game->GameInfo.CommonData.PlayerSeats[Event.Player] == 0 &&
        RepeatType == OyaRepeat::Optional) {
        if (Event.Data.size() != 1) {
            return false;
        }
        RepeatType = Event.Data[0] == 1 ? OyaRepeat::Always : OyaRepeat::Never;
    }
    GameEndOkPlayers.emplace(Event.Player);

    if (GameEndOkPlayers.size() == Game->GameInfo.PlayerStates.size()) {
        ProcessGameEnd(RepeatType);
    }
    return true;
}
