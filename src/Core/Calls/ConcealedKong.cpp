// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <map>
#include "Core/Calls/ConcealedKong.h"
#include "Core/WinMatcher/WinMatcher.h"

ConcealedKong::ConcealedKong(MahjongGameView& Parent, const ConcealedKongOptions& InOptions,
                             WinMatcher& InWinMatcher)
    : MahjongCall(Parent), Options(InOptions), WinMatch(InWinMatcher) {}
ConcealedKong::~ConcealedKong() = default;

bool ConcealedKong::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Player != Parent.NextDiscardPlayer) {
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

    if (Event.Data.size() != 3 || Event.Tiles.size() != 4 ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };
    if (FirstTile.Suit == TileSuit::Wild) {
        return false;
    }

    const auto& mAllTiles = Parent.AllTiles;
    const bool CanUseWild =
        std::lower_bound(mAllTiles.begin(), mAllTiles.end(), FirstTile) != mAllTiles.end();
    for (std::size_t i = 0; i < Event.Tiles.size(); ++i) {
        const auto& Tile = Event.Tiles[i];
        if (!CanRepresent(Tile, FirstTile)) {
            return false;
        }
        if (!CanUseWild && (Tile.Suit == TileSuit::Wild || Tile.Rank == -1)) {
            return false;
        }
    }

    const auto& PlayerStates = Parent.GameInfo.PlayerStates;
    if (!PlayerStates[Event.Player].bRiichi) {
        return true;
    }

    if (!Options.bAllowAfterRiichi) {
        return false;
    }
    const auto LastPickTile = Parent.GetLastPickedTiles().back();
    if (!Options.bAllowSlideAfterRiichi &&
        std::find(Event.Tiles.begin(), Event.Tiles.end(), LastPickTile) == Event.Tiles.end()) {
        return false;
    }

    auto OldHand = PlayerStates[Event.Player].Hand;
    EraseSingle(OldHand.PureHand, LastPickTile);

    if (Options.bDisallowChangingFormAfterRiichi) {
        auto PureHandKongTiles = Event.Tiles;
        EraseSingle(PureHandKongTiles, LastPickTile);

        if (WinMatch.DoesConcealedKongChangeForm(Event.Player, OldHand, PureHandKongTiles,
                                                 FirstTile)) {
            return false;
        }
    } else if (Options.bDisallowChangingWaitAfterRiichi) {
        const auto OldWaits = WinMatch.GetWaitingTilesInForm(OldHand);

        auto NewHand = PlayerStates[Event.Player].Hand;
        NewHand.Exposures.emplace_back(GetExposure(Event));
        for (const auto& Tile : Event.Tiles) {
            EraseSingle(NewHand.PureHand, Tile);
        }

        const auto NewWaits = WinMatch.GetWaitingTilesInForm(NewHand);

        if (OldWaits != NewWaits) {
            return false;
        }
    }

    return true;
}

FExposure ConcealedKong::GetExposure(const FTranscriptEvent& Event) const {
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    FExposure Exposure{
        .Type = ExposureType::ConcealedKong,
        .Tiles = {FirstTile, FirstTile, FirstTile, FirstTile},
        .OriginalTiles = Event.Tiles,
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

void ConcealedKong::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    auto& Hand = PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));
    for (const auto& Tile : Event.Tiles) {
        EraseSingle(Hand.PureHand, Tile);
    }

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    auto EventToSend = Event;
    EventToSend.bIsLastPickedTile = std::find(Event.Tiles.begin(), Event.Tiles.end(),
                                              LastPickedTiles.back()) != Event.Tiles.end();

    bool bIsImmediate = false;
    for (const auto& Tile : Event.Tiles) {
        if (std::find(LastPickedTiles.begin(), LastPickedTiles.end(), Tile) !=
            LastPickedTiles.end()) {
            bIsImmediate = true;
            break;
        }
    }
    if (!Options.bScoreOnlyIfImmediate || bIsImmediate) {
        EventToSend.ScoreChanges = GetScoreChange(Event.Player, Event);
    } else {
        EventToSend.ScoreChanges.clear();
        EventToSend.ScoreChanges.resize(PlayerStates.size());
    }

    auto FilteredEvent = EventToSend;
    FilteredEvent.Data[1] = static_cast<int32>(TileSuit::Flower);
    FilteredEvent.Data[2] = static_cast<int32>(0);
    if (Options.bTilesHidden) {
        for (auto& Tile : FilteredEvent.Tiles) {
            if (!IsTransparent(Tile.Type)) {
                Tile = FTile{.Suit = TileSuit::Flower, .Rank = 0};
            }
        }
    }

    auto& PlayerPersistent = Parent.GameInfo.PlayerPersistentStates;
    for (std::size_t i = 0; i < PlayerPersistent.size(); ++i) {
        PlayerPersistent[i].Score += EventToSend.ScoreChanges[i];
        if (static_cast<int32>(i) == Event.Player) {
            SendEvent(Game, static_cast<int32>(i), EventToSend);
        } else {
            SendEvent(Game, static_cast<int32>(i), FilteredEvent);
        }
    }
    Parent.Transcript.emplace_back(EventToSend);

    SetNextPick(Event.Player, 1, true);
}

void ConcealedKong::OnEvent(const FTranscriptEvent& Event) {
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));
    for (const auto& Tile : Event.Tiles) {
        RemoveTileFromUnknownPureHand(Event.Player, Tile);
    }

    Parent.Transcript.emplace_back(Event);
    SetNextPick(Event.Player, 1, true);
}

std::vector<int32> ConcealedKong::GetScoreChange(int32 Player,
                                                 const FTranscriptEvent& Event) const {
    std::vector<int32> ScoreChanges(Parent.GameInfo.PlayerStates.size());
    return ScoreChanges;
}
