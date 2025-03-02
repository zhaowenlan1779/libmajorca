// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <set>
#include "Core/Calls/Flower.h"
#include "Core/CommonMahjongCommon.h"

Flower::Flower(MahjongGameView& Parent, const FlowerOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
Flower::~Flower() = default;

AllowedEvents Flower::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!CheckBasic(Player)) {
        return {};
    }

    std::set<FTile> ExactNukiTiles;
    std::vector<FTile> WildNukiTiles;
    const auto& mAllTiles = Parent.AllTiles();
    for (const auto& Tile : Options.NukiTiles) {
        if (Options.bAllowWild && std::binary_search(mAllTiles.begin(), mAllTiles.end(), Tile)) {
            WildNukiTiles.emplace_back(Tile);
        } else {
            ExactNukiTiles.emplace(Tile);
        }
    }

    AllowedEvents Out{.bForceSelectLastPickedTile = Parent.GameInfo.PlayerStates[Player].bRiichi};
    const auto HandleTile = [Player, &ExactNukiTiles, &WildNukiTiles, &Out](const FTile& Tile) {
        if (ExactNukiTiles.count(FTile{Tile.Suit, Tile.Rank})) {
            Out.Calls.emplace_back(
                AllowedEvent{.Event = {
                                 .Type = TranscriptEventType::Call,
                                 .Player = Player,
                                 .Tiles = {Tile},
                                 .Data = {static_cast<int32>(CallType::Flower),
                                          static_cast<int32>(Tile.Suit), Tile.Rank},
                             }});
        }
        for (const auto& NukiTile : WildNukiTiles) {
            if (CanRepresent(Tile, NukiTile)) {
                Out.Calls.emplace_back(
                    AllowedEvent{.Event = {
                                     .Type = TranscriptEventType::Call,
                                     .Player = Player,
                                     .Tiles = {Tile},
                                     .Data = {static_cast<int32>(CallType::Flower),
                                              static_cast<int32>(NukiTile.Suit), NukiTile.Rank},
                                 }});
            }
        }
    };
    if (Parent.GameInfo.PlayerStates[Player].bRiichi) {
        const auto& LastPickedTiles = Parent.GetLastPickedTiles();
        assert(LastPickedTiles.size() == 1);
        HandleTile(LastPickedTiles.back());
    } else {
        for (std::size_t i = 0; i < SortedHand.PureHand.size(); ++i) {
            const auto& Tile = SortedHand.PureHand[i];
            if (i != 0 && IsSameSuitRank(Tile, SortedHand.PureHand[i - 1])) {
                continue;
            }
            HandleTile(Tile);
        }
    }

    return Out;
}

bool Flower::CheckBasic(int32 Player) const {
    if (Player != Parent.NextDiscardPlayer) {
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

    const auto& PlayerStates = Parent.GameInfo.PlayerStates;
    if (PlayerStates[Player].bRiichi && !Options.bAllowAfterRiichi) {
        return false;
    }

    return true;
}

bool Flower::ValidateCall(const FTranscriptEvent& Event) const {
    if (!CheckBasic(Event.Player)) {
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
    const auto& mAllTiles = Parent.AllTiles();
    if (Tile.Suit == TileSuit::Wild || Tile.Rank == -1) {
        if (!Options.bAllowWild ||
            !std::binary_search(mAllTiles.begin(), mAllTiles.end(), FirstTile)) {
            return false;
        }
    }
    if (!CanRepresent(Tile, FirstTile)) {
        return false;
    }
    if (std::find(Options.NukiTiles.begin(), Options.NukiTiles.end(), FirstTile) ==
        Options.NukiTiles.end()) {
        return false;
    }

    if (Parent.GameInfo.PlayerStates[Event.Player].bRiichi) {
        const auto& LastPickedTiles = Parent.GetLastPickedTiles();
        assert(LastPickedTiles.size() == 1);
        if (Tile != LastPickedTiles.back()) {
            return false;
        }
    }
    return true;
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
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    EraseSingle(Hand.PureHand, Event.Tiles[0]);

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    auto EventToSend = Event;
    EventToSend.bIsLastPickedTile = std::find(LastPickedTiles.begin(), LastPickedTiles.end(),
                                              Event.Tiles[0]) != LastPickedTiles.end();

    ApplyEvent(Game, std::move(EventToSend));
    Parent.NextDiscardPlayer = -1;
}

void Flower::ExecuteCallSecondPhase(CommonMahjong& Game, const FTranscriptEvent& Event) {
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

    ApplyEvent(Game, Event);
    SetNextPick(Event.Player, 1, true);
}

void Flower::OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
    Parent.RemoveTileFromUnknownPureHand(SelfPlayerIdx, Event.Player, Event.Tiles[0]);
    Parent.NextDiscardPlayer = -1;
}

void Flower::OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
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

    SetNextPick(Event.Player, 1, true);
}
