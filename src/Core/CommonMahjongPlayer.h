// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"

// Client implementation corresponding to CommonMahjong

class CommonMahjongPlayer : public MahjongPlayer, public virtual CommonMahjongCommon {
public:
    explicit CommonMahjongPlayer(MahjongClientSystem& System, CommonMahjongOptions Options);
    virtual ~CommonMahjongPlayer() override;

    virtual std::vector<std::pair<CallType, AllowedEvents>> GetAllowedCalls() const;
    virtual const MahjongCall& GetCall(CallType Type) const;

    virtual void UpdateAllowedCalls();

    bool HasMatchEnded() const {
        return State == GameState::MatchEnd;
    }

protected:
    virtual int32 GetPickNumTiles() const {
        return 1;
    }

    virtual void ProcessEvent(FTranscriptEvent Event) override;

    virtual void HandleGameStart(const FTranscriptEvent& Event);
    virtual void HandlePick(const FTranscriptEvent& Event);
    virtual void HandleDiscard(const FTranscriptEvent& Event);
    virtual void HandleCall(const FTranscriptEvent& Event);
    virtual void HandleWin(const FTranscriptEvent& Event);
    virtual void HandleChonbo(const FTranscriptEvent& Event);
    virtual void HandleWallGame(const FTranscriptEvent& Event);
    virtual void HandleWallGameDeclaration(const FTranscriptEvent& Event);
    virtual void HandleGameEnd(const FTranscriptEvent& Event);
    virtual void HandleRevealDora(const FTranscriptEvent& Event);
    virtual void HandleRevealUraDora(const FTranscriptEvent& Event);
    virtual void HandleRevealWinSnapshot(const FTranscriptEvent& Event);

    virtual void OnCharlestonEnd();
    virtual bool NeedWallGameDeclaration() const;

    MahjongClientSystem& System;

    enum class GameState {
        InitialDeal,
        Charleston,
        Playing,
        WallGameDeclarations,
        GameEnd,
        MatchEnd,
    };
    GameState State = GameState::InitialDeal;

    std::vector<FGameTranscript> MatchTranscript;
    std::vector<std::pair<CallType, AllowedEvents>> CurrentAllowedCalls;

    bool bHasPendingDelayedCall = false;
    bool bPendingDelayedCallCancelIfRon = false;
};
