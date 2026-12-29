#pragma once

#include <array>
#include <span>
#include "Core/MahjongRule.h"

namespace RiichiHand {
// Standard Riichi tiles. Red and regular fives share a slot.
using Counts = std::array<int, 34>;
int Index(FTile Tile);
FTile TileAt(int Index);
Counts CountTiles(std::span<const FTile> Tiles);
// Excludes flowers, which do not fill a group in the hand.
int ExposureCount(const FHand& Hand);
// -1 for a complete hand, 0 for tenpai. Does not consider yaku or tile visibility.
int Shanten(const Counts& Hand, int NumExposures = 0);
} // namespace RiichiHand
