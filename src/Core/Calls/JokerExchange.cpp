// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/JokerExchange.h"

JokerExchange::JokerExchange(MahjongGameView& Parent, const JokerExchangeOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
JokerExchange::~JokerExchange() = default;

bool JokerExchange::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Player != Parent.NextDiscardPlayer) {
        return false;
    }

    if (Event.Data.size() != 4 || Event.Tiles.size() != 1 ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }
    const int32 PlayerIdx = Event.Data[1];
    const int32 ExposureIdx = Event.Data[2];
    const int32 TileIdx = Event.Data[3];
    if (DeadExposures.count({PlayerIdx, ExposureIdx})) {
        return false;
    }

    const auto& PlayerStates = Parent.GameInfo.PlayerStates;
    if (Event.Player == PlayerIdx || PlayerIdx < 0 || static_cast<std::size_t>(PlayerIdx) >= PlayerStates.size()) {
        return false;
    }
    const auto& Exposures = PlayerStates[PlayerIdx].Hand.Exposures;
    if (ExposureIdx < 0 || static_cast<std::size_t>(ExposureIdx) >= Exposures.size()) {
        return false;
    }
    const auto& Exposure = Exposures[ExposureIdx];
    if ((Exposure.Type == ExposureType::Flowers && !Options.bAllowExchangeFlowers) ||
        (Exposure.Type == ExposureType::ConcealedKong && !Options.bAllowExchangeConcealedKong)) {
        return false;
    }

    if (TileIdx < 0 || static_cast<std::size_t>(TileIdx) >= Exposure.Tiles.size()) {
        return false;
    }
    if (Event.Tiles[0].Suit != Exposure.Tiles[TileIdx].Suit ||
        Event.Tiles[0].Rank != Exposure.Tiles[TileIdx].Rank) {
        return false;
    }
    if (Exposure.OriginalTiles[TileIdx].Suit != TileSuit::Wild &&
        Exposure.OriginalTiles[TileIdx].Rank != -1) {
        return false;
    }

    return true;
}

void JokerExchange::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    const int32 PlayerIdx = Event.Data[1];
    const int32 ExposureIdx = Event.Data[2];
    const int32 TileIdx = Event.Data[3];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Parent.GameInfo.PlayerStates[PlayerIdx].Hand.Exposures[ExposureIdx];

    const auto Tile = Exposure.OriginalTiles[TileIdx];
    Exposure.Tiles[TileIdx] = Exposure.OriginalTiles[TileIdx] = Event.Tiles[0];

    EraseSingle(Hand.PureHand, Event.Tiles[0]);
    Hand.PureHand.emplace_back(Tile);

    auto EventToSend = Event;
    EventToSend.ScoreChanges.clear();
    EventToSend.ScoreChanges.resize(Parent.GameInfo.PlayerStates.size());
    for (std::size_t i = 0; i < Parent.GameInfo.PlayerStates.size(); ++i) {
        SendEvent(Game, static_cast<int32>(i), EventToSend);
    }
    Parent.Transcript.emplace_back(EventToSend);
}

void JokerExchange::SetExposureDead(int32 Player, int32 ExposureIdx) {
    DeadExposures.emplace(Player, ExposureIdx);
}

void JokerExchange::OnEvent(const FTranscriptEvent& Event) {
    const int32 PlayerIdx = Event.Data[1];
    const int32 ExposureIdx = Event.Data[2];
    const int32 TileIdx = Event.Data[3];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Parent.GameInfo.PlayerStates[PlayerIdx].Hand.Exposures[ExposureIdx];

    const auto Tile = Exposure.OriginalTiles[TileIdx];
    Exposure.Tiles[TileIdx] = Exposure.OriginalTiles[TileIdx] = Event.Tiles[0];

    RemoveTileFromUnknownPureHand(Event.Player, Event.Tiles[0]);
    if (IsTransparent(Tile.Type)) {
        Hand.PureHand.emplace_back(Tile);
    } else {
        // Forget about the tile
        Hand.PureHand.emplace_back(FTile{.Suit = TileSuit::Flower, .Rank = 0});
    }

    Parent.Transcript.emplace_back(Event);
}
