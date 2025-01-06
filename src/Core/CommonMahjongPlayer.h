// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"

class MahjongCall;

// Client implementation corresponding to CommonMahjong

class CommonMahjongPlayer : public MahjongGameView, public MahjongPlayer {
public:
    explicit CommonMahjongPlayer(MahjongFrontend& Frontend);
    virtual ~CommonMahjongPlayer() override;

protected:
    virtual const std::vector<FTile>& AllTiles() const override;
    virtual void SendInput(const FTranscriptEvent& Event) override;
    virtual void ProcessEvent(const FTranscriptEvent& Event) override;

    virtual void HandleGameStart(const FTranscriptEvent& Event);
    virtual void HandlePick(const FTranscriptEvent& Event);
    virtual void HandleDiscard(const FTranscriptEvent& Event);
    virtual void HandleCall(const FTranscriptEvent& Event);
    virtual void HandleWin(const FTranscriptEvent& Event);
    virtual void HandleChonbo(const FTranscriptEvent& Event);
    virtual void HandleGameEnd(const FTranscriptEvent& Event);

    CommonMahjongOptions Options;
    MahjongFrontend& Frontend;
    std::unique_ptr<MahjongClient> Client;

    std::vector<std::tuple<CallType, CallOrdering, std::unique_ptr<MahjongCall>>> Calls;
    std::vector<FGameTranscript> MatchTranscript;
};
