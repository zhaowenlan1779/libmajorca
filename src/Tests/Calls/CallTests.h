// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/CommonMahjong.h"
#include "Core/MahjongRule.h"
#include "Core/WinMatcher/WinMatcher.h"


class MahjongServerSystem;
class WinMatcher;

class DummyCommonMahjong : public CommonMahjong {
public:
    explicit DummyCommonMahjong(CommonMahjongMatch& Parent, FGameInfo InitGameInfo)
        : CommonMahjongCommon(Parent.GetOptions()), CommonMahjong(Parent, std::move(InitGameInfo)) {}

    const std::vector<FTranscriptEvent>& GetPendingWins() const {
        return PendingWins;
    }
};

std::pair<std::unique_ptr<MahjongServerSystem>, DummyCommonMahjong&> MakeDummyMahjong();

class DummyWinMatcher : public WinMatcher {
public:
    using WinMatcher::WinMatcher;
    virtual ~DummyWinMatcher() override = default;

    virtual bool IsWinningInForm(const FHand& SortedHand) const override {
        return false;
    }

    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile,
        bool ExitEarly = false,
        const std::pair<FGameInfo, std::size_t>* WinSnapshot = nullptr) const override {
        return {};
    }

    virtual std::vector<int32> CalculateScoreChanges(const FTranscriptEvent& Event,
                                                     const WinningCombination& Win) const override {
        return {0, 0, 0, 0};
    }

    virtual std::vector<int32> GetChonboScoreChanges(int32 Player) const override {
        return {0, 0, 0, 0};
    }

    virtual bool IsRonAllowed(int32 Player) const override {
        return false;
    }
};
