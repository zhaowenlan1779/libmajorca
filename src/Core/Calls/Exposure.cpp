// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/Exposure.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/SearchCombination.h"

ExposureCall::ExposureCall(MahjongGameView& Parent, bool InAllowCallOnLastTile)
    : MahjongCall(Parent), bAllowCallOnLastTile(InAllowCallOnLastTile) {}

ExposureCall::~ExposureCall() = default;

bool ExposureCall::CheckCall(int32 Player, const FHand& SortedHand) const {
    return !GetAllowedEvents(Player, SortedHand).Calls.empty();
}

bool ExposureCall::HasFollowUp(const FTranscriptEvent& Event) const {
    if (!CanDiscardAfter)
        return true;
    const auto Exposure = GetExposure(Event);
    auto Remaining = Parent.GameInfo.PlayerStates[Event.Player].Hand.PureHand;
    for (int32 i = 0; i < static_cast<int32>(Event.Tiles.size()); ++i) {
        if (i != Exposure.CalledTileIndex && !EraseSingle(Remaining, Event.Tiles[i]))
            return false;
    }
    return std::any_of(Remaining.begin(), Remaining.end(),
                       [&](const FTile& Tile) { return CanDiscardAfter(Exposure, Tile); });
}

AllowedEvents ExposureCall::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!bAllowCallOnLastTile && Parent.GameInfo.GetNumRemainingTiles() == 0) {
        return {};
    }
    if (Parent.GameInfo.PlayerStates[Player].bRiichi) {
        return {};
    }
    const auto Event = GetEventToCall();
    if (!Event || Event->Tiles.empty() || Event->Player == Player ||
        Parent.GameInfo.PlayerStates[Player].ExcludeSuit == static_cast<int32>(Event->Tiles.back().Suit)) {
        return {};
    }
    auto Out = ToAllowedEvents(
        GetCallType(), Player,
        FindCalls(SortedHand, Event->Tiles.back(), GetExposureType(), Parent.AllTiles()), false);
    if (CanDiscardAfter)
        std::erase_if(Out.Calls, [&](const auto& Call) { return !HasFollowUp(Call.Event); });
    return Out;
}

bool ExposureCall::ValidateCall(const FTranscriptEvent& Event) const {
    const auto Source = GetEventToCall();
    if (!Source || Source->Tiles.empty() || Event.Data.size() != 3 ||
        Parent.GameInfo.PlayerStates[Event.Player].ExcludeSuit == Event.Data[1] ||
        !IsValidExposureSuit(Event.Data[1]) || Event.Data[2] < 1 || Event.Data[2] > 9 ||
        !HasInHand(Event.Player, {Source->Tiles.back()}, Event.Tiles)) {
        return false;
    }
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };
    if (GetExposureType() == ExposureType::Chow &&
        (!IsNumberedSuit(FirstTile.Suit) || FirstTile.Rank > 7)) {
        return false;
    }

    const auto& ExpectedTiles = GetExpectedTiles(FirstTile);
    if (Event.Tiles.size() != ExpectedTiles.size()) {
        return false;
    }
    const auto& mAllTiles = Parent.AllTiles();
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
            if (It == mAllTiles.end() || *It != ExpectedTile) {
                return false;
            }
        }
    }
    return HasFollowUp(Event);
}

FExposure ExposureCall::GetExposure(const FTranscriptEvent& Event) const {
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    const auto LastEvent = GetEventToCall();
    FExposure Exposure{
        .Type = GetExposureType(),
        .Tiles = GetExpectedTiles(FirstTile),
        .OriginalTiles = Event.Tiles,
        .CalledTileIndex = static_cast<int32>(
            std::find(Event.Tiles.begin(), Event.Tiles.end(), LastEvent->Tiles.back()) -
            Event.Tiles.begin()),
        .FromPlayer = LastEvent->Player,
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

void ExposureCall::AdvanceTurn(int32 Player) {
    if (!RequiresDiscardAfterExposure()) {
        SetNextPick(Player, 1, true);
    } else {
        Parent.NextPickPlayer = -1;
        Parent.NextDiscardPlayer = Player;
    }
}

void ExposureCall::ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) {
    const auto LastEvent = GetEventToCall();
    const auto CalledTile = LastEvent->Tiles.back();

    auto& Discards = Parent.GameInfo.PlayerStates[LastEvent->Player].Discards;
    assert(Discards.Tiles.back() == CalledTile);
    Discards.TileOrientations.back() = TileOrientation::Taken;

    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));

    std::vector AdditionalTiles{CalledTile};
    for (const auto& Tile : Event.Tiles) {
        if (EraseSingle(AdditionalTiles, Tile)) {
            continue;
        }
        Visibility.RemoveFromHand(Hand, Event.Player, Tile);
    }

    AdvanceTurn(Event.Player);
}

AllowedEvents ToAllowedEvents(CallType Type, int32 Player, std::vector<AllowedCall> AllowedCalls,
                              bool bForceSelectLastTile) {
    AllowedEvents Out{.bForceSelectLastPickedTile = bForceSelectLastTile};
    for (auto& Call : AllowedCalls) {
        Out.Calls.emplace_back(AllowedEvent{
            .Event =
                {
                    .Type = TranscriptEventType::Call,
                    .Player = Player,
                    .Tiles = std::move(Call.Tiles),
                    .Data = {static_cast<int32>(Type), static_cast<int32>(Call.FirstTile.Suit),
                             Call.FirstTile.Rank},
                },
            .CalledTileIndex = Call.CalledTileIndex,
        });
    }
    return Out;
}
