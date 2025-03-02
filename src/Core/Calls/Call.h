// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <optional>
#include <variant>
#include <vector>
#include "Core/MahjongRule.h"
#include "Core/SearchCombination.h"

class CommonMahjong;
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

    // Called on the server
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) = 0;

    // Called on the client
    virtual void OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {}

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

    virtual void ExecuteCallSecondPhase(CommonMahjong& Game, const FTranscriptEvent& Event) {}
    virtual void OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {}

protected:
    // Helper functions
    void ApplyEvent(CommonMahjong& Game, FTranscriptEvent ActualEvent,
                    const std::optional<FTranscriptEvent>& FilteredEvent = {},
                    bool bApplyScore = false) const;
    void AddPendingWin(CommonMahjong& Game, const FTranscriptEvent& Event) const;

    void SetNextPick(int32 Player, int32 NumTiles, bool bFromBack);

    std::optional<FTranscriptEvent> GetEventToCall() const;
    bool HasInHand(int32 Player, std::vector<FTile> AdditionalTiles,
                   const std::vector<FTile>& Tiles) const;

    MahjongGameView& Parent;
};
