// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/Flower.h"

Flower::Flower(MahjongGameView& Parent, const FlowerOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
Flower::~Flower() = default;

bool Flower::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Player != Parent.NextDiscardPlayer) {
        return false;
    }

    if (Parent.GetNumRemainingTiles() < Options.MinRemainingTiles) {
        return false;
    }

    if (!Options.bAllowFlowerAfterCall &&
        (Parent.Transcript.empty() || Parent.Transcript.back().Type == TranscriptEventType::Call)) {
        // Do not allow kong after a call
        return false;
    }
    if (Event.Data.size() != 3 || Event.Tiles.size() != 1 ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }

    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    const auto& Tile = Event.Tiles[0];
    const auto& mAllTiles = Parent.AllTiles;
    if (Tile.Suit == TileSuit::Wild || Tile.Rank == -1) {
        if (!Options.bAllowWild ||
            std::lower_bound(mAllTiles.begin(), mAllTiles.end(), FirstTile) == mAllTiles.end()) {
            return false;
        }
    }
    if (!CanRepresent(Tile, FirstTile)) {
        return false;
    }
    return std::find(Options.NukiTiles.begin(), Options.NukiTiles.end(), FirstTile) !=
           Options.NukiTiles.end();
}

FTile Flower::GetAssignedTile(const FTranscriptEvent& Event) const {
    FTile AssignedTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };
    const auto& Tile = Event.Tiles[0];
    if (Tile.Rank == -1 || Tile.Suit == TileSuit::Wild) {
        AssignedTile.Type = ToWildAssignedType(Tile.Type);
    } else {
        AssignedTile.Type = Tile.Type;
    }
    return AssignedTile;
}

void Flower::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    auto& Hand = PlayerStates[Event.Player].Hand;

    auto ExposureIt =
        std::find_if(Hand.Exposures.begin(), Hand.Exposures.end(),
                     [](const FExposure& Exp) { return Exp.Type == ExposureType::Flowers; });
    if (ExposureIt == Hand.Exposures.end()) {
        Hand.Exposures.emplace_back(FExposure{.Type = ExposureType::Flowers});
        ExposureIt = Hand.Exposures.begin() + Hand.Exposures.size() - 1;
    }

    ExposureIt->Tiles.emplace_back(GetAssignedTile(Event));
    ExposureIt->OriginalTiles.emplace_back(Event.Tiles[0]);

    EraseSingle(Hand.PureHand, Event.Tiles[0]);

    auto EventToSend = Event;
    EventToSend.ScoreChanges.clear();
    EventToSend.ScoreChanges.resize(PlayerStates.size());

    for (std::size_t i = 0; i < PlayerStates.size(); ++i) {
        SendEvent(Game, static_cast<int32>(i), EventToSend);
    }
    Parent.Transcript.emplace_back(EventToSend);
    SetNextPick(Event.Player, 1, true);
}

void Flower::OnEvent(const FTranscriptEvent& Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    auto& Hand = PlayerStates[Event.Player].Hand;

    auto ExposureIt =
        std::find_if(Hand.Exposures.begin(), Hand.Exposures.end(),
                     [](const FExposure& Exp) { return Exp.Type == ExposureType::Flowers; });
    if (ExposureIt == Hand.Exposures.end()) {
        Hand.Exposures.emplace_back(FExposure{.Type = ExposureType::Flowers});
        ExposureIt = Hand.Exposures.begin() + Hand.Exposures.size() - 1;
    }
    ExposureIt->Tiles.emplace_back(GetAssignedTile(Event));
    ExposureIt->OriginalTiles.emplace_back(Event.Tiles[0]);

    RemoveTileFromUnknownPureHand(Event.Player, Event.Tiles[0]);

    Parent.Transcript.emplace_back(Event);
    SetNextPick(Event.Player, 1, true);
}
