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

const std::vector<FTile>& WinMatcher::WallTiles() const {
    return Parent.WallTiles();
}

const FGameInfo& WinMatcher::GameInfo() const {
    return WinSnapshot ? WinSnapshot->first : Parent.GameInfo;
}

std::span<const FTranscriptEvent> WinMatcher::Transcript() const {
    const auto& mTranscript = Parent.Transcript;
    return std::span{mTranscript}.first(GetLastEventIndex() + 1);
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
    return GameInfo().GetNumRemainingTiles();
}

FTile WinMatcher::TileForFormCheck(FTile Tile) const {
    if (Options.bWaitingInFormUsesVirtualTiles) {
        Tile.Type = TileType::Virtual;
    }
    return Tile;
}

std::vector<FTile> WinMatcher::GetWaitingTilesInForm(const FHand& Hand) const {
    struct Copies {
        int32 Pure = 0;
        int32 InExposures = 0;
    };
    std::map<FTile, Copies, TileComparatorSuitRank> Counts;
    for (const auto& Tile : Hand.PureHand) {
        if (!IsWildAssigned(Tile.Type) && Tile.Type != TileType::Virtual) {
            ++Counts[Tile].Pure;
        }
    }
    if (Options.LimitNumRealTilesInHand > 0) {
        for (const auto& Exposure : Hand.Exposures) {
            const auto& Tiles =
                Exposure.OriginalTiles.empty() ? Exposure.Tiles : Exposure.OriginalTiles;
            for (const auto& Tile : Tiles) {
                if (!IsWildAssigned(Tile.Type) && Tile.Type != TileType::Virtual) {
                    ++Counts[Tile].InExposures;
                }
            }
        }
    }

    std::vector<FTile> Out;
    for (const auto& Tile : AllTiles()) {
        const auto It = Counts.find(Tile);
        if (It != Counts.end() &&
            !Options.AllowsAnotherRealTile(It->second.Pure, It->second.InExposures)) {
            continue;
        }
        auto NewHand = Hand;
        NewHand.PureHand.emplace_back(TileForFormCheck(Tile));
        SortHand(NewHand);
        if (IsWinningInForm(NewHand)) {
            Out.emplace_back(Tile);
        }
    }
    return Out;
}

int32 WinMatcher::GetLastEventIndex() const {
    const auto& mTranscript = Parent.Transcript;
    const auto End = WinSnapshot ? WinSnapshot->second : mTranscript.size();
    if (End > mTranscript.size()) {
        return -1;
    }
    if (End < mTranscript.size() && mTranscript[End].Type == TranscriptEventType::Win) {
        return mTranscript[End].CheckedWinSourceIndex(End);
    }
    int32 Idx = static_cast<int32>(End) - 1;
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

std::optional<WinningCombination> WinMatcher::ScoreWin(
    int32 Player, const std::pair<FGameInfo, std::size_t>* InWinSnapshot) const {

    WinSnapshot = InWinSnapshot;
    SCOPE_EXIT({ WinSnapshot = nullptr; });

    auto Hand = GameInfo().PlayerStates[Player].Hand;
    const auto Events = Transcript();
    if (Events.empty() || Events.back().Tiles.empty()) {
        return {};
    }
    auto Tile = Events.back().Tiles.back();
    if (IsTsumo() && Tile.Rank == 0 && !Hand.PureHand.empty()) {
        // Opponents see a masked pick. The reveal preserves draw order.
        Tile = Hand.PureHand.back();
    }
    if (!IsTsumo()) {
        Hand.PureHand.emplace_back(Tile);
    }
    SortHand(Hand);

    return ScoreWin(Player, Hand, Tile, false, InWinSnapshot);
}
