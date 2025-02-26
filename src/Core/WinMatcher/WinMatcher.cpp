// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <map>
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

std::strong_ordering WinningCombination::operator<=>(const WinningCombination& Other) const {
    if (const auto Ordering = BaseScore <=> Other.BaseScore; std::is_neq(Ordering)) {
        return Ordering;
    }
    if (const auto Ordering = Han <=> Other.Han; std::is_neq(Ordering)) {
        return Ordering;
    }
    return Fu <=> Other.Fu;
}

WinMatcher::WinMatcher(MahjongGameView& InParent, const WinMatcherOptions& InOptions)
    : Parent(InParent), Options(InOptions) {}
WinMatcher::~WinMatcher() = default;

const std::vector<FTile>& WinMatcher::AllTiles() const {
    return Parent.AllTiles();
}

const FGameInfo& WinMatcher::GameInfo() const {
    return Parent.GameInfo;
}

std::span<const FTranscriptEvent> WinMatcher::Transcript() const {
    const auto& mTranscript = Parent.Transcript;
    return {mTranscript.begin(), mTranscript.begin() + GetLastEventIndex() + 1};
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

int32 WinMatcher::GetLastEventIndex() const {
    const auto& mTranscript = Parent.Transcript;
    int32 Idx = mTranscript.size() - 1;
    while (Idx >= 0 && mTranscript[Idx].Type == TranscriptEventType::Call &&
           (mTranscript[Idx].Data[0] == static_cast<int32>(CallType::Ron) ||
            mTranscript[Idx].Data[0] == static_cast<int32>(CallType::Tsumo))) {
        --Idx;
    }
    return Idx;
}

std::vector<int32> WinMatcher::GetWallGameScoreChanges(
    std::vector<int32> TenPaiDeclarations) const {

    return std::vector<int32>(Parent.GameInfo.PlayerStates.size(), 0);
}
