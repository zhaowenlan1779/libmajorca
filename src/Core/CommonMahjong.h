// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <tuple>
#include <vector>
#include "Core/MahjongRule.h"

class Charleston;
class MahjongCall;
class WinMatcher;
class CommonMahjongMatch;

// The most generic Mahjong backend implementation, making no assumptions on the
// available calls, the forms of hands, etc
//
// Main loop: Player picks a number of tiles - Player discards a number of tiles -
// Some other player may call the tile - Player discards a number of tiles
class CommonMahjong : public MahjongGameView, public MahjongBackend {
public:
    explicit CommonMahjong(CommonMahjongMatch& Parent, FGameInfo InitGameInfo);
    virtual ~CommonMahjong() override;

    virtual void OnCharlestonEnd();

protected:
    virtual const std::vector<FTile>& AllTiles() const override;
    virtual bool ProcessInput(int32 Player, const FTranscriptEvent& Event) override;

    virtual void OnGameStart();
    virtual int32 GetStartingHandSize(int32 Player) const;

    virtual int32 GetPickNumTiles() const {
        return 1;
    }
    virtual void PlayerPick();
    
    virtual bool HandleDiscard(int32 Player, const FTranscriptEvent& Event);
    virtual bool CanDiscardNumTiles(int32 Num) const {
        return Num == 1;
    }
    virtual bool ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) {
        return true;
    }

    virtual bool HandleCall(int32 Player, const FTranscriptEvent& Event);
    virtual void HandlePass(int32 Player);

    struct AllowedCalls {
        std::vector<std::pair<int32, CallType>> Calls;
        bool bAllowSimultaneous = false;
    };
    virtual std::vector<AllowedCalls> GetAllowedCalls() const;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const;
    virtual void ExecuteCall(const FTranscriptEvent& Event);
    virtual void ResetPendingCalls();

    virtual void OnWallGame();
    virtual void CheckWallGameAutoDeclaration();
    virtual bool HandleWallGameDeclaration(int32 Player, const FTranscriptEvent& Event);

    virtual void AddPendingWin(const FTranscriptEvent& Event);
    virtual void PlayerChonbo(int32 Player, ChonboReason Reason);
    virtual void ProcessPendingWins();
    virtual bool CheckGameEnd();

    void ApplyEvent(FTranscriptEvent ActualEvent,
                    const std::optional<FTranscriptEvent>& FilteredEvent = {},
                    bool bApplyScore = false,
                    bool bAddRemainderToRiichi = true);
    void GameEnd(const FTranscriptEvent& Event);

    CommonMahjongMatch& Parent;
    std::unique_ptr<Charleston> Charleston;
    std::unique_ptr<WinMatcher> WinMatch;

    // Should be populated by a derived class
    std::vector<std::tuple<CallType, CallOrdering, std::unique_ptr<MahjongCall>>> Calls;
    std::vector<FTile> WallData;

    enum class GameState {
        Charleston,
        Playing,
        WallGameDeclarations,
    };
    GameState State = GameState::Charleston;

    std::vector<AllowedCalls> PendingCalls;
    std::vector<std::vector<FTranscriptEvent>> PendingCallEvents;

    std::vector<FTranscriptEvent> PendingWins;
    std::vector<int32> TenPaiDeclarations;
    int32 WallGameDeclarationStartingPlayer = -1;

    friend class MahjongCall;
    friend class CommonMahjongMatch;
};
