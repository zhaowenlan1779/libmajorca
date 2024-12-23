// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/SemiOpenKong.h"

SemiOpenKong::SemiOpenKong(MahjongGameView& Parent, const SemiOpenKongOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
SemiOpenKong::~SemiOpenKong() = default;

bool SemiOpenKong::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Player != Parent.NextDiscardPlayer) {
        return false;
    }

    if (Parent.GameInfo.PlayerStates[Event.Player].bRiichi && !Options.bAllowAfterRiichi) {
        return false;
    }

    if (Parent.GetNumRemainingTiles() < Options.MinRemainingTiles) {
        return false;
    }

    if (!Options.bAllowKongAfterCall &&
        (Parent.Transcript.empty() || Parent.Transcript.back().Type == TranscriptEventType::Call)) {
        // Do not allow kong after a call
        return false;
    }

    if (Event.Data.size() != 2 || Event.Tiles.size() != 1 ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }
    const int32 ExposureIdx = Event.Data[1];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    if (ExposureIdx < 0 || static_cast<std::size_t>(ExposureIdx) >= Hand.Exposures.size()) {
        return false;
    }
    const auto& Exposure = Hand.Exposures[ExposureIdx];
    if (Exposure.Type != ExposureType::Pung) {
        return false;
    }

    const auto& mAllTiles = Parent.AllTiles;
    const bool CanUseWild =
        std::lower_bound(mAllTiles.begin(), mAllTiles.end(), Exposure.Tiles[0]) != mAllTiles.end();
    if (CanUseWild) {
        return CanRepresent(Event.Tiles[0], Exposure.Tiles[0]);
    } else {
        return Event.Tiles[0].Rank == Exposure.Tiles[0].Rank &&
               Event.Tiles[0].Suit == Exposure.Tiles[0].Suit;
    }
}

void SemiOpenKong::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    const int32 ExposureIdx = Event.Data[1];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Hand.Exposures[ExposureIdx];

    const auto& Tile = Event.Tiles[0];
    auto AssignedTile = Exposure.Tiles[0];
    if (Tile.Rank == -1 || Tile.Suit == TileSuit::Wild) {
        AssignedTile.Type = ToWildAssignedType(Tile.Type);
    } else {
        AssignedTile.Type = Tile.Type;
    }

    Exposure.Type = ExposureType::SemiOpenKong;
    Exposure.Tiles.emplace_back(AssignedTile);
    Exposure.OriginalTiles.emplace_back(Tile);
    EraseSingle(Hand.PureHand, Tile);

    auto& PlayerStates = Parent.GameInfo.PlayerPersistentStates;

    auto EventToSend = Event;
    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    EventToSend.bIsLastPickedTile = LastPickedTiles.back() == Event.Tiles[0];
    if (!Options.bScoreOnlyIfImmediate || std::find(LastPickedTiles.begin(), LastPickedTiles.end(),
                                                    Event.Tiles[0]) != LastPickedTiles.end()) {
        EventToSend.ScoreChanges = GetScoreChange(Event.Player, Event);
    } else {
        EventToSend.ScoreChanges.clear();
        EventToSend.ScoreChanges.resize(PlayerStates.size());
    }

    for (std::size_t i = 0; i < PlayerStates.size(); ++i) {
        PlayerStates[i].Score += EventToSend.ScoreChanges[i];
        SendEvent(Game, static_cast<int32>(i), EventToSend);
    }
    Parent.Transcript.emplace_back(EventToSend);

    // It is possible to "steal" the semi open kong
    SetNextPick(Event.Player, 1, true);
}

void SemiOpenKong::OnEvent(const FTranscriptEvent& Event) {
    const int32 ExposureIdx = Event.Data[1];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Hand.Exposures[ExposureIdx];

    const auto& Tile = Event.Tiles[0];
    auto AssignedTile = Exposure.Tiles[0];
    if (Tile.Rank == -1 || Tile.Suit == TileSuit::Wild) {
        AssignedTile.Type = ToWildAssignedType(Tile.Type);
    } else {
        AssignedTile.Type = Tile.Type;
    }

    Exposure.Type = ExposureType::SemiOpenKong;
    Exposure.Tiles.emplace_back(AssignedTile);
    Exposure.OriginalTiles.emplace_back(Tile);
    RemoveTileFromUnknownPureHand(Event.Player, Tile);

    Parent.Transcript.emplace_back(Event);
    SetNextPick(Event.Player, 1, true);
}

std::vector<int32> SemiOpenKong::GetScoreChange(int32 Player, const FTranscriptEvent& Event) const {
    std::vector<int32> ScoreChanges(Parent.GameInfo.PlayerStates.size());
    return ScoreChanges;
}

void SemiOpenKong::TryCancelLastKong() {
    const auto& Event = Parent.Transcript.back();
    if (Event.Type != TranscriptEventType::Call ||
        static_cast<CallType>(Event.Data[0]) != CallType::SemiOpenKong) {
        return;
    }

    const int32 ExposureIdx = Event.Data[1];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Hand.Exposures[ExposureIdx];
    Exposure.Type = ExposureType::Pung;
    Exposure.Tiles.pop_back();
    Exposure.OriginalTiles.pop_back();
}
