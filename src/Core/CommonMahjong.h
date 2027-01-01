// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <vector>
#include "Core/CommonMahjongCommon.h"
#include "Core/MahjongRule.h"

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

    virtual void PlayerPick();
    void SkipEmptyFlowerTurns();

    virtual bool HandleDiscard(int32 Player, FTranscriptEvent Event);
    virtual bool HandleCall(int32 Player, FTranscriptEvent Event);
    virtual bool HandlePass(int32 Player);
    virtual void ResolvePendingCalls();

    struct AllowedCalls {
        std::vector<std::pair<int32, CallType>> Calls;
        bool bAllowSimultaneous = false;
        std::vector<FTranscriptEvent> Responses;
    };
    virtual std::vector<AllowedCalls> GetAllowedCalls() const;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const;
    virtual void ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase);
    virtual void ResetPendingCalls();
    bool WinPrecedes(int32 A, int32 B, int32 First = -1) const;
    bool CanPreemptRon(const AllowedCalls& Group, int32 Player) const;
    void AnnounceCall(const FTranscriptEvent& Call);
    void PublishPreemptedCalls();

    virtual void OnWallGame();
    virtual void CheckWallGameAutoDeclaration();
    virtual bool HandleWallGameDeclaration(int32 Player, FTranscriptEvent Event);

    virtual void AddPendingWin(FTranscriptEvent Event);
    virtual void PlayerChonbo(int32 Player, ChonboReason Reason);
    virtual void ProcessPendingWins();
    void ContinueTurn();
    void RevealHand(int32 Player);
    virtual void RevealWinSnapshots();
    virtual bool CheckGameEnd();

    void PublishEvent(const FTranscriptEvent& Event,
                      const std::optional<FTranscriptEvent>& FilteredEvent = {});

    CommonMahjongMatch& Parent;

    std::vector<FTile> WallData;

    std::vector<AllowedCalls> PendingCalls;

    // Ron declarations are published later, once the winners have been determined.
    std::vector<FTranscriptEvent> PreemptedCalls;
    std::vector<FTranscriptEvent> PendingWins;
    std::vector<int32> TenPaiDeclarations;
    std::vector<int32> WallGameWinners;
    int32 WallGameDeclarationStartingPlayer = -1;
    int32 WallPaymentStartingPlayer = -1;

    friend class CommonMahjongMatch;
    friend class CharlestonRound;
    friend class SingleRoundCharleston;
};
