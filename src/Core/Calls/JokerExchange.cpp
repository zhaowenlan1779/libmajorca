// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/JokerExchange.h"
#include "Core/CommonMahjongCommon.h"

JokerExchange::JokerExchange(MahjongGameView& Parent, const JokerExchangeOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
JokerExchange::~JokerExchange() = default;

AllowedEvents JokerExchange::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!CheckBasic(Player)) {
        return {};
    }

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    const auto& PlayerStates = Parent.GameInfo.PlayerStates;
    const bool bRiichi = PlayerStates[Player].bRiichi;
    if (bRiichi) {
        assert(LastPickedTiles.size() == 1);
    }

    AllowedEvents Out{.bForceSelectLastPickedTile = bRiichi};
    for (int32 PlayerIdx = 0; PlayerIdx < static_cast<int32>(PlayerStates.size()); ++PlayerIdx) {
        const auto& Exposures = PlayerStates[PlayerIdx].Hand.Exposures;
        for (int32 ExposureIdx = 0; ExposureIdx < static_cast<int32>(Exposures.size());
             ++ExposureIdx) {
            const auto& Exposure = Exposures[ExposureIdx];
            if (DeadExposures.count({PlayerIdx, ExposureIdx})) {
                continue;
            }
            if ((Exposure.Type == ExposureType::Flowers && !Options.bAllowExchangeFlowers) ||
                (Exposure.Type == ExposureType::ConcealedKong &&
                 !Options.bAllowExchangeConcealedKong)) {
                continue;
            }
            for (int32 TileIdx = 0; TileIdx < static_cast<int32>(Exposure.OriginalTiles.size());
                 ++TileIdx) {
                if (Exposure.OriginalTiles[TileIdx].Rank != -1 &&
                    Exposure.OriginalTiles[TileIdx].Suit != TileSuit::Wild) {
                    continue;
                }

                if (bRiichi) {
                    if (IsSameSuitRank(Exposure.Tiles[TileIdx], LastPickedTiles.back())) {
                        Out.Calls.emplace_back(AllowedEvent{
                            .Event = {.Type = TranscriptEventType::Call,
                                      .Player = Player,
                                      .Tiles = {LastPickedTiles.back()},
                                      .Data = {static_cast<int32>(CallType::JokerExchange),
                                               PlayerIdx, ExposureIdx, TileIdx}}});
                    }
                    continue;
                }

                const TileComparatorSuitRank TileCmp;
                if (std::binary_search(SortedHand.PureHand.begin(), SortedHand.PureHand.end(),
                                       Exposure.Tiles[TileIdx], TileCmp)) {
                    Out.Calls.emplace_back(
                        AllowedEvent{.Event = {.Type = TranscriptEventType::Call,
                                               .Player = Player,
                                               .Tiles = {Exposure.Tiles[TileIdx]},
                                               .Data = {static_cast<int32>(CallType::JokerExchange),
                                                        PlayerIdx, ExposureIdx, TileIdx}}});
                }
            }
        }
    }
    return Out;
}

bool JokerExchange::CheckBasic(int32 Player) const {
    if (Player != Parent.NextDiscardPlayer) {
        return false;
    }
    const auto& PlayerStates = Parent.GameInfo.PlayerStates;
    if (PlayerStates[Player].bRiichi && !Options.bAllowAfterRiichi) {
        return false;
    }
    return true;
}

bool JokerExchange::ValidateCall(const FTranscriptEvent& Event) const {
    if (!CheckBasic(Event.Player)) {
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
    if (Event.Player == PlayerIdx || PlayerIdx < 0 ||
        static_cast<std::size_t>(PlayerIdx) >= PlayerStates.size()) {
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
    if (!IsSameSuitRank(Event.Tiles[0], Exposure.Tiles[TileIdx])) {
        return false;
    }
    if (Exposure.OriginalTiles[TileIdx].Suit != TileSuit::Wild &&
        Exposure.OriginalTiles[TileIdx].Rank != -1) {
        return false;
    }

    if (Parent.GameInfo.PlayerStates[Event.Player].bRiichi) {
        const auto& LastPickedTiles = Parent.GetLastPickedTiles();
        assert(LastPickedTiles.size() == 1);
        if (Event.Tiles[0] != LastPickedTiles.back()) {
            return false;
        }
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

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    auto EventToSend = Event;
    EventToSend.bIsLastPickedTile = std::find(LastPickedTiles.begin(), LastPickedTiles.end(),
                                              Event.Tiles[0]) != LastPickedTiles.end();
    ApplyEvent(Game, std::move(EventToSend));
}

void JokerExchange::SetExposureDead(int32 Player, int32 ExposureIdx) {
    DeadExposures.emplace(Player, ExposureIdx);
}

void JokerExchange::OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
    const int32 PlayerIdx = Event.Data[1];
    const int32 ExposureIdx = Event.Data[2];
    const int32 TileIdx = Event.Data[3];
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    auto& Exposure = Parent.GameInfo.PlayerStates[PlayerIdx].Hand.Exposures[ExposureIdx];

    const auto Tile = Exposure.OriginalTiles[TileIdx];
    Exposure.Tiles[TileIdx] = Exposure.OriginalTiles[TileIdx] = Event.Tiles[0];

    Parent.RemoveTileFromUnknownPureHand(SelfPlayerIdx, Event.Player, Event.Tiles[0]);
    if (IsTransparent(Tile.Type)) {
        Hand.PureHand.emplace_back(Tile);
    } else {
        // Forget about the tile
        Hand.PureHand.emplace_back(FTile{.Suit = TileSuit::Flower, .Rank = 0});
    }
}
