// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <vector>
#include "Core/CommonMahjongCommon.h"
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
class CommonMahjong : public CommonMahjongCommon {
public:
    explicit CommonMahjong(CommonMahjongMatch& Parent, FGameInfo InitGameInfo);
    virtual ~CommonMahjong() override;

    virtual void OnGameStart();
    virtual void OnCharlestonEnd();

protected:
    CommonMahjong(CommonMahjongMatch& Parent, FGameInfo InitGameInfo,
                  const CommonMahjongOptions& Options);

    virtual bool ProcessInput(int32 Player, FTranscriptEvent Event);

    virtual int32 GetStartingHandSize(int32 Player) const;

    virtual int32 GetPickNumTiles() const {
        return 1;
    }
    virtual void PlayerPick();

    virtual bool HandleDiscard(int32 Player, FTranscriptEvent Event);
    virtual bool HandleCall(int32 Player, FTranscriptEvent Event);
    virtual bool HandlePass(int32 Player);

    struct AllowedCalls {
        std::vector<std::pair<int32, CallType>> Calls;
        bool bAllowSimultaneous = false;
        std::vector<FTranscriptEvent> Responses;
    };
    virtual std::vector<AllowedCalls> GetAllowedCalls() const;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const;
    virtual void ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase);
    virtual void ResetPendingCalls();

    virtual void OnWallGame();
    virtual void CheckWallGameAutoDeclaration();
    virtual bool HandleWallGameDeclaration(int32 Player, FTranscriptEvent Event);

    virtual void AddPendingWin(FTranscriptEvent Event);
    virtual void PlayerChonbo(int32 Player, ChonboReason Reason);
    virtual void ProcessPendingWins();
    virtual void RevealWinSnapshots();
    virtual bool CheckGameEnd();

    void ApplyEvent(FTranscriptEvent ActualEvent,
                    std::optional<FTranscriptEvent> FilteredEvent = {}, bool bApplyScore = false);

    CommonMahjongMatch& Parent;
    std::unique_ptr<Charleston> CharlestonManager;

    std::vector<FTile> WallData;

    enum class GameState {
        Charleston,
        Playing,
        WallGameDeclarations,
    };
    GameState State = GameState::Charleston;

    std::vector<AllowedCalls> PendingCalls;

    std::optional<FTranscriptEvent> PendingDelayedCall;
    bool bPendingDelayedCallCancelIfRon = false;

    std::vector<FTranscriptEvent> PendingWins;
    std::vector<int32> TenPaiDeclarations;
    int32 WallGameDeclarationStartingPlayer = -1;

    friend class MahjongCall;
    friend class CommonMahjongMatch;
};
