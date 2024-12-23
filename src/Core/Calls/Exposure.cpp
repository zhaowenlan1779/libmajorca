// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/Exposure.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"

ExposureCall::ExposureCall(MahjongGameView& Parent) : MahjongCall(Parent) {}

ExposureCall::~ExposureCall() = default;

bool ExposureCall::CheckCall(int32 Player, const FHand& SortedHand) const {
    if (Parent.GameInfo.PlayerStates[Player].bRiichi) {
        return false;
    }
    const auto Tiles = GetTilesToCall();
    if (Tiles.empty()) {
        return false;
    }
    return !FindCalls(SortedHand, Tiles.back(), GetExposureType(), Parent.AllTiles).empty();
}

bool ExposureCall::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() != 3 ||
        !HasInHand(Event.Player, {GetTilesToCall().back()}, Event.Tiles)) {
        return false;
    }
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };
    if (FirstTile.Suit == TileSuit::Wild) {
        return false;
    }

    const auto& ExpectedTiles = GetExpectedTiles(FirstTile);
    if (Event.Tiles.size() != ExpectedTiles.size()) {
        return false;
    }
    const auto& mAllTiles = Parent.AllTiles;
    auto It = mAllTiles.begin();
    for (std::size_t i = 0; i < Event.Tiles.size(); ++i) {
        const auto& ExpectedTile = ExpectedTiles[i];
        const auto& Tile = Event.Tiles[i];
        if (!CanRepresent(Tile, ExpectedTile)) {
            return false;
        }
        if (Tile.Suit == TileSuit::Wild || Tile.Rank == -1) {
            // In addition, we need to ensure that the expected tile can be represented by wilds
            It = std::lower_bound(It, mAllTiles.end(), ExpectedTile);
            if (It == mAllTiles.end()) {
                return false;
            }
        }
    }
    return true;
}

FExposure ExposureCall::GetExposure(const FTranscriptEvent& Event) const {
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    FExposure Exposure{
        .Type = GetExposureType(),
        .Tiles = GetExpectedTiles(FirstTile),
        .OriginalTiles = Event.Tiles,
        .CalledTileIndex =
            static_cast<int32>(std::find(Event.Tiles.begin(), Event.Tiles.end(), GetTilesToCall().back()) -
            Event.Tiles.begin()),
        .FromPlayer = Parent.Transcript.back().Player,
    };
    for (std::size_t i = 0; i < Event.Tiles.size(); ++i) {
        if (Event.Tiles[i].Rank == -1 || Event.Tiles[i].Suit == TileSuit::Wild) {
            Exposure.Tiles[i].Type = ToWildAssignedType(Event.Tiles[i].Type);
        } else {
            Exposure.Tiles[i].Type = Event.Tiles[i].Type;
        }
    }
    return Exposure;
}

void ExposureCall::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    const auto CalledTile = GetTilesToCall().back();

    auto& Discards = Parent.GameInfo.PlayerStates[Parent.Transcript.back().Player].Discards;
    assert(Discards.Tiles.back() == CalledTile);
    Discards.TileOrientations.back() = TileOrientation::Taken;

    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));
    std::vector AdditionalTiles{CalledTile};
    for (const auto& Tile : Event.Tiles) {
        if (!EraseSingle(AdditionalTiles, Tile)) {
            EraseSingle(Hand.PureHand, Tile);
        }
    }

    auto EventToSend = Event;
    EventToSend.ScoreChanges.clear();
    EventToSend.ScoreChanges.resize(Parent.GameInfo.PlayerStates.size());
    for (std::size_t i = 0; i < Parent.GameInfo.PlayerStates.size(); ++i) {
        SendEvent(Game, static_cast<int32>(i), EventToSend);
    }
    Parent.Transcript.emplace_back(EventToSend);
}

void ExposureCall::OnEvent(const FTranscriptEvent& Event) {
    const auto CalledTile = GetTilesToCall().back();

    auto& Discards = Parent.GameInfo.PlayerStates[Parent.Transcript.back().Player].Discards;
    assert(Discards.Tiles.back() == CalledTile);
    Discards.TileOrientations.back() = TileOrientation::Taken;

    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));

    std::vector AdditionalTiles{CalledTile};
    for (const auto& Tile : Event.Tiles) {
        if (EraseSingle(AdditionalTiles, Tile)) {
            continue;
        }
        RemoveTileFromUnknownPureHand(Event.Player, Tile);
    }

    Parent.Transcript.emplace_back(Event);
}
