// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <map>
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

bool WinningCombination::operator<(const WinningCombination& Other) const {
    if (BaseScore < Other.BaseScore) {
        return true;
    }
    if (BaseScore > Other.BaseScore) {
        return false;
    }
    if (Han < Other.Han) {
        return true;
    }
    if (Han > Other.Han) {
        return false;
    }
    return Fu < Other.Fu;
}

WinMatcher::WinMatcher(MahjongGameView& InParent, const WinMatcherOptions& InOptions)
    : Parent(InParent), Options(InOptions) {}
WinMatcher::~WinMatcher() = default;

const std::vector<FTile>& WinMatcher::AllTiles() const {
    return Parent.AllTiles;
}

const FGameInfo& WinMatcher::GameInfo() const {
    return Parent.GameInfo;
}

const std::vector<FTranscriptEvent>& WinMatcher::Transcript() const {
    return Parent.Transcript;
}

bool WinMatcher::IsHandConcealed(int32 Player) const {
    const auto& Exposures = GameInfo().PlayerStates[Player].Hand.Exposures;
    return std::find_if(Exposures.begin(), Exposures.end(), [](const FExposure& Exposure) {
        return Exposure.Type != ExposureType::ConcealedKong &&
               Exposure.Type != ExposureType::Flowers && Exposure.Type != ExposureType::Win;
    }) == Exposures.end();
}

bool WinMatcher::IsTsumo() const {
    const auto& mTranscript = Transcript();
    if (mTranscript.empty()) {
        return true;
    }
    return mTranscript.back().Type == TranscriptEventType::Pick;
}

bool WinMatcher::IsCombinationConcealed(const Combination& Combination) const {
    return Combination.Exposure == ExposureType::None ||
           Combination.Exposure == ExposureType::ConcealedKong ||
           (Combination.Exposure == ExposureType::Win && IsTsumo());
}

int32 WinMatcher::GetNumRemainingTiles() const {
    return Parent.GetNumRemainingTiles();
}

std::vector<FTile> WinMatcher::GetWaitingTilesInForm(const FHand& Hand) const {
    std::map<std::pair<TileSuit, int32>, int32> CountInPureHand;
    for (const auto& Tile : Hand.PureHand) {
        ++CountInPureHand[{Tile.Suit, Tile.Rank}];
    }
    std::vector<FTile> Out;
    for (const auto& Tile : AllTiles()) {
        if (Options.LimitNumRealTilesInPureHand > 0 &&
            CountInPureHand[{Tile.Suit, Tile.Rank}] >= Options.LimitNumRealTilesInPureHand) {
            continue;
        }
        auto NewHand = Hand;
        NewHand.PureHand.emplace_back(Tile);
        SortHand(NewHand);
        if (IsWinningInForm(NewHand)) {
            Out.emplace_back(Tile);
        }
    }
    return Out;
}
