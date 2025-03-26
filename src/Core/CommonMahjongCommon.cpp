// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Call.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

MahjongGameView::~MahjongGameView() = default;

bool MahjongGameView::ShouldEventBeInTranscript(const FTranscriptEvent& Event) const {
    return Event.Type == TranscriptEventType::Pick || Event.Type == TranscriptEventType::Discard ||
           Event.Type == TranscriptEventType::Call ||
           Event.Type == TranscriptEventType::CallFirstPhase ||
           Event.Type == TranscriptEventType::GameEnd || Event.Type == TranscriptEventType::Win ||
           Event.Type == TranscriptEventType::Chonbo;
}

bool MahjongGameView::ShouldEventBeInFullTranscript(const FTranscriptEvent& Event) const {
    return Event.Type != TranscriptEventType::RevealUraDora &&
           Event.Type != TranscriptEventType::RevealWinSnapshot;
}

void MahjongGameView::RecordEventAndScore(FTranscriptEvent ActualEvent) {
    int32 TotalScore = 0;

    if (!ActualEvent.ScoreChanges.empty()) {
        for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
            GameInfo.PlayerPersistentStates[It].Score += ActualEvent.ScoreChanges[It];
            TotalScore += ActualEvent.ScoreChanges[It];
        }
    }

    if (ShouldEventBeInTranscript(ActualEvent)) {
        Transcript.emplace_back(ActualEvent);
    }
    if (ShouldEventBeInFullTranscript(ActualEvent)) {
        FullTranscript.emplace_back(std::move(ActualEvent));
    }

    GameInfo.CommonData.RiichiAmount -= TotalScore;
}

int32 MahjongGameView::GetStartingPlayer() const {
    for (int32 i = 0; i < static_cast<int32>(GameInfo.CommonData.PlayerSeats.size()); ++i) {
        if (GameInfo.CommonData.PlayerSeats[i] == 0) {
            return i;
        }
    }
    assert(false);
    return -1;
}

int32 MahjongGameView::GetNextPlayer(int32 Player) const {
    assert(Player >= 0 && Player < static_cast<int32>(GameInfo.PlayerStates.size()));

    [[maybe_unused]] bool bHasNonSkippedPlayer = false;
    for (const auto& PlayerState : GameInfo.PlayerStates) {
        if (!PlayerState.bSkipped) {
            bHasNonSkippedPlayer = true;
        }
    }
    assert(bHasNonSkippedPlayer);

    do {
        const int32 NextPickSeat =
            (GameInfo.CommonData.PlayerSeats[Player] + 1) % GameInfo.PlayerStates.size();
        Player = std::find(GameInfo.CommonData.PlayerSeats.begin(),
                           GameInfo.CommonData.PlayerSeats.end(), NextPickSeat) -
                 GameInfo.CommonData.PlayerSeats.begin();
    } while (GameInfo.PlayerStates[Player].bSkipped);
    return Player;
}

void MahjongGameView::RemoveTileFromUnknownPureHand(int32 SelfIdx, int32 Player,
                                                    const FTile& Tile) {
    auto& Hand = GameInfo.PlayerStates[Player].Hand;
    if (Player == SelfIdx || IsTransparent(Tile.Type)) {
        EraseSingle(Hand.PureHand, Tile);
    } else {
        // Remove one single unknown tile
        for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
            if (Hand.PureHand[i].Rank == 0) {
                Hand.PureHand.erase(Hand.PureHand.begin() + i);
                break;
            }
        }
    }
}

CommonMahjongCommon::CommonMahjongCommon(CommonMahjongOptions InOptions)
    : Options(std::move(InOptions)) {}
CommonMahjongCommon::~CommonMahjongCommon() = default;

const std::vector<FTile>& CommonMahjongCommon::AllTiles() const {
    return Options.AllTiles;
}

const std::vector<FTile>& CommonMahjongCommon::WallTiles() const {
    return Options.WallTiles;
}
