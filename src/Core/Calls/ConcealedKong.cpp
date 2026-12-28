// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <map>
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Exposure.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

ConcealedKong::ConcealedKong(MahjongGameView& Parent, const ConcealedKongOptions& InOptions,
                             WinMatcher& InWinMatcher, bool bInCanBeStolen)
    : MahjongCall(Parent), Options(InOptions), WinMatch(InWinMatcher),
      // A Ron offer requires a public tile. Never reveal a hidden kong.
      bCanBeStolen(bInCanBeStolen && !Options.bTilesHidden) {}
ConcealedKong::~ConcealedKong() = default;

AllowedEvents ConcealedKong::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!CheckBasic(Player)) {
        return {};
    }
    if (!Parent.GameInfo.PlayerStates[Player].bRiichi) {
        auto CandidateCalls = FindCalls(SortedHand, {.Suit = TileSuit::Wild, .Rank = -1},
                                        ExposureType::ConcealedKong, Parent.AllTiles());
        return ToAllowedEvents(CallType::ConcealedKong, Player, std::move(CandidateCalls), false);
    }

    auto CandidateCalls = FindCalls(SortedHand, {.Suit = TileSuit::Wild, .Rank = -1},
                                    ExposureType::ConcealedKong, Parent.AllTiles());
    std::vector<AllowedCall> Out{};
    for (auto& Call : CandidateCalls) {
        // Assign actual tiles according to the Call
        auto Hand = Parent.GameInfo.PlayerStates[Player].Hand.PureHand;
        std::vector<FTile> TilesAssigned;
        for (const auto& Tile : Call.Tiles) {
            auto It = std::find_if(Hand.begin(), Hand.end(),
                                   [&Tile](const FTile& It) { return IsSameSuitRank(It, Tile); });
            assert(It != Hand.end());
            TilesAssigned.emplace_back(*It);
            Hand.erase(It);
        }

        const FTranscriptEvent CandidateEvent{
            .Type = TranscriptEventType::Call,
            .Player = Player,
            .Tiles = std::move(TilesAssigned),
            .Data = {static_cast<int32>(CallType::ConcealedKong),
                     static_cast<int32>(Call.FirstTile.Suit), Call.FirstTile.Rank},
        };
        if (ValidateCall(CandidateEvent)) {
            Out.emplace_back(std::move(Call));
        }
    }

    return ToAllowedEvents(CallType::ConcealedKong, Player, std::move(Out), true);
}

bool ConcealedKong::CheckBasic(int32 Player) const {
    if (Player != Parent.NextDiscardPlayer) {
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

bool ConcealedKong::ValidateCall(const FTranscriptEvent& Event) const {
    if (!CheckBasic(Event.Player)) {
        return false;
    }

    if (Event.Data.size() != 3 || Event.Tiles.size() != 4 || !IsValidMeldSuit(Event.Data[1]) ||
        !HasInHand(Event.Player, {}, Event.Tiles)) {
        return false;
    }
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    const auto& mAllTiles = Parent.AllTiles();
    const bool CanUseWild = std::binary_search(mAllTiles.begin(), mAllTiles.end(), FirstTile);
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

    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    assert(LastPickedTiles.size() == 1);

    const auto LastPickTile = LastPickedTiles.back();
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

void ConcealedKong::ResolveCall(FTranscriptEvent& Event) const {
    const auto& LastPickedTiles = Parent.GetLastPickedTiles();
    Event.bIsLastPickedTile =
        !LastPickedTiles.empty() && std::find(Event.Tiles.begin(), Event.Tiles.end(),
                                              LastPickedTiles.back()) != Event.Tiles.end();

    if (Event.Type == TranscriptEventType::CallFirstPhase) {
        return;
    }
    bool bIsImmediate = false;
    for (const auto& Tile : Event.Tiles) {
        if (std::find(LastPickedTiles.begin(), LastPickedTiles.end(), Tile) !=
            LastPickedTiles.end()) {
            bIsImmediate = true;
            break;
        }
    }
    if (!Options.bScoreOnlyIfImmediate || bIsImmediate) {
        Event.ScoreChanges = GetScoreChange(Event.Player, Event);
    } else {
        Event.ScoreChanges.assign(Parent.GameInfo.PlayerStates.size(), 0);
    }
}

std::optional<FTranscriptEvent> ConcealedKong::FilterCall(const FTranscriptEvent& Event) const {
    if (!Options.bTilesHidden) {
        return {};
    }
    auto Filtered = Event;
    Filtered.Data[1] = static_cast<int32>(TileSuit::Flower);
    Filtered.Data[2] = 0;
    for (auto& Tile : Filtered.Tiles) {
        Tile = TileVisibility::ForOpponent(Tile);
    }
    return Filtered;
}

void ConcealedKong::ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) {
    // The last tile is the one offered for Ron. Keep the other three until it passes.
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Visibility.RemoveFromHand(Hand, Event.Player, Event.Tiles.back());
    if (Event.Type == TranscriptEventType::CallFirstPhase) {
        Parent.NextPickPlayer = Parent.GetNextPlayer(Event.Player);
        Parent.NextDiscardPlayer = -1;
        return;
    }
    ApplyCallSecondPhase(Visibility, Event);
}

void ConcealedKong::ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) {
    auto& Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.Exposures.emplace_back(GetExposure(Event));
    for (std::size_t i = 0; i + 1 < Event.Tiles.size(); ++i) {
        Visibility.RemoveFromHand(Hand, Event.Player, Event.Tiles[i]);
    }
    SetNextPick(Event.Player, 1, true);
}

std::vector<int32> ConcealedKong::GetScoreChange(int32 Player,
                                                 const FTranscriptEvent& Event) const {
    std::vector<int32> ScoreChanges(Parent.GameInfo.PlayerStates.size());
    return ScoreChanges;
}
