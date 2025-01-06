// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <map>
#include <memory>
#include <span>
#include "Core/MahjongRule.h"
#include "Core/SearchCombination.h"

class WinMatcher;

class PatternMatcher {
public:
    explicit PatternMatcher(WinMatcher& InParent);
    virtual ~PatternMatcher();

    // Empty for patterns applying to the whole hand
    virtual std::vector<CombinationType> GetTargetCombinations() const = 0;
    virtual bool FindPattern(int32 Player, const std::vector<Combination>& Combinations,
                             int32 LastTileIndexInCombination) const = 0;

    virtual int32 GetPatternID() const = 0;

    // The exact meaning of this is determined by the upper layer (WinMatcher)
    virtual int32 GetBaseScore(int32 Player) const = 0;

protected:
    const FGameInfo& GameInfo() const;
    std::span<const FTranscriptEvent> Transcript() const;
    bool IsHandConcealed(int32 Player) const;
    bool IsTsumo() const;
    bool IsCombinationConcealed(const Combination& Combination) const;
    int32 GetNumRemainingTiles() const;

    WinMatcher& Parent;
};

template <typename Options, typename... Args>
std::map<int32, std::unique_ptr<PatternMatcher>> MakeMany(WinMatcher& Parent, const Options& Opt) {
    std::vector<std::unique_ptr<PatternMatcher>> Objs;
    Objs.reserve(sizeof...(Args));
    (..., Objs.emplace_back(std::make_unique<Args>(Parent, Opt)));

    std::map<int32, std::unique_ptr<PatternMatcher>> Out;
    for (auto& It : Objs) {
        Out.emplace(It->GetPatternID(), std::move(It));
    }
    return Out;
}

std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>>
SortPatternsTopologically(std::map<int32, std::unique_ptr<PatternMatcher>> Patterns,
                          std::map<int32, std::vector<int32>> PatternRelations);
