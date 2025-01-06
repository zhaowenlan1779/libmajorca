// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

// This contains the main search algorithm implementations.

#pragma once

#include <optional>
#include <vector>
#include "Core/MahjongRule.h"

enum class CombinationType {
    None,
    ChowPungKong,
    Chow,
    Pung,
    PungKong,
    Kong,
    Quint,
    Sextet,
    Pair,
    Single,
    Special_FourteenCardinalsPure,
    Special_FourteenCardinalsRegular,
    Count,
};

struct Combination {
    CombinationType Type;
    ExposureType Exposure = ExposureType::None;
    int32 ExposureIdx = -1;
    std::vector<FTile> Tiles;
    std::vector<FTile> OriginalTiles;

    std::strong_ordering operator<=>(const Combination& other) const;
};

using CombinationPattern = std::vector<CombinationType>;

// PureHand is required to be sorted by first separating wilds from other tiles, and then sorting
// both separately, and then concatenating.
struct CombinationSearchResult {
    std::vector<Combination> Combinations;
    int32 LastTileIndexInCombination = -1;
};
// The limits apply to wild assigned tiles plus real tiles, BUT only applies if there is any
// wild assigned tiles among them (i.e. if there are in fact 5 tiles in hand, it is okay)
// This is because waiting forms allow for a virtual fifth tile so long as they are not all in
// the pure hand
std::vector<CombinationSearchResult> SearchCombinations(
    const FHand& SortedHand, const CombinationPattern& Pattern, const std::vector<FTile>& AllTiles,
    const std::optional<FTile>& LastTile = {}, bool EarlyReturn = false,
    bool DisallowIdenticalPairs = false, int32 LimitNumSameTiles = 4);

// Prefers pure to non-pure forms. Always early returns.
enum FourteenCardinalResults {
    None,
    Regular,
    Pure,
};
FourteenCardinalResults SearchFourteenCardinals(const FHand& SortedHand,
                                                const std::optional<FTile>& LastTile = {});

struct AllowedCall {
    std::vector<FTile> TilesInHand;
    FTile FirstTile;
};

std::vector<AllowedCall> FindCalls(const FHand& SortedHand, const FTile& TileToCall,
                                   ExposureType Type, const std::vector<FTile>& AllTiles,
                                   bool bExtended = false);

void SortHand(FHand& Hand);
