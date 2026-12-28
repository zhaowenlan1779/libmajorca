// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/SemiOpenKong.h"
#include "Core/CommonMahjongCommon.h"

SemiOpenKong::SemiOpenKong(MahjongGameView& Parent, const SemiOpenKongOptions& InOptions)
    : MahjongCall(Parent), Options(InOptions) {}
SemiOpenKong::~SemiOpenKong() = default;

bool SemiOpenKong::CheckBasic(int32 Player) const {
    if (Player != Parent.NextDiscardPlayer) {
        return false;
    }

    if (Parent.GameInfo.PlayerStates[Player].bRiichi && !Options.bAllowAfterRiichi) {
        return false;
    }

    if (Parent.GetNumRemainingTiles() < Options.MinRemainingTiles) {
        return false;
    }

    if (!Options.bAllowKongAfterCall &&
        Parent.Transcript.back().Type == TranscriptEventType::Call) {
        // Do not allow kong after a call
        return false;
    }

    return true;
}

AllowedEvents SemiOpenKong::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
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

    const auto& Exposures = PlayerStates[Player].Hand.Exposures;
    const auto& mAllTiles = Parent.AllTiles();
    for (int32 ExposureIdx = 0; ExposureIdx < static_cast<int32>(Exposures.size()); ++ExposureIdx) {
        const auto& Exposure = Exposures[ExposureIdx];
        if (Exposure.Type != ExposureType::Pung) {
            continue;
        }

        const bool CanUseWild = std::binary_search(
            mAllTiles.begin(), mAllTiles.end(),
            FTile{.Suit = Exposure.Tiles[0].Suit, .Rank = Exposure.Tiles[0].Rank});

        const auto HandleTile = [&Exposure, CanUseWild, Player, &LastPickedTiles, ExposureIdx,
                                 &Out](const FTile& Tile) {
            if (IsSameSuitRank(Tile, Exposure.Tiles[0]) ||
                (CanUseWild && CanRepresent(Tile, Exposure.Tiles[0]))) {
                Out.Calls.emplace_back(AllowedEvent{
                    .Event = {.Type = TranscriptEventType::Call,
                              .Player = Player,
                              .Tiles = {Tile},
                              .Data = {static_cast<int32>(CallType::SemiOpenKong), ExposureIdx}}});
            }
        };
        if (bRiichi) {
            HandleTile(LastPickedTiles.back());
            continue;
        }

        for (std::size_t i = 0; i < SortedHand.PureHand.size(); ++i) {
            if (i != 0 && IsSameSuitRank(SortedHand.PureHand[i], SortedHand.PureHand[i - 1])) {
                continue;
            }
            HandleTile(SortedHand.PureHand[i]);
        }
    }
    return Out;
}

bool SemiOpenKong::ValidateCall(const FTranscriptEvent& Event) const {
    if (!CheckBasic(Event.Player)) {
        return false;
    }

    if (Event.Data.size() != 2 || Event.Tiles.size() != 1 ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }
    if (Parent.GameInfo.PlayerStates[Event.Player].bRiichi) {
        const auto& LastPickedTiles = Parent.GetLastPickedTiles();
        assert(LastPickedTiles.size() == 1);
        if (Event.Tiles[0] != LastPickedTiles.back()) {
            return false;
        }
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

    const auto& mAllTiles = Parent.AllTiles();
    const bool CanUseWild =
        std::binary_search(mAllTiles.begin(), mAllTiles.end(),
                           FTile{.Suit = Exposure.Tiles[0].Suit, .Rank = Exposure.Tiles[0].Rank});
    if (CanUseWild) {
        return CanRepresent(Event.Tiles[0], Exposure.Tiles[0]);
    } else {
        return IsSameSuitRank(Event.Tiles[0], Exposure.Tiles[0]);
    }
}

void SemiOpenKong::ExecuteCall(CommonMahjong& Game, FTranscriptEvent Event) {
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    EraseSingle(Hand.PureHand, Event.Tiles[0]);

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    Event.bIsLastPickedTile = std::find(LastPickedTiles.begin(), LastPickedTiles.end(),
                                        Event.Tiles[0]) != LastPickedTiles.end();
    // Until the upgrade commits, offer ron in seat order after the declarer.
    Parent.NextPickPlayer = Parent.GetNextPlayer(Event.Player);
    Parent.NextDiscardPlayer = -1;
    ApplyEvent(Game, std::move(Event));
}

void SemiOpenKong::ExecuteCallSecondPhase(CommonMahjong& Game, FTranscriptEvent Event) {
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

    auto& PlayerStates = Parent.GameInfo.PlayerPersistentStates;

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    if (!Options.bScoreOnlyIfImmediate || std::find(LastPickedTiles.begin(), LastPickedTiles.end(),
                                                    Event.Tiles[0]) != LastPickedTiles.end()) {
        Event.ScoreChanges = GetScoreChange(Event.Player, Event);
    } else {
        Event.ScoreChanges.clear();
        Event.ScoreChanges.resize(PlayerStates.size());
    }
    ApplyEvent(Game, std::move(Event), {}, true);

    // It is possible to "steal" the semi open kong
    SetNextPick(Event.Player, 1, true);
}

void SemiOpenKong::OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
    Parent.RemoveTileFromUnknownPureHand(SelfPlayerIdx, Event.Player, Event.Tiles[0]);
    Parent.NextPickPlayer = Parent.GetNextPlayer(Event.Player);
    Parent.NextDiscardPlayer = -1;
}

void SemiOpenKong::OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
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

    SetNextPick(Event.Player, 1, true);
}

std::vector<int32> SemiOpenKong::GetScoreChange(int32 Player, const FTranscriptEvent& Event) const {
    std::vector<int32> ScoreChanges(Parent.GameInfo.PlayerStates.size());
    return ScoreChanges;
}
