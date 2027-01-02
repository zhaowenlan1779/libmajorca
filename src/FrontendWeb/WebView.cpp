#include "FrontendWeb/WebView.h"
#include "Frontend/CallName.h"
#include "Frontend/HandDisplay.h"
#include "FrontendWeb/Choices.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <boost/json.hpp>
#include "Core/CommonMahjongPlayer.h"
#include "Core/Rules/TwoHandMCR.h"
#include "Core/Rules/Gauntlet.h"
#include <sstream>
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"
#include "Core/WinMatcher/SichuanWinMatcher.h"
#include "Core/WinMatcher/ZungJungWinMatcher.h"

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

json::array Exposures(const FHand& Hand, const MahjongGameView& View, int32 Owner, bool Reveal = false) {
    const auto& Seats = View.GameInfo.CommonData.PlayerSeats;
    json::array Out;
    for (const auto& Exposure : Hand.Exposures) {
        auto Row = Tiles(Exposure.Tiles);
        int32 Called = -1;
        if (Exposure.Type == ExposureType::ConcealedKong && !Reveal && !ShowAllKongTiles(View)) {
            // Show the red five, if present, between the two tile backs.
            if (IsAka(Exposure.Tiles.front().Type))
                Row[1] = Row.front();
            if (IsAka(Exposure.Tiles.back().Type))
                Row[2] = Row.back();
            Row.front() = "?";
            Row.back() = "?";
        } else if (Exposure.CalledTileIndex >= 0) {
            // The position of the sideways tile identifies the supplier.
            const int N = static_cast<int>(Seats.size());
            int Distance = (Seats[Owner] - Seats[Exposure.FromPlayer] + N) % N;
            if (N == 2)
                Distance = 2;
            else if (N == 3 && Distance == 2)
                Distance = 3;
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

// Use only the observing seat's public events. A single update can contain
// several calls, including multiple Rons and disclosed losing claims.
json::array Calls(const CommonMahjongPlayer& Player) {
    json::array Out;
    std::array<std::optional<std::pair<CallType, std::size_t>>, 4> Proposed{};
    std::optional<std::pair<int32, CallType>> Delayed;
    std::array<const FTranscriptEvent*, 4> Reveals{};
    bool AwaitingClaims = false;
    for (const auto& E : Player.FullTranscript) {
        if (E.Type == EventType::RevealHand)
            Reveals.at(E.Player) = &E;
        if (E.Type == EventType::Chonbo) {
            json::object Notice{{"player", E.Player},
                                {"label", "Chonbo"},
                                {"short", "Chonbo"},
                                {"proposed", false}};
            if (auto Reveal = Reveals.at(E.Player))
                Notice["tiles"] = Tiles(Reveal->Tiles);
            Out.emplace_back(std::move(Notice));
            continue;
        }
        if (E.Type == EventType::Pick || E.Type == EventType::Discard ||
            E.Type == EventType::CallFirstPhase) {
            Proposed.fill(std::nullopt);
            AwaitingClaims = E.Type != EventType::Pick;
        }
        if (E.Type != EventType::Call && E.Type != EventType::CallFirstPhase &&
            E.Type != EventType::CallAnnouncement)
            continue;
        const auto Type = static_cast<CallType>(E.Data.front());
        const auto Key = std::pair{E.Player, Type};
        if (E.Type == EventType::CallFirstPhase) {
            Delayed = Key;
        } else if (E.Type == EventType::Call && Delayed == Key) {
            // Completion of an already visible Riichi, Kong or Nuki.
            Delayed.reset();
            continue;
        }
        // Keep matching simultaneous Rons, but no proposal is still waiting
        // once a claim wins. Losing calls may also be disclosed afterwards.
        if (E.Type == EventType::Call)
            AwaitingClaims = false;
        const bool Announced = E.Type == EventType::CallAnnouncement;
        const auto Label =
            Type == CallType::Flower && !E.Tiles.empty() && E.Tiles.front().Suit == TileSuit::Flower
                ? "Flower"
                : CallLabel(Type);
        auto& Prior = Proposed.at(E.Player);
        if (!Announced && Prior && Prior->first == Type) {
            Out[Prior->second].as_object()["proposed"] = false;
            Prior.reset();
            continue;
        }
        if (Announced)
            Prior = std::pair{Type, Out.size()};
        json::object Notice{{"player", E.Player}, {"label", Label},
                            {"short", CallShortName(Type)}, {"proposed", Announced}};
        if ((Announced || Type == CallType::Flower) && !E.Tiles.empty())
            Notice["tiles"] = Tiles(E.Tiles);
        Out.emplace_back(std::move(Notice));
    }
    if (AwaitingClaims) {
        for (const auto& Claim : Proposed)
            if (Claim)
                Out[Claim->second].as_object()["pending"] = true;
    }
    return Out;
}

std::string Status(const CommonMahjongPlayer& Player, const Names& Name) {
    // Keep the last public play visible across automatic draws and dora flips.
    for (auto It = Player.FullTranscript.rbegin(); It != Player.FullTranscript.rend(); ++It) {
        if (It->Type == EventType::WallGame || It->Type == EventType::WallGameDeclaration)
            return "Exhaustive draw";
        if (It->Type == EventType::Win || It->Type == EventType::Call ||
            It->Type == EventType::CallFirstPhase)
            return {}; // The call log already includes this declaration.
        if (It->Type == EventType::CharlestonOption)
            return "Missing suits revealed";
        if (It->Type == EventType::CharlestonPick)
            return "Tiles exchanged";
        if (It->Type == EventType::Discard)
            return Name[It->Player] + " discarded " + TileName(It->Tiles.back());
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

void ShowWinners(const CommonMahjongPlayer& Player, json::array& Players, bool Ended, bool Sichuan) {
    for (const auto& [Game, Index] : Player.WinSnapshot) {
        const auto& Event = Player.Transcript[Index];
        if (Event.Type != EventType::Win)
            continue;
        const auto& Source = Player.Transcript[Event.CheckedWinSourceIndex(Index)];
        const bool Tsumo = Source.Type == EventType::Pick;
        auto& Row = Players[Event.Player].as_object();
        // During play keep the observer's masked hand, including a concealed Tsumo draw.
        if (Ended) {
            const auto& Hand = Game.PlayerStates[Event.Player].Hand;
            Row["hand"] = Tiles(Hand.PureHand);
            Row["exposures"] = Exposures(Hand, Player, Event.Player);
        }
        if (!Tsumo)
            Row.at("hand").as_array().emplace_back(TileName(Source.Tiles.back()));
        Row["drawn"] = true;
        if (Sichuan) {
            Row["winType"] = Tsumo ? "Tsumo" : "Ron";
            if (Source.Type == EventType::Discard) {
                // Use the river at the win, even after more discards or another Ron.
                const auto Size = Game.PlayerStates[Source.Player].Discards.Tiles.size();
                Players.at(Source.Player).at("river").at(Size - 1).at("taken") = true;
            }
        }
    }
}

json::array TwoHandResults(const CommonMahjongPlayer& View, const TwoHandMatcher& Matcher) {
    json::array Out;
    for (auto& Entry : Matcher.Results()) {
        json::array Fans;
        for (auto& Fan : Entry.Score.Patterns)
            Fans.emplace_back(json::object{{"name", MCRPatternName(Fan.PatternId)}, {"value", Fan.BaseScore}});
        Out.emplace_back(json::object{
            {"player", Entry.Player}, {"from", Entry.From}, {"number", Entry.Number},
            {"award", Entry.Award}, {"points", Entry.Score.BaseScore}, {"mcr", true},
            {"total", Entry.Score.BaseScore}, {"unit", "Points"}, {"yaku", std::move(Fans)},
            {"hand", Tiles(Entry.Hand.PureHand)}, {"drawn", Entry.HasWinningTile},
            {"exposures", Exposures(Entry.Hand, View, Entry.Player, true)},
            {"dora", json::array{}}, {"ura", json::array{}}});
    }
    return Out;
}

json::object Result(const CommonMahjongPlayer& Player, const Names& Name, json::array& Ura,
                    const RiichiWinOptions* Rules, const SichuanWinMatcher* Sichuan,
                    const ZungJungWinMatcher* Zung, bool MCR, const Gauntlet* Series) {
    const auto& Info = Player.GameInfo;
    const bool Teams = Sichuan && Sichuan->Partner(0) >= 0;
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
    const auto* Two = dynamic_cast<const TwoHandMatcher*>(&Player.GetWinMatcher());
    if (Two)
        Wins = TwoHandResults(Player, *Two);
    // Riichi deposits have already been debited during play. Aggregate the
    // settlements, including simultaneous ron and any wall payments.
    for (const auto& Event : Two ? Player.FullTranscript : Player.Transcript) {
        if (!Series && Rules && Event.Type != EventType::Win && Event.Type != EventType::GameEnd &&
            Event.Type != EventType::Chonbo)
            continue;
        if (Event.Type == EventType::Chonbo)
            Lines.emplace_back(Name[Event.Player] + " incurred a penalty");
        for (std::size_t i = 0; i < Event.ScoreChanges.size(); ++i)
            Changes[i] += Event.ScoreChanges[i];
    }
    for (std::size_t i = 0; i < Name.size(); ++i) {
        if (const auto Tenpai = Info.PlayerStates[i].DeclaredTenPai) {
            const bool Pig = Sichuan && Sichuan->IsFlowerPig(static_cast<int32>(i));
            Lines.emplace_back(Name[i] + (Pig ? " - Flower pig" : *Tenpai ? " - Tenpai" : " - Noten"));
        }
    }

    for (const auto& Snapshot : Player.WinSnapshot) {
        const auto& [Game, Index] = Snapshot;
        const auto& Event = Player.Transcript[Index];
        if (Event.Type != EventType::Win)
            continue; // The final snapshot is GameEnd.
        const auto& Source = Player.Transcript[Event.CheckedWinSourceIndex(Index)];
        const auto& Winner = Game.PlayerStates[Event.Player];
        const bool Tsumo = Source.Type == EventType::Pick;
        // Each winner sees the indicators applicable at the time of their win.
        json::array WinnerUra;
        if (Rules && Rules->HasUraDora(Winner.bRiichi)) {
            WinnerUra = Tiles(Game.UraDoraIndicators);
            if (WinnerUra.size() > Ura.size())
                Ura = WinnerUra;
        }

        if (Rules || Zung || MCR)
            Title = Tsumo ? "Tsumo" : "Ron";
        else if (End.front() != static_cast<int32>(GameEndReason::WallGame))
            Title = Teams ? "Win" : "Three winners";
        if (Player.HasMatchEnded())
            continue;
        json::object Detail{{"player", Event.Player}, {"from", Tsumo ? -1 : Source.Player},
                            {"dora", Tiles(Game.DoraIndicators)}, {"ura", std::move(WinnerUra)}};
        Detail["sichuan"] = Sichuan != nullptr;
        Detail["mcr"] = MCR;
        Detail["zungjung"] = Zung != nullptr;
        if (Series && !Event.ScoreChanges.empty())
            Detail["global"] = Series->Convert(Event.ScoreChanges[Event.Player]) / 100.0;
        if (Zung) {
            Detail["responsible"] = Zung->ResponsiblePlayer(Event);
            Detail["threshold"] = Zung->PaymentThreshold();
        }
        if (const auto Win = Player.GetWinMatcher().ScoreWin(Event.Player, &Snapshot)) {
            const bool Yakuman = Rules && Win->Han >= 1000;
            const int Unit = Yakuman ? 1000 : 1;
            json::array Yaku;
            for (const auto& Pattern : Win->Patterns) {
                const auto Id = Pattern.PatternId;
                const auto Label = Rules  ? PatternName(Id)
                                   : MCR  ? std::string(MCRPatternName(Id))
                                   : Zung ? std::string(ZungJung::PatternName(Id))
                                          : std::string(SichuanPatternName(Id));
                Yaku.emplace_back(json::object{{"name", Label},
                                               {"value", Pattern.BaseScore / Unit}});
            }
            if (Sichuan && Yaku.empty())
                Yaku.emplace_back(json::object{{"name", "Ordinary hand"}, {"value", 0}});
            Detail["yaku"] = std::move(Yaku);
            Detail["unit"] = Zung || MCR ? "Points" : Yakuman ? "Yakuman" : "Han";
            if (Series && (MCR || Zung))
                Detail["unit"] = MCR ? "Fan" : "Pattern points";
            Detail["total"] = Zung || MCR ? Win->BaseScore : Win->Han / Unit;
            const bool PartnerRon = Teams && !Tsumo && Source.Player == Sichuan->Partner(Event.Player);
            Detail["points"] = PartnerRon ? 0 : Win->BaseScore;
            if (Sichuan && Tsumo)
                Detail["each"] = Series ? Series->Convert(Win->BaseScore) / 100.0 : Win->BaseScore;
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
        const auto Total = [&](int32 P) {
            return Series ? Series->Score(Info, P, true) : Scores[P].Score;
        };
        std::stable_sort(Order.begin(), Order.end(), [&](int32 A, int32 B) {
            return Series ? Total(A) > Total(B) : Player.RanksAhead(A, B);
        });
        const auto& Final = Player.FullTranscript.back();
        if (Series) {
            for (const auto Id : Order) {
                std::ostringstream Line;
                Line.precision(15);
                Line << Name[Id] << ": " << Total(Id) / 100.0;
                Lines.emplace_back(Line.str());
            }
        } else if (Teams) {
            for (const auto Id : Order) {
                const auto Partner = Sichuan->Partner(Id);
                if (Id < Partner)
                    Lines.emplace_back(Name[Id] + " & " + Name[Partner] + ": " +
                                       std::to_string(Scores[Id].Score));
            }
        } else if (!Zung && !MCR && Final.Type == EventType::MatchEnd &&
                   Final.Data.size() == 2 * Order.size()) {
            for (std::size_t I = 0; I < Final.Data.size(); I += 2) {
                const auto Id = Final.Data[I];
                const auto Net = Final.Data[I + 1];
                Lines.emplace_back(Name[Id] + ": " + std::to_string(Scores[Id].Score) +
                                   "  (" + (Net > 0 ? "+" : "") + std::to_string(Net) + ")");
            }
        } else {
            for (const auto Id : Order)
                Lines.emplace_back(Name[Id] + ": " + std::to_string(Scores[Id].Score));
        }
    }
    auto Payments = json::value_from(Changes);
    if (Series)
        for (std::size_t I = 0; I < Changes.size(); ++I)
            Payments.at(I) = Series->Convert(Changes[I]) / 100.0;
    return {{"title", Title}, {"lines", std::move(Lines)}, {"wins", std::move(Wins)},
            {"changes", std::move(Payments)}};
}
} // namespace

json::object WebView(const CommonMahjongPlayer& Player, int32 Self, int32 Humans,
                     const RiichiWinOptions* Rules, const Gauntlet* Series) {
    static constexpr std::array Winds{"East", "South", "West", "North"};
    const auto& Info = Player.GameInfo;
    const auto& Common = Info.CommonData;
    const auto* Zung = dynamic_cast<const ZungJungWinMatcher*>(&Player.GetWinMatcher());
    const bool MCR = dynamic_cast<const MCRWinMatcher*>(&Player.GetWinMatcher()) != nullptr;
    const auto Round =
        Series || Rules || MCR ? std::string(Winds[(Common.SetIndex - 1) % Winds.size()]) + " " +
                           std::to_string(Common.GameIndex)
                     : "Deal " + std::to_string(Zung ? Common.TotalGameIndex : Common.GameIndex);
    const bool Ended =
        !Player.Transcript.empty() && Player.Transcript.back().Type == EventType::GameEnd;
    const auto* Sichuan = dynamic_cast<const SichuanWinMatcher*>(&Player.GetWinMatcher());
    Names Name;
    json::array Players;
    for (int32 Id = 0; Id < static_cast<int32>(Info.PlayerStates.size()); ++Id) {
        const auto& State = Info.PlayerStates[Id];
        const auto Role = Id < Humans ? "Player " : "Bot ";
        Name.push_back(Id == Self ? "You" : Role + std::to_string(Id + 1));
        auto Hand = Id == Self || Player.HasHandRevealSinceLastPick(Id)
                        ? Tiles(State.Hand.PureHand)
                        : json::array(State.Hand.PureHand.size(), "?");
        Players.emplace_back(
            json::object{{"name", Name.back()},
                         {"seat", Common.PlayerSeats[Id]},
                         {"score", Info.PlayerPersistentStates[Id].Score},
                         {"riichi", State.bRiichi},
                         {"won", State.bSkipped},
                         {"disqualified", State.bDisqualified},
                         {"excluded", State.ExcludeSuit},
                         {"hand", std::move(Hand)},
                         {"drawn", Player.HasDrawnTile(Id)},
                         {"river", River(State.Discards)},
                         {"exposures", Exposures(State.Hand, Player, Id)}});
        if (Series)
            Players.back().as_object()["score"] = Series->Score(Info, Id, Player.HasMatchEnded()) / 100.0;
        if (Sichuan && Sichuan->Partner(Id) >= 0)
            Players.back().as_object()["partner"] = Sichuan->Partner(Id);
    }
    json::value Settlement;
    json::array Ura;
    const auto* Two = dynamic_cast<const TwoHandMatcher*>(&Player.GetWinMatcher());
    if (!Two && (Ended || Sichuan))
        ShowWinners(Player, Players, Ended, Sichuan != nullptr);
    if (Ended)
        Settlement = Result(Player, Name, Ura, Rules, Sichuan, Zung, MCR, Series);
    json::object ResultView{{"round", Round},
            {"mcr", MCR},
            {"sichuan", Sichuan != nullptr},
            {"zungjung", Zung != nullptr},
            {"deal", Common.TotalGameIndex},
            {"honba", Common.GameRepeatIndex},
            {"sticks", Common.RiichiAmount / 1000},
            {"remaining", Info.GetNumRemainingTiles()},
            {"dora", Tiles(Info.DoraIndicators)},
            {"ura", std::move(Ura)},
            {"active", Ended ? -1 : Player.NextDiscardPlayer},
            {"players", std::move(Players)},
            {"calls", Calls(Player)},
            {"status", Ended ? Settlement.at("title") : json::value(Status(Player, Name))},
            {"result", std::move(Settlement)},
            {"finished", Player.HasMatchEnded()}};
    if (Series) {
        ResultView["rate"] = Series->Convert(Rules ? 100 : 1) / 100;
        ResultView["family"] = Rules ? "Riichi" : MCR ? "MCR" : Zung ? "Zung Jung" : "Sichuan";
        ResultView["deal"] = Series->Deal(Common.TotalGameIndex);
    }
    if (Two) {
        ResultView["twoHand"] = TwoHandResults(Player, *Two);
        ResultView["autoSingle"] = Two->Wins(Self) == 1 && !Player.Transcript.empty() &&
                                    Player.Transcript.back().Type != EventType::Win;
    }
    return ResultView;
}

} // namespace MajorcaWeb
