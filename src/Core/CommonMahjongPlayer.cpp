// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/CommonMahjongPlayer.h"
#include "Core/Calls/Call.h"

CommonMahjongPlayer::CommonMahjongPlayer(MahjongFrontend& InFrontend)
    : Frontend(InFrontend) {
}

CommonMahjongPlayer::~CommonMahjongPlayer() = default;

const std::vector<FTile>& CommonMahjongPlayer::AllTiles() const {
    return Options.AllTiles;
}

void CommonMahjongPlayer::ProcessEvent(const FTranscriptEvent& Event) {
    if (Event.Type == TranscriptEventType::GameStart) {
        HandleGameStart(Event);
    }

    RecordEventAndScore(Event, true);
    Frontend.ProcessEvent(Event);

    switch (Event.Type) {
    case TranscriptEventType::GameStart: {
        return;
    }
    case TranscriptEventType::Pick: {
        return HandlePick(Event);
    }
    case TranscriptEventType::Discard: {
        return HandleDiscard(Event);
    }
    case TranscriptEventType::Call: {
        return HandleCall(Event);
    }
    case TranscriptEventType::Win: {
        return HandleWin(Event);
    }
    case TranscriptEventType::Chonbo: {
        return HandleChonbo(Event);
    }
    case TranscriptEventType::GameEnd: {
        return HandleGameEnd(Event);
    }
    }
}

void CommonMahjongPlayer::HandleGameStart(const FTranscriptEvent& Event) {
     MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = GameInfo.CommonData,
        .Transcript = std::move(Transcript),
    });

    GameInfo = FGameInfo{
        .CommonData = std::move(GameInfo.CommonData),
        .TotalNumTiles = static_cast<int32>(Options.WallTiles.size()),
        .PlayerPersistentStates = std::move(GameInfo.PlayerPersistentStates),
    };
    GameInfo.PlayerStates.resize(GameInfo.PlayerStates.size());

    GameInfo.CommonData.SetIndex = Event.Data[0];
    GameInfo.CommonData.GameIndex = Event.Data[1];
    GameInfo.CommonData.GameRepeatIndex = Event.Data[2];
    ++GameInfo.CommonData.TotalGameIndex;

    GameInfo.CommonData.PlayerSeats.assign(Event.Data.begin() + 3, Event.Data.end());
}

void CommonMahjongPlayer::HandleDiscard(const FTranscriptEvent& Event) {
    auto& Hand = GameInfo.PlayerStates[Event.Player].Hand;
    for (const auto& Tile : Event.Tiles) {
        RemoveTileFromUnknownPureHand(Hand, Tile);
    }

    std::vector<TileOrientation> TileOrientations(Event.Data.size());
    std::transform(Event.Data.begin(), Event.Data.end(), TileOrientations.begin(),
                   [](int32 Value) { return static_cast<TileOrientation>(Value); });

    auto& Tiles = GameInfo.PlayerStates[Event.Player].Discards.Tiles;
    Tiles.insert(Tiles.end(), Event.Tiles.begin(), Event.Tiles.end());

    auto& OutOrientations = GameInfo.PlayerStates[Event.Player].Discards.TileOrientations;
    OutOrientations.insert(OutOrientations.end(), TileOrientations.begin(), TileOrientations.end());

    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(Event.Player);
    bNextPickFromBack = false;
}

void CommonMahjongPlayer::HandlePick(const FTranscriptEvent& Event) {
    for (std::size_t i = 0; i < Event.Tiles.size(); ++i) {
        if (bNextPickFromBack) {
            ++GameInfo.WallIndexBack;
        } else {
            ++GameInfo.WallIndex;
        }
    }

    auto& PureHand = GameInfo.PlayerStates[Event.Player].Hand.PureHand;
    PureHand.insert(PureHand.end(), Event.Tiles.begin(), Event.Tiles.end());

    NextDiscardPlayer = Event.Player;
    NextPickPlayer = -1;
}

void CommonMahjongPlayer::HandleCall(const FTranscriptEvent& Event) {
    for (auto& [Type, _, Call] : Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            Call->OnEvent(Event);
            return;
        }
    }
}

void CommonMahjongPlayer::HandleWin(const FTranscriptEvent& Event) {
    if (Options.bSkipWinners) {
        GameInfo.PlayerStates[Event.Player].bSkipped = true;
    }
}

void CommonMahjongPlayer::HandleChonbo(const FTranscriptEvent& Event) {
    GameInfo.PlayerPersistentStates[Event.Player].Chonbo += 1;
    if (Options.bChonboResultsInDisqualification) {
        GameInfo.PlayerStates[Event.Player].bDisqualified = true;
    }
}

void CommonMahjongPlayer::SendInput(const FTranscriptEvent& Event) {
    Client->SendInput(Event);
}
