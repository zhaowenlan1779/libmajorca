#include <catch2/catch_test_macros.hpp>
#include "Network/Protocol.h"

namespace {
using namespace MajorcaNet;
namespace json = boost::json;

TEST_CASE("Network records preserve filtered tiles, scores and win metadata") {
    FTranscriptEvent E{.Type = TranscriptEventType::Win,
                       .Player = 3,
                       .Tiles = ParseTilesSpec("0s5p3z"),
                       .Data = {2, -1},
                       .ScoreChanges = {-8000, 0, 0, 9000},
                       .bIsLastPickedTile = true,
                       .WinSourceIndex = 43,
                       .bDisqualifiesPlayer = true};
    E.Tiles.push_back({TileSuit::Flower, 0});
    E.Tiles.push_back({TileSuit::Wild, -1});
    auto Record = json::parse(json::serialize(Encode(E)));
    CHECK(Decode(Record) == E);
    Record.at("tiles").at(0).at(0) = 256;
    CHECK_THROWS(Decode(Record));
    Record = Encode(E);
    Record.at("type") = -1;
    CHECK_THROWS(Decode(Record));
    Record = Encode(E);
    Record.at("scores").at(1) = 1.25;
    CHECK_THROWS(Decode(Record));
}
} // namespace
