// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <queue>
#include "Core/WinMatcher/Patterns/Pattern.h"
#include "Core/WinMatcher/WinMatcher.h"

PatternMatcher::PatternMatcher(WinMatcher& InParent) : Parent(InParent) {}
PatternMatcher::~PatternMatcher() = default;

const FGameInfo& PatternMatcher::GameInfo() const {
    return Parent.GameInfo();
}
const std::vector<FTranscriptEvent>& PatternMatcher::Transcript() const {
    return Parent.Transcript();
}
bool PatternMatcher::IsHandConcealed(int32 Player) const {
    return Parent.IsHandConcealed(Player);
}
bool PatternMatcher::IsTsumo() const {
    return Parent.IsTsumo();
}
bool PatternMatcher::IsCombinationConcealed(const Combination& Combination) const {
    return Parent.IsCombinationConcealed(Combination);
}
int32 PatternMatcher::GetNumRemainingTiles() const {
    return Parent.GetNumRemainingTiles();
}

std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>>
SortPatternsTopologically(std::map<int32, std::unique_ptr<PatternMatcher>> Patterns,
                          std::map<int32, std::vector<int32>> PatternRelations) {

    std::map<int32, int32> InDeg;
    for (const auto& [Node, Children] : PatternRelations) {
        for (const auto& Child : Children) {
            ++InDeg[Child];
        }
    }

    std::queue<int32> FreeNodes;
    for (const auto& [Id, _] : Patterns) {
        if (!InDeg.count(Id)) {
            FreeNodes.emplace(Id);
        }
    }

    std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>> Out;
    while (!FreeNodes.empty()) {
        const int32 Node = FreeNodes.front();
        FreeNodes.pop();

        if (PatternRelations.count(Node)) {
            for (const auto& Child : PatternRelations.at(Node)) {
                if (--InDeg[Child] == 0) {
                    FreeNodes.emplace(Child);
                }
            }
        }
        Out.emplace_back(Node, std::move(Patterns[Node]), std::move(PatternRelations[Node]));
    }
    return Out;
}
