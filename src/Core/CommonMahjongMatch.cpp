// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"

CommonMahjongMatch::CommonMahjongMatch(MahjongServerSystem& InSystem,
                                       CommonMahjongOptions InOptions)
    : System(InSystem), Options(std::move(InOptions)) {}
CommonMahjongMatch::~CommonMahjongMatch() = default;

bool CommonMahjongMatch::IsPlayerTop(int32 Player) const {
    const auto& PlayerStates = Game->GameInfo.PlayerPersistentStates;
    for (std::size_t i = 0; i < PlayerStates.size(); ++i) {
        if (static_cast<int32>(i) == Player) {
            continue;
        }
        if (PlayerStates[i].Score > PlayerStates[Player].Score) {
            return false;
        }
        if (PlayerStates[i].Score == PlayerStates[Player].Score &&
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
    const bool bIsTop = IsPlayerTop(OyaPlayer);

    std::vector<int32> Winners;
    std::vector<int32> Chonbos;
    for (const auto& Event : Game->Transcript) {
        if (Event.Type == TranscriptEventType::Win) {
            Winners.emplace_back(Event.Player);
        } else if (Event.Type == TranscriptEventType::Chonbo) {
            Chonbos.emplace_back(Event.Player);
        }
    }

    if (Event.Data[0] == static_cast<int32>(NewGameReason::Chonbo)) {
        if (std::find(Chonbos.begin(), Chonbos.end(), OyaPlayer) == Chonbos.end()) {
            return Options.bOyaRepeatsOnOtherChonbo ? OyaRepeat : OyaRepeat::Never;
        } else {
            return Options.bOyaRepeatsOnSelfChonbo ? OyaRepeat : OyaRepeat::Never;
        }
    }

    if (Event.Data[0] != static_cast<int32>(NewGameReason::Normal) &&
        Event.Data[0] != static_cast<int32>(NewGameReason::WallGame)) {

        return Options.bOyaRepeatsOnSpecialNoGame ? OyaRepeat : OyaRepeat::Never;
    }

    const auto CurOyaRepeatRequirement = Options.OyaRepeat[Game->GameInfo.CommonData.SetIndex - 1];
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
        if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::AlwaysIfTop &&
            bIsTop) {
            return OyaRepeat::Never;
        }
        if (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::Optional ||
            (Options.OyaEndGameOnLastTenPai == CommonMahjongOptions::OyaOption::OptionalIfTop &&
             bIsTop)) {
            return OyaRepeat::Optional;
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

    if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::AlwaysIfTop && bIsTop) {
        return OyaRepeat::Never;
    }
    if (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::Optional ||
        (Options.OyaEndGameOnLastWin == CommonMahjongOptions::OyaOption::OptionalIfTop && bIsTop)) {
        return OyaRepeat::Optional;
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

void CommonMahjongMatch::OnGameEnd() {
    const auto Repeat = CheckOyaRepeat(Game->Transcript.back());
    if (Repeat == OyaRepeat::Optional) {
        bWaitingForOyaOption = true;
        return;
    }
    ProcessGameEnd(Repeat);
}

void CommonMahjongMatch::EndMatch() {}

void CommonMahjongMatch::ProcessGameEnd(OyaRepeat Repeat) {
    const auto MatchEnd = ShouldMatchEnd();
    if (MatchEnd == MatchEnd::Always ||
        (MatchEnd == MatchEnd::IfNoRepeat &&
         (Repeat == OyaRepeat::Never || Repeat == OyaRepeat::Never_IncrementRepeat))) {
        // Do something?
        EndMatch();
        return;
    }

    MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = Game->GameInfo.CommonData,
        .Transcript = std::move(Game->Transcript),
    });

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

    FTranscriptEvent Event{
        .Type = TranscriptEventType::GameStart,
        .Data = {GameInfo.CommonData.SetIndex, GameInfo.CommonData.GameIndex,
                 GameInfo.CommonData.GameRepeatIndex},
    };
    Event.Data.insert(Event.Data.end(), GameInfo.CommonData.PlayerSeats.begin(),
                      GameInfo.CommonData.PlayerSeats.end());
    for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
        System.Server->SendEvent(static_cast<int32>(It), Event);
    }
    CreateNextGame(std::move(GameInfo));
}

void CommonMahjongMatch::RotatePlayerSeats(std::vector<int32>& Seats) const {
    if (Options.SeatChange == CommonMahjongOptions::GameSeatChange::Rotation) {
        for (auto& Seat : Seats) {
            Seat = (Seat + 1) % Seats.size();
        }
        return;
    }

    const auto& LastTranscript = MatchTranscript.back().Transcript;
    int32 FirstWinner = -1;
    for (const auto& Event : Game->Transcript) {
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

bool CommonMahjongMatch::ProcessInput(int32 Player, const FTranscriptEvent& Event) {
    if (Event.Player != Player) {
        return false;
    }

    if (bWaitingForOyaOption) {
        if (Event.Type != TranscriptEventType::OyaOption) {
            return false;
        }
        return HandleOyaOption(Event);
    }

    return Game->ProcessInput(Player, Event);
}

bool CommonMahjongMatch::HandleOyaOption(const FTranscriptEvent& Event) {
    if (Game->GameInfo.CommonData.PlayerSeats[Event.Player] != 0) {
        return false;
    }

    if (Event.Data.size() != 1) {
        return false;
    }

    if (Event.Data[0] == 1) {
        ProcessGameEnd(OyaRepeat::Always);
    } else {
        ProcessGameEnd(OyaRepeat::Never);
    }
    return true;
}
