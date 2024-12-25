// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <random>
#include <tuple>
#include <vector>
#include "MahjongRule.h"

class MahjongCall;

struct CommonMahjongOptions {
    bool bSkipWinners = true;
    int32 NumSkippedPlayersToEndGame = 1;
    bool bChonboResultsInDisqualification = true;
    int32 NumDisqualifiedPlayersToEndGame = 1;
};

// The most generic Mahjong backend implementation, making no assumptions on the
// available calls, the forms of hands, etc
//
// Main loop: Player picks a number of tiles - Player discards a number of tiles -
// Some other player may call the tile - Player discards a number of tiles
class CommonMahjong : public MahjongGameView, public MahjongBackend {
public:
    explicit CommonMahjong(const CommonMahjongOptions& Options, std::vector<FTile> AllTiles,
                           std::vector<FTile> TileWall);
    virtual ~CommonMahjong() override;

protected:
    // Interfaces

    virtual void GameEnd(const FTranscriptEvent& Event);

    // The default implementation moves the transcript to match transcript,
    // clear pending calls and game info, reshuffles the walls, and deals the starting
    // hands to each player.
    virtual void NewGame();

    virtual void OnWinningHand(int32 Player, std::vector<int32> ScoreChanges);
    virtual void OnChonbo(int32 Player, std::vector<int32> ScoreChanges);
	virtual void CheckGameEnd();

    virtual int32 GetStartingPlayer() const {
        return (GameInfo.CommonData.GameIndex - 1) % GameInfo.PlayerStates.size();
    }
    virtual int32 GetStartingHandSize(int32 Player) const {
        return 13;
    }

    virtual bool CanDiscardNumTiles(int32 Num) const {
        return Num == 1;
    }
    virtual bool ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) const {
        return true;
    }
    virtual int32 GetPickNumTiles() const {
        return 1;
    }

    virtual int32 GetNextPlayer(int32 Player) const;

    // Get the permissible calls, in order of their priority
    // Riichi, Tsumo, Concealed Kong, etc are all treated as calls here
    struct AllowedCalls {
        std::vector<std::pair<int32, CallType>> Calls;
        bool bAllowSimultaneous = false;
    };
    virtual std::vector<AllowedCalls> GetAllowedCalls() const;

    virtual bool ValidateCall(const FTranscriptEvent& Event) const;
    virtual void ExecuteCall(const FTranscriptEvent& Event);

	virtual void ApplyEvent(FTranscriptEvent ActualEvent, const std::optional<FTranscriptEvent>& FilteredEvent = {},
	bool bAddRemainderToRiichi = true);

    // Internal functions

    virtual void StartMatch() override;
    virtual bool ProcessInput(int32 Player, const FTranscriptEvent& Event) override;
    virtual void PlayerPick();
    virtual bool HandleDiscard(int32 Player, const FTranscriptEvent& Event);
    virtual bool HandleCall(int32 Player, const FTranscriptEvent& Event);
    virtual void HandlePass(int32 Player);
    virtual void ResetPendingCalls();

    CommonMahjongOptions Options;

    std::unique_ptr<MahjongServer> Server;

    // Should be populated by a derived class
    enum class CallOrdering {
		BeforeDiscard, // Cannot call after a discard
        NoOrdering, // Earlier call first
        NextSeatOnly,
        NearestSeatFirst,
        AllowSimultaneous,
    };
    std::vector<std::tuple<CallType, CallOrdering, std::unique_ptr<MahjongCall>>> Calls;

    std::vector<FTile> WallTiles;
    std::vector<FTile> WallData;

    std::vector<FGameTranscript> MatchTranscript;
    std::vector<AllowedCalls> PendingCalls;
    std::vector<std::vector<FTranscriptEvent>> PendingCallEvents;

    std::random_device Rng;
    std::seed_seq SeedSeq;
    std::mt19937 Gen;

    friend class MahjongCall;
};
