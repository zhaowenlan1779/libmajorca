#include "Network/Protocol.h"

#include <stdexcept>
#include <utility>

namespace MajorcaNet {
namespace json = boost::json;
namespace {
int32 Integer(const json::value& V) {
    if (!V.is_int64() || !std::in_range<int32>(V.as_int64()))
        throw std::invalid_argument("Expected signed 32-bit integer");
    return static_cast<int32>(V.as_int64());
}

template <typename T>
T Enum(const json::value& V) {
    const int32 Value = Integer(V);
    if (!IsValidEnumValue<T>(Value))
        throw std::invalid_argument("Invalid event enum");
    return static_cast<T>(Value);
}

std::vector<int32> Numbers(const json::value& V) {
    std::vector<int32> Result;
    for (const auto& Number : V.as_array())
        Result.push_back(Integer(Number));
    return Result;
}
} // namespace

json::object Encode(const FTranscriptEvent& E) {
    json::array Tiles;
    for (const auto& Tile : E.Tiles)
        Tiles.emplace_back(
            json::array{static_cast<int>(Tile.Suit), Tile.Rank, static_cast<int>(Tile.Type)});
    return {{"type", static_cast<int>(E.Type)},
            {"player", E.Player},
            {"tiles", std::move(Tiles)},
            {"data", json::value_from(E.Data)},
            {"scores", json::value_from(E.ScoreChanges)},
            {"drawn", E.bIsLastPickedTile},
            {"source", E.WinSourceIndex},
            {"disqualified", E.bDisqualifiesPlayer}};
}

FTranscriptEvent Decode(const json::value& Record) {
    const auto& Obj = Record.as_object();
    FTranscriptEvent Event{.Type = Enum<TranscriptEventType>(Obj.at("type")),
                           .Player = Integer(Obj.at("player")),
                           .Data = Numbers(Obj.at("data")),
                           .ScoreChanges = Numbers(Obj.at("scores")),
                           .bIsLastPickedTile = Obj.at("drawn").as_bool(),
                           .WinSourceIndex = Integer(Obj.at("source")),
                           .bDisqualifiesPlayer = Obj.at("disqualified").as_bool()};
    if (Event.Player < -1 || Event.Player >= 4 || Event.WinSourceIndex < -1)
        throw std::invalid_argument("Invalid event index");
    for (const auto& V : Obj.at("tiles").as_array()) {
        const auto& T = V.as_array();
        if (T.size() != 3)
            throw std::invalid_argument("Invalid tile");
        const auto Rank = Integer(T[1]);
        if (Rank < -1 || Rank > 9)
            throw std::invalid_argument("Invalid tile rank");
        Event.Tiles.push_back({Enum<TileSuit>(T[0]), Rank, Enum<TileType>(T[2])});
    }
    return Event;
}
} // namespace MajorcaNet
