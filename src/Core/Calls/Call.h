// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <optional>
#include <variant>
#include <vector>
#include "Core/MahjongRule.h"
#include "Core/SearchCombination.h"
#include "Core/TileVisibility.h"

struct MahjongGameView;
struct WinningCombination;

struct AllowedEvent {
    FTranscriptEvent Event;
    int32 CalledTileIndex = -1;
};

struct AllowedEvents {
    // The tiles within can be substituted with tiles of the same suit & rank, unless last picked
    // tile is forced
    std::vector<AllowedEvent> Calls;
    bool bForceSelectLastPickedTile = false;
};

class MahjongCall {
public:
    explicit MahjongCall(MahjongGameView& InParent) : Parent(InParent) {};
    virtual ~MahjongCall() = default;

    virtual bool CheckCall(int32 PlayerIdx, const FHand& SortedHand) const {
        return false;
    }
    virtual AllowedEvents GetAllowedEvents(int32 PlayerIdx, const FHand& SortedHand) const = 0;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const = 0;

    // Server only. Complete the event before anyone applies it.
    virtual void ResolveCall(FTranscriptEvent& Event) const {}
    virtual std::optional<FTranscriptEvent> FilterCall(const FTranscriptEvent& Event) const {
        return {};
    }

    // Both roles apply the event to their own view, before recording it.
    virtual void ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) {}
    virtual void ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) {}

    virtual bool RequiresDiscardAfterExposure() const {
        return false;
    }

    // Calls that are declared and then only executed in full once the tile has been checked
    // for a Ron call.
    virtual bool HasPriorityOverDelayExecution() const {
        return false;
    }
    virtual bool ShouldDelayExecution() const {
        return false;
    }
    virtual bool IsCancelIfRon() const {
        return false;
    }

protected:
    void SetNextPick(int32 Player, int32 NumTiles, bool bFromBack);

    std::optional<FTranscriptEvent> GetEventToCall() const;
    bool HasInHand(int32 Player, std::vector<FTile> AdditionalTiles,
                   const std::vector<FTile>& Tiles) const;

    MahjongGameView& Parent;
};
