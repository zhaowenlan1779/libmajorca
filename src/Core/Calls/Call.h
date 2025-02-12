// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <optional>
#include <variant>
#include <vector>
#include "Core/MahjongRule.h"
#include "Core/SearchCombination.h"

class CommonMahjong;
struct WinningCombination;

// In the extended version, the specified "tiles in hand" for each call are the actual tiles (before
// wild assignment), and only that tile should be used
struct AllowedCalls {
    std::vector<AllowedCall> Calls;
};

using AllowedEvents = std::variant<AllowedCalls, std::vector<FTranscriptEvent>>;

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
    virtual void OnEvent(const FTranscriptEvent& Event) {}

protected:
    // Helper functions
    void ApplyEvent(CommonMahjong& Game, FTranscriptEvent ActualEvent,
                    const std::optional<FTranscriptEvent>& FilteredEvent = {},
                    bool bApplyScore = false, bool bAddRemainderToRiichi = true) const;
    void AddPendingWin(CommonMahjong& Game, const FTranscriptEvent& Event) const;

    void SetNextPick(int32 Player, int32 NumTiles, bool bFromBack);

    std::vector<FTile> GetTilesToCall() const;
    bool HasInHand(int32 Player, std::vector<FTile> AdditionalTiles,
                   const std::vector<FTile>& Tiles) const;

    MahjongGameView& Parent;
};
