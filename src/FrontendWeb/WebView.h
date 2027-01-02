#pragma once

#include <string>
#include <boost/json/object.hpp>
#include "Core/Common.h"

class CommonMahjongPlayer;
class Gauntlet;
struct FTile;
struct RiichiWinOptions;

namespace MajorcaWeb {

std::string TileName(const FTile& Tile);

// Pass the client view belonging to Self. During play hand indices match PureHand.
boost::json::object WebView(const CommonMahjongPlayer& Player, int32 Self, int32 Humans,
                            const RiichiWinOptions* Rules, const Gauntlet* Series = nullptr);
inline boost::json::object WebView(const CommonMahjongPlayer& Player, int32 Self, int32 Humans,
                                   const RiichiWinOptions& Rules) {
    return WebView(Player, Self, Humans, &Rules);
}

} // namespace MajorcaWeb
