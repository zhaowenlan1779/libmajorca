#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <spdlog/spdlog.h>
#include "AI/MCRAI.h"
#include "AI/RiichiAI.h"
#include "AI/SichuanAI.h"
#include "AI/ZungJungAI.h"
#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/MCRWinMatcher.h"
#include "Core/WinMatcher/SichuanWinMatcher.h"
#include "Core/WinMatcher/ZungJungWinMatcher.h"

namespace {
using namespace RiichiAI;
using Event = TranscriptEventType;
struct PlayerSpec {
    std::string_view Label;
    Style Policy;
    Weights Tuning;
    int Group;
    SichuanAI::Weights Sichuan{};
    ZungJungAI::Weights Zung{};
    MCRAI::Weights MCR{};
};
using Lineup = std::array<PlayerSpec, 4>;
struct Stats {
    int Games = 0, Hands = 0, Wins = 0, Deals = 0, Riichi = 0, Calls = 0, Tsumo = 0, FlowerPigs = 0;
    int Chicken = 0, MixedChows = 0, Straight = 0, AllTypes = 0, Flush = 0;
    double HandValue = 0, Excess = 0;
    double Placement = 0, Gain = 0, First = 0, Last = 0;
};
using Results = std::array<Stats, 4>;

struct PairedEstimate {
    double Mean = 0;
    double SumSquaredDeviations = 0;
    void Add(double Difference, unsigned Count) {
        const double Delta = Difference - Mean;
        Mean += Delta / Count;
        SumSquaredDeviations += Delta * (Difference - Mean);
    }
    double StandardError(unsigned Count) const {
        return std::sqrt(SumSquaredDeviations / (Count - 1) / Count);
    }
};

struct Table final : MahjongServer {
    std::array<MahjongClientSystem, 4> Clients;
    std::array<Stats*, 4> StatsBySeat{};
    const SichuanMahjongOptions* Teams = nullptr;
    CommonMahjongPlayer& Player(int P) {
        return static_cast<CommonMahjongPlayer&>(*Clients[P].Player);
    }
    void SendEvent(int P, const FTranscriptEvent& E) override {
        Clients[P].Player->ProcessEvent(E);
        if (E.Type == Event::GameEnd &&
            E.Data.front() == static_cast<int>(GameEndReason::WallGame)) {
            const auto* Matcher =
                dynamic_cast<const SichuanWinMatcher*>(&Player(P).GetWinMatcher());
            if (Matcher && Matcher->IsFlowerPig(P))
                ++StatsBySeat[P]->FlowerPigs;
        }
        if (P != 0)
            return;
        if (E.Type == Event::GameEnd)
            for (auto S : StatsBySeat)
                ++S->Hands;
        if (E.Type == Event::GameEnd && dynamic_cast<const MCRWinMatcher*>(&Player(0).GetWinMatcher())) {
            // Use the revealed winning hand, including kongs, to count completed plans.
            const auto& View = Player(0);
            for (const auto& Snapshot : View.WinSnapshot) {
                const auto& End = View.Transcript[Snapshot.second];
                if (End.Type != Event::Win)
                    continue;
                auto& Winner = *StatsBySeat[End.Player];
                const auto Win = View.GetWinMatcher().ScoreWin(End.Player, &Snapshot);
                if (!Win)
                    throw std::runtime_error("Cannot score MCR winner");
                Winner.HandValue += Win->BaseScore;
                using F = MCRPatterns;
                auto Has = [&](F Pattern) {
                    return std::ranges::any_of(Win->Patterns, [&](const auto& Fan) {
                        return Fan.PatternId == ToPatternID(Pattern);
                    });
                };
                Winner.MixedChows += Has(F::MixedShiftedChows) || Has(F::MixedTripleChow) ||
                                     Has(F::MixedStraight);
                Winner.Straight += Has(F::PureStraight);
                Winner.AllTypes += Has(F::AllTypes);
                Winner.Flush += Has(F::HalfFlush) || Has(F::FullFlush);
            }
        }
        if (E.Type == Event::Call) {
            auto Kind = static_cast<CallType>(E.Data.front());
            if (Kind == CallType::Riichi)
                ++StatsBySeat[E.Player]->Riichi;
            if (Kind == CallType::Chow || Kind == CallType::Pung || Kind == CallType::OpenKong)
                ++StatsBySeat[E.Player]->Calls;
        }
        if (E.Type == Event::Win) {
            auto& Winner = *StatsBySeat[E.Player];
            ++Winner.Wins;
            if (auto* Zung = dynamic_cast<const ZungJungWinMatcher*>(&Player(0).GetWinMatcher())) {
                const auto H = E.ScoreChanges.at(E.Player) / 3;
                Winner.HandValue += H;
                Winner.Chicken += H == 1;
                const auto Payer = Zung->ResponsiblePlayer(E);
                if (Payer >= 0)
                    StatsBySeat[Payer]->Excess += 3 * std::max(0, H - Zung->PaymentThreshold());
            }
            const auto& Log = Player(0).Transcript;
            const auto& Source = Log[E.CheckedWinSourceIndex(Log.size() - 1)];
            if (Source.Type == Event::Pick)
                ++StatsBySeat[E.Player]->Tsumo;
            else if (!Teams ||
                     Teams->Partner(Player(0).GameInfo.CommonData, E.Player) != Source.Player)
                ++StatsBySeat[Source.Player]->Deals;
        }
        if (E.Type == Event::Chonbo)
            throw std::runtime_error("Bot incurred chonbo");
    }
};

void TraceDiscard(CommonMahjongPlayer& Player, int P, const PlayerSpec& Bot,
                  const RiichiMahjongOptions& Rules, int Move) {
    const auto& G = Player.GameInfo;
    std::clog << "hand " << G.CommonData.TotalGameIndex << " move " << Move << " player " << P
              << " " << Bot.Label << " hand";
    for (auto T : G.PlayerStates[P].Hand.PureHand)
        std::clog << " " << T.ToString();
    std::clog << "\n  tile shanten ukeire value shape wait future reserve ron call responsibility "
                 "early_honor utility\n"
              << std::fixed << std::setprecision(2);
    bool First = true;
    for (const auto& E : RankDiscards(Player, P, Rules, Bot.Policy, Bot.Tuning)) {
        auto Tile = E.Discard.Tiles.front();
        std::clog << (First ? "* " : "  ") << Tile.ToString() << (IsAka(Tile.Type) ? "r " : "  ")
                  << E.Hand.Shanten << " " << E.Hand.Ukeire << " " << E.Value << " " << E.Shape
                  << " " << E.WaitQuality << " " << E.FutureValue << " " << E.ReserveCost << " "
                  << E.Danger.Ron << " " << E.Danger.Call << " " << E.Danger.Responsibility << " "
                  << E.EarlyHonor << " " << E.Utility << (E.Furiten ? " furiten" : "") << "\n";
        First = false;
    }
}

struct CommandSeat final : MahjongFrontend {
    Command Pending = Command::None;
    void ProcessEvent(const FTranscriptEvent&) override {}
    void ProcessCommand(Command Next) override {
        Pending = Next;
    }
};

RiichiMahjongOptions RiichiRules(unsigned Seed, bool Short, bool Red) {
    RiichiMahjongOptions O;
    auto& C = O.CommonOptions;
    C.Seed = Seed;
    C.AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z");
    for (auto Tile : C.AllTiles) {
        C.WallTiles.insert(C.WallTiles.end(), 4, Tile);
        if (Red && IsNumberedSuit(Tile.Suit) && Tile.Rank == 5)
            C.WallTiles.back().Type = TileType::Aka;
    }
    if (Short) {
        C.RegularNumSets = C.MaxNumSets = C.NumGamesPerSet = 1;
        C.OyaRepeat = {CommonMahjongOptions::OyaRepeatOption::NoRepeat};
    }
    return O;
}

template <class Match>
struct SingleDeal : Match {
    using Match::Match;
    using MatchEnd = typename Match::MatchEnd;
    MatchEnd ShouldMatchEnd() const override {
        return MatchEnd::Always;
    }
};

template <class Match, class Player, class Options>
void Play(const Options& O, Lineup Bots, Results& Out, int Trace) {
    constexpr bool MCR = std::is_same_v<Options, MCRMahjongOptions>;
    constexpr bool Sichuan = std::is_same_v<Options, SichuanMahjongOptions>;
    constexpr bool Zung = std::is_same_v<Options, ZungJungMahjongOptions>;
    MahjongServerSystem Server;
    Server.Server = std::make_unique<Table>();
    auto& T = static_cast<Table&>(*Server.Server);
    auto Backend = std::make_unique<Match>(O, Server);
    const auto& C = Backend->GetOptions();
    Server.Backend = std::move(Backend);
    for (int P = 0; P < 4; ++P) {
        auto& Client = T.Clients[P];
        T.StatsBySeat[P] = &Out[Bots[P].Group];
        Client.SelfPlayerIdx = P;
        Client.Player = std::make_unique<Player>(O, Client);
        if constexpr (Sichuan || Zung || MCR)
            Client.Frontend = std::make_unique<CommandSeat>();
        else
            Client.Frontend =
                std::make_unique<Frontend>(T.Player(P), P, O, Bots[P].Policy, Bots[P].Tuning);
    }
    Server.Backend->StartMatch();
    if constexpr (Sichuan) {
        if (O.bTeams) {
            // The match shuffles player IDs. Assign policies by initial wind so
            // the first and third labels always play against the other pair.
            T.Teams = &O;
            const auto ByWind = Bots;
            for (int P = 0; P < 4; ++P) {
                Bots[P] = ByWind[T.Player(0).GameInfo.CommonData.PlayerSeats[P]];
                T.StatsBySeat[P] = &Out[Bots[P].Group];
            }
        }
    }
    int Moves = 0;
    while (!T.Player(0).HasMatchEnded()) {
        bool Acted = false;
        for (int P = 0; P < 4; ++P) {
            auto& Seat = *T.Clients[P].Frontend;
            std::optional<FTranscriptEvent> Action;
            if constexpr (Sichuan || Zung || MCR) {
                auto& Bot = static_cast<CommandSeat&>(Seat);
                const auto Cmd = std::exchange(Bot.Pending, MahjongFrontend::Command::None);
                if constexpr (MCR)
                    Action = MCRAI::Choose(T.Player(P), P, Cmd, O, Bots[P].MCR);
                else if constexpr (Zung)
                    Action = ZungJungAI::Choose(T.Player(P), P, Cmd, O, Bots[P].Zung);
                else
                    Action = SichuanAI::Choose(T.Player(P), P, Cmd, O, Bots[P].Sichuan);
            } else {
                Action = static_cast<Frontend&>(Seat).TakeAction();
                if (P == Trace && Action && Action->Type == Event::Discard)
                    TraceDiscard(T.Player(P), P, Bots[P], O, Moves);
            }
            if (Action) {
                if (!Server.Backend->ProcessInput(P, *Action)) {
                    throw std::runtime_error(
                        "Rejected action " + std::to_string(static_cast<int>(Action->Type)) +
                        " from player " + std::to_string(P) + " at move " + std::to_string(Moves));
                }
                Acted = true;
                if (++Moves > 50000)
                    throw std::runtime_error("Match exceeded action limit");
            }
        }
        if (!Acted)
            throw std::runtime_error("No pending action at move " + std::to_string(Moves));
    }
    const auto& Scores = T.Player(0).GameInfo.PlayerPersistentStates;
    for (int P = 0; P < 4; ++P) {
        if (!T.Player(P).HasMatchEnded())
            throw std::runtime_error("Client unfinished");
        int Rank = 1, Tied = 1;
        for (int I = 0; I < 4; ++I) {
            if (T.Player(P).GameInfo.PlayerPersistentStates[I].Score != Scores[I].Score)
                throw std::runtime_error("Client scores disagree");
            if (T.Player(P).RanksAhead(I, P))
                ++Rank;
            else if (I != P && !T.Player(P).RanksAhead(P, I))
                ++Tied;
        }
        auto& S = *T.StatsBySeat[P];
        ++S.Games;
        if (T.Teams) {
            const auto Score = Scores[P].Score;
            const double Result = Score == 0 ? .5 : Score > 0 ? 1 : 0;
            S.Placement += 2 - Result;
            S.First += Result;
            S.Last += 1 - Result;
            S.Gain += Score;
            continue;
        }
        S.Placement += Rank + (Tied - 1) * 0.5;
        S.Gain += Scores[P].Score - C.StartScore[P];
        if (Rank == 1)
            S.First += 1.0 / Tied;
        if (Rank + Tied - 1 == 4)
            S.Last += 1.0 / Tied;
    }
}

unsigned Number(std::string_view S) {
    unsigned N = 0;
    auto End = S.data() + S.size();
    auto [Ptr, Ec] = std::from_chars(S.data(), End, N);
    if (Ec != std::errc{} || Ptr != End)
        throw std::invalid_argument("Expected unsigned integer");
    return N;
}
PlayerSpec Parse(std::string_view Label, int Group, bool Sichuan, bool Zung, bool MCR) {
    auto S = Label;
    auto ReadWeight = [&]() {
        if (!S.starts_with(':'))
            throw std::invalid_argument("Missing weight");
        double Weight = 0;
        const auto [Ptr, Ec] = std::from_chars(S.data() + 1, S.data() + S.size(), Weight);
        if (Ec != std::errc{} || !std::isfinite(Weight) || Weight < 0 || Weight > 10)
            throw std::invalid_argument("Weights must be numbers from 0 through 10");
        S.remove_prefix(Ptr - S.data());
        return Weight;
    };
    if (MCR) {
        MCRAI::Weights W;
        if (Label.starts_with("mcr:")) {
            S.remove_prefix(3);
            W = {ReadWeight(), ReadWeight(), ReadWeight(), ReadWeight(), ReadWeight()};
            if (!S.empty())
                throw std::invalid_argument("Unexpected data after MCR weights");
        } else if (Label != "tuned")
            throw std::invalid_argument("Expected tuned or mcr:PLANS:CAUTION:OPEN_COST:EFFICIENCY:VALUE");
        return {Label, {}, {}, Group, {}, {}, W};
    }
    if (Zung) {
        ZungJungAI::Weights W;
        if (Label.starts_with("zj:")) {
            S.remove_prefix(2);
            W = {ReadWeight(), ReadWeight(), ReadWeight(), ReadWeight(), ReadWeight(),
                 ReadWeight(), ReadWeight(), ReadWeight(), ReadWeight()};
            if (!S.empty())
                W.OpenCredit = ReadWeight();
            if (!S.empty())
                throw std::invalid_argument("Unexpected data after Zung Jung weights");
        } else if (Label != "tuned")
            throw std::invalid_argument(
                "Expected tuned or zj:CAUTION:CLOSED:VALUE:FLUSH:SPEED:CHOWS:GROUPS:READ:SIMPLES[:OPEN]");
        return {Label, {}, {}, Group, {}, W};
    }
    if (Sichuan) {
        SichuanAI::Weights W;
        if (Label.starts_with("sc:")) {
            S.remove_prefix(2);
            W = {ReadWeight(), ReadWeight(), ReadWeight(),
                 ReadWeight(), ReadWeight(), ReadWeight()};
            if (!S.empty())
                W.Clear = ReadWeight();
            if (!S.empty())
                throw std::invalid_argument("Unexpected data after clear weight");
        } else if (Label != "tuned")
            throw std::invalid_argument(
                "Expected tuned or sc:CAUTION:PAIRS:FLUSH:PUNG:PASS:WAIT[:CLEAR]");
        return {Label, {}, {}, Group, W};
    }
    if (auto Profile = Profiles::Find(Label))
        return {Label, Style::Balanced, *Profile, Group};
    if (Label == "efficiency")
        return {Label, Style::Efficiency, {}, Group};
    if (Label == "attack")
        return {Label, Style::Attack, {}, Group};
    // balanced:CAUTION:VALUE:UKEIRE[:WAIT] varies one policy without recompiling.
    constexpr std::string_view Prefix = "balanced";
    if (!Label.starts_with(Prefix))
        throw std::invalid_argument(
            "Expected aggressive, balanced, defensive, efficiency, attack or balanced:C:V:U[:W]");
    S.remove_prefix(Prefix.size());
    Weights Tuning{ReadWeight(), ReadWeight(), ReadWeight()};
    if (!S.empty())
        Tuning.Wait = ReadWeight();
    if (!S.empty())
        throw std::invalid_argument("Unexpected data after wait weight");
    return {Label, Style::Balanced, Tuning, Group};
}
} // namespace

int main(int argc, char** argv) try {
    using namespace RiichiAI;
    spdlog::set_level(spdlog::level::off);
    unsigned Seed = 42, Groups = 1;
    bool Short = false, Red = false, Sichuan = false, ExtraHan = false, Custom = false;
    bool Zung = false, MinimumFive = false, MCR = false, Teams = false;
    int Trace = -1;
    std::array<std::string_view, 4> Labels{"balanced", "attack", "balanced", "efficiency"};
    for (int I = 1; I < argc; ++I) {
        std::string_view Flag = argv[I];
        if (Flag == "--seed" && I + 1 < argc)
            Seed = Number(argv[++I]);
        else if (Flag == "--seeds" && I + 1 < argc)
            Groups = Number(argv[++I]);
        else if (Flag == "--trace" && I + 1 < argc) {
            const auto Player = Number(argv[++I]);
            if (Player >= 4)
                throw std::invalid_argument("Trace player must be 0 to 3");
            Trace = static_cast<int>(Player);
        } else if (Flag == "--hand")
            Short = true;
        else if (Flag == "--mcr")
            MCR = true;
        else if (Flag == "--zung-jung")
            Zung = true;
        else if (Flag == "--minimum-five")
            MinimumFive = true;
        else if (Flag == "--sichuan")
            Sichuan = true;
        else if (Flag == "--teams")
            Teams = true;
        else if (Flag == "--extra-han")
            ExtraHan = true;
        else if (Flag == "--red")
            Red = true;
        else if (Flag == "--players" && I + 4 < argc) {
            Custom = true;
            for (auto& Label : Labels)
                Label = argv[++I];
        } else {
            std::cout << "majorca-arena [--seed N] [--seeds N] [--hand] [--red] [--trace P] "
                         "[--players A B C D]\n"
                      << "styles: aggressive, balanced, defensive, efficiency, attack, "
                         "balanced:CAUTION:VALUE:UKEIRE[:WAIT]. "
                         "Four rotations per seed.\n"
                      << "MCR: --mcr [--players A B C D]\n"
                         "styles: tuned, mcr:PLANS:CAUTION:OPEN_COST:EFFICIENCY:VALUE\n"
                      << "Sichuan: --sichuan [--teams] [--extra-han] [--players A B C D]\n"
                         "styles: tuned, sc:CAUTION:PAIRS:FLUSH:PUNG:PASS:WAIT[:CLEAR]\n"
                      << "Zung Jung: --zung-jung [--minimum-five] [--players A B C D]\n"
                         "styles: tuned, "
                         "zj:CAUTION:CLOSED:VALUE:FLUSH:SPEED:CHOWS:GROUPS:READ:SIMPLES[:OPEN]\n";
            return Flag == "--help" ? 0 : 1;
        }
    }
    if (!Groups)
        throw std::invalid_argument("At least one seed is required");
    const bool Riichi = !Sichuan && !Zung && !MCR;
    if ((!Riichi && (Red || Trace >= 0)) || (!Sichuan && (ExtraHan || Teams)) ||
        (!Zung && MinimumFive) || Sichuan + Zung + MCR > 1)
        throw std::invalid_argument("Incompatible ruleset and options");
    if (!Riichi && !Custom)
        Labels.fill("tuned");
    Lineup Bots{};
    for (int I = 0; I < 4; ++I) {
        const auto First = std::find(Labels.begin(), Labels.end(), Labels[I]);
        Bots[I] = Parse(Labels[I], static_cast<int>(First - Labels.begin()), Sichuan, Zung, MCR);
    }
    Results Scores{};
    // Each seed is one independent observation. Rotations and repeated copies
    // of the same policy within a seed share a deal.
    std::array<PairedEstimate, 4> Places{}, Points{};
    const int Reference = Bots.front().Group;
    for (unsigned I = 0; I < Groups; ++I) {
        const auto Before = Scores;
        for (int R = 0; R < 4; ++R) {
            try {
                if (Trace >= 0)
                    std::clog << "seed " << Seed + I << " rotation " << R << "\n";
                if (MCR) {
                    MCRMahjongOptions Rules{.Seed = Seed + I};
                    if (Short)
                        Play<SingleDeal<MCRMahjongMatch>, MCRMahjongPlayer>(Rules, Bots, Scores, Trace);
                    else
                        Play<MCRMahjongMatch, MCRMahjongPlayer>(Rules, Bots, Scores, Trace);
                } else if (Zung) {
                    ZungJungMahjongOptions Rules{.Seed = Seed + I,
                                                 .bAllowChickenHand = !MinimumFive};
                    if (Short)
                        Play<SingleDeal<ZungJungMahjongMatch>, ZungJungMahjongPlayer>(Rules, Bots, Scores, Trace);
                    else
                        Play<ZungJungMahjongMatch, ZungJungMahjongPlayer>(Rules, Bots, Scores,
                                                                          Trace);
                } else if (Sichuan) {
                    auto Rules = Teams ? SichuanMahjongOptions::CompetitiveDoubles()
                                       : SichuanMahjongOptions{};
                    Rules.Seed = Seed + I;
                    if (Short)
                        Rules.Deals = 1;
                    if (ExtraHan)
                        Rules.SelfDraw = SichuanMahjongOptions::Tsumo::ExtraHan;
                    Play<SichuanMahjongMatch, SichuanMahjongPlayer>(Rules, Bots, Scores, Trace);
                } else {
                    Play<RiichiMahjongMatch, RiichiMahjongPlayer>(RiichiRules(Seed + I, Short, Red),
                                                                  Bots, Scores, Trace);
                }
            } catch (const std::exception& E) {
                std::cerr << "Seed " << Seed + I << ", rotation " << R << ": ";
                throw;
            }
            std::rotate(Bots.begin(), Bots.begin() + 1, Bots.end());
        }
        auto Average = [&](int J, double Stats::* Metric) {
            return (Scores[J].*Metric - Before[J].*Metric) / (Scores[J].Games - Before[J].Games);
        };
        for (int J = 0; J < 4; ++J) {
            if (!Scores[J].Games)
                continue;
            Places[J].Add(Average(J, &Stats::Placement) - Average(Reference, &Stats::Placement),
                          I + 1);
            Points[J].Add(Average(J, &Stats::Gain) - Average(Reference, &Stats::Gain), I + 1);
        }
    }
    std::cout << "seed=" << Seed << " seeds=" << Groups
              << " rotations=4 mode=" << (Short ? "hand" : "match") << " red=" << Red
              << (MCR ? " mcr=world" : "")
              << (Zung ? (MinimumFive ? " zungjung=5" : " zungjung=1") : "")
              << (Sichuan ? (ExtraHan ? " sichuan=extra-han" : " sichuan=extra-point") : "")
              << (Teams ? " teams=opposite" : "") << "\n"
              << "style,entries,hands,avg_place,avg_points,first_pct,last_pct,wins_pct,ron_losses_"
                 "per_100,"
              << (!Riichi ? "tsumo_pct" : "riichi_pct") << ",exposures_per_100"
              << (MCR ? ",avg_fan,mixed_chows_pct,pure_straight_pct,all_types_pct,flush_pct" : "")
              << (Zung ? ",avg_win_value,chicken_pct_of_wins,excess_paid_per_hand" : "")
              << (Sichuan ? ",flower_pigs,flower_pig_pct" : "") << '\n';
    std::cout << std::fixed << std::setprecision(2);
    for (int I = 0; I < 4; ++I) {
        const auto& S = Scores[I];
        if (!S.Games)
            continue;
        std::cout << Labels[I] << ',' << S.Games << ',' << S.Hands << ',' << std::setprecision(3)
                  << S.Placement / S.Games << ',' << std::setprecision(2) << S.Gain / S.Games << ','
                  << 100.0 * S.First / S.Games << ',' << 100.0 * S.Last / S.Games << ','
                  << 100.0 * S.Wins / S.Hands << ',' << 100.0 * S.Deals / S.Hands << ','
                  << 100.0 * (!Riichi ? S.Tsumo : S.Riichi) / S.Hands << ','
                  << 100.0 * S.Calls / S.Hands;
        if (MCR) {
            const int Wins = std::max(1, S.Wins);
            std::cout << ',' << S.HandValue / Wins << ',' << 100.0 * S.MixedChows / Wins << ','
                      << 100.0 * S.Straight / Wins << ',' << 100.0 * S.AllTypes / Wins << ','
                      << 100.0 * S.Flush / Wins;
        }
        if (Zung)
            std::cout << ',' << S.HandValue / std::max(1, S.Wins) << ','
                      << 100.0 * S.Chicken / std::max(1, S.Wins) << ',' << S.Excess / S.Hands;
        if (Sichuan)
            std::cout << ',' << S.FlowerPigs << ',' << 100.0 * S.FlowerPigs / S.Hands;
        std::cout << '\n';
    }
    if (Groups >= 2 && std::any_of(Bots.begin(), Bots.end(), [&](const auto& Bot) {
            return Bot.Group != Reference;
        })) {
        auto Report = [&](const auto& Estimates, std::string_view Metric, std::string_view Better) {
            std::cout << Metric << " difference vs " << Labels[Reference] << " (" << Better
                      << " is better), standard error by seed\n";
            for (int J = 0; J < 4; ++J)
                if (J != Reference && Scores[J].Games)
                    std::cout << std::setprecision(4) << Labels[J] << ',' << Estimates[J].Mean
                              << ',' << Estimates[J].StandardError(Groups) << '\n';
        };
        Report(Places, "placement", "lower");
        if (!Riichi)
            Report(Points, "points", "higher");
    }
} catch (const std::exception& Error) {
    std::cerr << Error.what() << '\n';
    return 1;
}
