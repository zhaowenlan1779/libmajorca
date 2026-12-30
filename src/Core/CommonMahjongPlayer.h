// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"

// Client implementation corresponding to CommonMahjong

class CommonMahjongPlayer : public MahjongPlayer, public CommonMahjongCommon {
public:
    explicit CommonMahjongPlayer(MahjongClientSystem& System, CommonMahjongOptions Options);
    virtual ~CommonMahjongPlayer() override;

    virtual std::vector<std::pair<CallType, AllowedEvents>> GetAllowedCalls() const;
    virtual const MahjongCall& GetCall(CallType Type) const;

    virtual void UpdateAllowedCalls();

    bool HasMatchEnded() const {
        return State == GameState::MatchEnd;
    }

    bool RanksAhead(int32 A, int32 B) const {
        const auto& Opening = MatchTranscript.empty() ? GameInfo.CommonData
                                                       : MatchTranscript.front().CommonData;
        const auto& Scores = GameInfo.PlayerPersistentStates;
        return Options.RanksAhead(Scores[A].Score, Opening.PlayerSeats[A], Scores[B].Score,
                                  Opening.PlayerSeats[B]);
    }

protected:
    virtual void ProcessEvent(FTranscriptEvent Event) override;

    virtual void HandleGameStart(const FTranscriptEvent& Event);
    virtual void OnCharlestonEnd();

    MahjongClientSystem& System;

    std::vector<FGameTranscript> MatchTranscript;
    std::vector<std::pair<CallType, AllowedEvents>> CurrentAllowedCalls;
};
