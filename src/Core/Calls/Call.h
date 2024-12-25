// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <optional>
#include <vector>
#include "MahjongRule.h"

class CommonMahjong;
struct WinningCombination;

class MahjongCall {
public:
    explicit MahjongCall(MahjongGameView& InParent) : Parent(InParent) {};
    virtual ~MahjongCall() = default;

    virtual bool IsBeforeDiscard() const {
        return false;
    }
    virtual bool CheckCall(int32 PlayerIdx, const FHand& SortedHand) const {
        return false;
    }
    virtual bool ValidateCall(const FTranscriptEvent& Event) const = 0;

    // Called on the server
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) = 0;

    // Called on the client
    virtual void OnEvent(const FTranscriptEvent& Event) = 0;

protected:
    // Helper functions
    void ApplyEvent(CommonMahjong& Game, FTranscriptEvent ActualEvent,
                    const std::optional<FTranscriptEvent>& FilteredEvent = {},
                    bool bAddRemainderToRiichi = true) const;
    void OnWinningHand(CommonMahjong& Game, int32 Player, std::vector<int32> ScoreChanges) const;
    void OnChonbo(CommonMahjong& Game, int32 Player, std::vector<int32> ScoreChanges) const;

    void SetNextPick(int32 Player, int32 NumTiles, bool bFromBack);

    std::vector<FTile> GetTilesToCall() const;
    bool HasInHand(int32 Player, std::vector<FTile> AdditionalTiles,
                   const std::vector<FTile>& Tiles) const;

    void RemoveTileFromUnknownPureHand(int32 Player, const FTile& Tile) const;

    MahjongGameView& Parent;
};
