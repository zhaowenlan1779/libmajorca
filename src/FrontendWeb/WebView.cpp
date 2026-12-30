#include "FrontendWeb/WebView.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <boost/json.hpp>
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"

namespace MajorcaWeb {
namespace json = boost::json;

std::string TileName(const FTile& Tile) {
    if (Tile.Rank == 0)
        return "?";
    auto Name = Tile.ToString();
    if (Tile.Rank == 5 && IsAka(Tile.Type))
        Name.front() = '0';
    return Name;
}

namespace {
using Names = std::vector<std::string>;
using EventType = TranscriptEventType;

json::array Tiles(const std::vector<FTile>& Hand) {
    json::array Out;
    Out.reserve(Hand.size());
    for (const auto& Tile : Hand)
        Out.emplace_back(TileName(Tile));
    return Out;
}

json::array River(const FDiscards& Discards) {
    json::array Out;
    for (std::size_t i = 0; i < Discards.Tiles.size(); ++i) {
        const auto Orientation = Discards.TileOrientations[i];
        Out.emplace_back(json::object{{"tile", TileName(Discards.Tiles[i])},
                                      {"sideways", IsSideways(Orientation)},
                                      {"taken", Orientation == TileOrientation::Taken}});
    }
    return Out;
}

json::array Exposures(const FHand& Hand, const std::vector<int32>& Seats, int32 Owner) {
    json::array Out;
    for (const auto& Exposure : Hand.Exposures) {
        auto Row = Tiles(Exposure.Tiles);
        int32 Called = -1;
        if (Exposure.Type == ExposureType::ConcealedKong) {
            // Show the red five, if present, between the two tile backs.
            if (IsAka(Exposure.Tiles.front().Type))
                Row[1] = Row.front();
            if (IsAka(Exposure.Tiles.back().Type))
                Row[2] = Row.back();
            Row.front() = "?";
            Row.back() = "?";
        } else if (Exposure.CalledTileIndex >= 0) {
            // The position of the sideways tile identifies the supplier.
            const auto Distance = (Seats[Owner] - Seats[Exposure.FromPlayer] + 4) % 4;
            Called = Distance == 3 && Exposure.Type == ExposureType::OpenKong ? 3 : Distance - 1;
            auto Tile = std::move(Row[Exposure.CalledTileIndex]);
            Row.erase(Row.begin() + Exposure.CalledTileIndex);
            Row.insert(Row.begin() + Called, std::move(Tile));
        }
        // A semi-open kong keeps the original pung's called position. The
        // fourth tile was appended when the upgrade succeeded.
        Out.emplace_back(json::object{{"tiles", std::move(Row)}, {"called", Called},
                                      {"flowers", Exposure.Type == ExposureType::Flowers},
                                      {"added", Exposure.Type == ExposureType::SemiOpenKong}});
    }
    return Out;
}

std::string Status(const CommonMahjongPlayer& Player, const Names& Name) {
    // Keep the last public play visible across automatic draws and dora flips.
    for (auto It = Player.FullTranscript.rbegin(); It != Player.FullTranscript.rend(); ++It) {
        if (It->Type == EventType::WallGame || It->Type == EventType::WallGameDeclaration)
            return "Exhaustive draw";
        if (It->Type == EventType::Discard)
            return Name[It->Player] + " discarded " + TileName(It->Tiles.back());
        if (It->Type != EventType::Call && It->Type != EventType::CallFirstPhase)
            continue;
        const auto& Who = Name[It->Player];
        const auto Type = static_cast<CallType>(It->Data.front());
        if (IsKongCall(Type))
            return Who + " declared kan";
        if (Type == CallType::Riichi)
            return Who + " declared riichi";
        if (Type == CallType::Flower)
            return Who + " extracted " + TileName(It->Tiles.front());
        if (Type == CallType::Chow || Type == CallType::Pung)
            return Who + (Type == CallType::Chow ? " called chi" : " called pon");
    }
    return "Dealer - " + Name[Player.GetStartingPlayer()];
}

std::string PatternName(int32 Id) {
    // Pattern IDs are contiguous in RiichiPatterns order.
    static constexpr std::array Patterns{"Thirteen orphans",
                                         "Thirteen orphans (13 waits)",
                                         "Four concealed triplets",
                                         "Four concealed triplets (single wait)",
                                         "Big three dragons",
                                         "Little four winds",
                                         "Big four winds",
                                         "All honors",
                                         "All green",
                                         "All terminals",
                                         "Nine gates",
                                         "Pure nine gates",
                                         "Four kans",
                                         "Tenhou",
                                         "Chiihou",
                                         "Renhou",
                                         "Riichi",
                                         "Ippatsu",
                                         "Menzen tsumo",
                                         "Pinfu",
                                         "Tanyao",
                                         "Iipeikou",
                                         "White dragon",
                                         "Green dragon",
                                         "Red dragon",
                                         "Round wind",
                                         "Seat wind",
                                         "Yakuhai",
                                         "Rinshan kaihou",
                                         "Chankan",
                                         "Haitei",
                                         "Houtei",
                                         "Mixed triple sequence",
                                         "Pure straight",
                                         "Chanta",
                                         "Seven pairs",
                                         "All triplets",
                                         "Three concealed triplets",
                                         "Three kans",
                                         "Triple triplets",
                                         "All terminals and honors",
                                         "Little three dragons",
                                         "Double riichi",
                                         "Half flush",
                                         "Junchan",
                                         "Ryanpeikou",
                                         "Full flush",
                                         "Steal riichi",
                                         "All borrowed",
                                         "Dora",
                                         "Ura dora",
                                         "Red dora",
                                         "All red bonus",
                                         "Nuki bonus"};
    static_assert(Patterns.size() == ToPatternID(RiichiPatterns::FlowerBonus) + 1);
    return Id >= 0 && Id < static_cast<int32>(Patterns.size()) ? Patterns[Id] : "Yaku";
}

std::string EndTitle(GameEndReason Reason) {
    switch (Reason) {
    case GameEndReason::WallGame:
        return "Exhaustive draw";
    case GameEndReason::NineNine:
        return "Nine terminals and honors";
    case GameEndReason::FourWinds:
        return "Four identical winds";
    case GameEndReason::FourKongs:
        return "Four kans";
    case GameEndReason::FourRiichi:
        return "Four riichi";
    case GameEndReason::MultiRon:
        return "Multiple ron draw";
    case GameEndReason::Chonbo:
        return "Chonbo";
    default:
        return "Hand complete";
    }
}

json::object Result(const CommonMahjongPlayer& Player, const Names& Name, json::array& Players,
                    json::array& Ura, const RiichiWinOptions& Rules) {
    const auto& Info = Player.GameInfo;
    auto Title = EndTitle(static_cast<GameEndReason>(Player.Transcript.back().Data.front()));
    json::array Lines;
    const auto& End = Player.Transcript.back().Data;
    if (End.front() == static_cast<int32>(GameEndReason::WallGame) && End.size() > 2) {
        Title = "Nagashi mangan";
        for (std::size_t i = 2; i < End.size(); ++i)
            Lines.emplace_back(Name[End[i]] + " - Nagashi mangan");
    }
    json::array Wins;
    std::vector<int32> Changes(Name.size());
    // Riichi deposits have already been debited during play. Aggregate the
    // settlements, including simultaneous ron and any wall payments.
    for (const auto& Event : Player.Transcript) {
        if (Event.Type != EventType::Win && Event.Type != EventType::GameEnd &&
            Event.Type != EventType::Chonbo)
            continue;
        if (Event.Type == EventType::Chonbo)
            Lines.emplace_back(Name[Event.Player] + " incurred a penalty");
        for (std::size_t i = 0; i < Event.ScoreChanges.size(); ++i)
            Changes[i] += Event.ScoreChanges[i];
    }
    for (std::size_t i = 0; i < Name.size(); ++i) {
        if (const auto Tenpai = Info.PlayerStates[i].DeclaredTenPai)
            Lines.emplace_back(Name[i] + (*Tenpai ? " - Tenpai" : " - Noten"));
    }

    for (const auto& Snapshot : Player.WinSnapshot) {
        const auto& [Game, Index] = Snapshot;
        const auto& Event = Player.Transcript[Index];
        if (Event.Type != EventType::Win)
            continue; // The final snapshot is GameEnd.
        const auto& Source = Player.Transcript[Event.CheckedWinSourceIndex(Index)];
        const auto& Winner = Game.PlayerStates[Event.Player];
        const bool Tsumo = Source.Type == EventType::Pick;
        auto Hand = Tiles(Winner.Hand.PureHand);
        if (!Tsumo)
            Hand.emplace_back(TileName(Source.Tiles.back()));
        auto& Row = Players[Event.Player].as_object();
        Row["hand"] = std::move(Hand);
        Row["exposures"] = Exposures(Winner.Hand, Game.CommonData.PlayerSeats, Event.Player);
        Row["drawn"] = true;
        // Each winner sees the indicators applicable at the time of their win.
        json::array WinnerUra;
        if (Rules.HasUraDora(Winner.bRiichi)) {
            WinnerUra = Tiles(Game.UraDoraIndicators);
            if (WinnerUra.size() > Ura.size())
                Ura = WinnerUra;
        }

        Title = Tsumo ? "Tsumo" : "Ron";
        if (Player.HasMatchEnded())
            continue;
        json::object Detail{{"player", Event.Player}, {"from", Tsumo ? -1 : Source.Player},
                            {"dora", Tiles(Game.DoraIndicators)}, {"ura", std::move(WinnerUra)}};
        if (const auto Win = Player.GetWinMatcher().ScoreWin(Event.Player, &Snapshot)) {
            const bool Yakuman = Win->Han >= 1000;
            const int Unit = Yakuman ? 1000 : 1;
            json::array Yaku;
            for (const auto& Pattern : Win->Patterns) {
                Yaku.emplace_back(json::object{{"name", PatternName(Pattern.PatternId)},
                                               {"value", Pattern.BaseScore / Unit}});
            }
            Detail["yaku"] = std::move(Yaku);
            Detail["unit"] = Yakuman ? "Yakuman" : "Han";
            Detail["total"] = Win->Han / Unit;
            Detail["fu"] = Yakuman ? 0 : Win->Fu;
        }
        Wins.emplace_back(std::move(Detail));
    }
    if (Player.HasMatchEnded()) {
        Title = "Final standings";
        Lines.clear();
        const auto& Scores = Info.PlayerPersistentStates;
        std::vector<int32> Order(Name.size());
        std::iota(Order.begin(), Order.end(), 0);
        std::stable_sort(Order.begin(), Order.end(),
                         [&](int32 A, int32 B) { return Player.RanksAhead(A, B); });
        const auto& Final = Player.FullTranscript.back();
        if (Final.Type == EventType::MatchEnd && Final.Data.size() == 2 * Order.size()) {
            for (std::size_t I = 0; I < Final.Data.size(); I += 2) {
                const auto Id = Final.Data[I];
                const auto Net = Final.Data[I + 1];
                Lines.emplace_back(Name[Id] + " · " + std::to_string(Scores[Id].Score) +
                                   "  (" + (Net > 0 ? "+" : "") + std::to_string(Net) + ")");
            }
        } else {
            for (const auto Id : Order)
                Lines.emplace_back(Name[Id] + " - " + std::to_string(Scores[Id].Score));
        }
    }
    return {{"title", Title}, {"lines", std::move(Lines)}, {"wins", std::move(Wins)},
            {"changes", json::value_from(Changes)}};
}
} // namespace

json::object WebView(const CommonMahjongPlayer& Player, int32 Self, int32 Humans,
                     const RiichiWinOptions& Rules) {
    static constexpr std::array Winds{"East", "South", "West", "North"};
    const auto& Info = Player.GameInfo;
    const auto& Common = Info.CommonData;
    const auto Round = std::string(Winds[(Common.SetIndex - 1) % Winds.size()]) + " " +
                       std::to_string(Common.GameIndex);
    const bool Ended =
        !Player.Transcript.empty() && Player.Transcript.back().Type == EventType::GameEnd;
    Names Name;
    json::array Players;
    for (int32 Id = 0; Id < static_cast<int32>(Info.PlayerStates.size()); ++Id) {
        const auto& State = Info.PlayerStates[Id];
        const auto Role = Id < Humans ? "Player " : "Bot ";
        Name.push_back(Id == Self ? "You" : Role + std::to_string(Id + 1));
        auto Hand = Id == Self || State.bHandRevealed
                        ? Tiles(State.Hand.PureHand)
                        : json::array(State.Hand.PureHand.size(), "?");
        Players.emplace_back(
            json::object{{"name", Name.back()},
                         {"seat", Common.PlayerSeats[Id]},
                         {"score", Info.PlayerPersistentStates[Id].Score},
                         {"riichi", State.bRiichi},
                         {"hand", std::move(Hand)},
                         {"drawn", Player.HasDrawnTile(Id)},
                         {"river", River(State.Discards)},
                         {"exposures", Exposures(State.Hand, Common.PlayerSeats, Id)}});
    }
    json::value Settlement;
    json::array Ura;
    if (Ended)
        Settlement = Result(Player, Name, Players, Ura, Rules);
    return {{"round", Round},
            {"deal", Common.TotalGameIndex},
            {"honba", Common.GameRepeatIndex},
            {"sticks", Common.RiichiAmount / 1000},
            {"remaining", Info.GetNumRemainingTiles()},
            {"dora", Tiles(Info.DoraIndicators)},
            {"ura", std::move(Ura)},
            {"active", Ended ? -1 : Player.NextDiscardPlayer},
            {"players", std::move(Players)},
            {"status", Ended ? Settlement.at("title") : json::value(Status(Player, Name))},
            {"result", std::move(Settlement)},
            {"finished", Player.HasMatchEnded()}};
}

} // namespace MajorcaWeb
