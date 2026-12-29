#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <spdlog/spdlog.h>
#include "AI/RiichiAI.h"

namespace {
using namespace RiichiAI;
using Event = TranscriptEventType;
struct PlayerSpec {
    std::string_view Label;
    Style Policy;
    Weights Tuning;
    int Group;
};
using Lineup = std::array<PlayerSpec, 4>;
struct Stats {
    int Games = 0, Hands = 0, Wins = 0, Deals = 0, Riichi = 0, Calls = 0, First = 0, Last = 0;
    double Placement = 0, Gain = 0;
};
using Results = std::array<Stats, 4>;

struct Table final : MahjongServer {
    std::array<MahjongClientSystem, 4> Clients;
    std::array<Stats*, 4> StatsBySeat{};
    RiichiMahjongPlayer& Player(int P) {
        return static_cast<RiichiMahjongPlayer&>(*Clients[P].Player);
    }
    void SendEvent(int P, const FTranscriptEvent& E) override {
        Clients[P].Player->ProcessEvent(E);
        if (P != 0)
            return;
        if (E.Type == Event::GameEnd)
            for (auto S : StatsBySeat)
                ++S->Hands;
        if (E.Type == Event::Call) {
            auto Kind = static_cast<CallType>(E.Data.front());
            if (Kind == CallType::Riichi)
                ++StatsBySeat[E.Player]->Riichi;
            if (Kind == CallType::Chow || Kind == CallType::Pung || Kind == CallType::OpenKong)
                ++StatsBySeat[E.Player]->Calls;
        }
        if (E.Type == Event::Win) {
            ++StatsBySeat[E.Player]->Wins;
            const auto& Log = Player(0).Transcript;
            const auto& Source = Log[E.CheckedWinSourceIndex(Log.size() - 1)];
            if (Source.Type != Event::Pick)
                ++StatsBySeat[Source.Player]->Deals;
        }
        if (E.Type == Event::Chonbo)
            throw std::runtime_error("Bot incurred chonbo");
    }
};

void TraceDiscard(RiichiMahjongPlayer& Player, int P, const PlayerSpec& Bot,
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

void Play(unsigned Seed, const Lineup& Bots, Results& Out, bool Short, bool Red, int Trace) {
    MahjongServerSystem Server;
    Server.Server = std::make_unique<Table>();
    auto& T = static_cast<Table&>(*Server.Server);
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
    Server.Backend = std::make_unique<RiichiMahjongMatch>(O, Server);
    for (int P = 0; P < 4; ++P) {
        auto& Client = T.Clients[P];
        T.StatsBySeat[P] = &Out[Bots[P].Group];
        Client.SelfPlayerIdx = P;
        Client.Player = std::make_unique<RiichiMahjongPlayer>(O, Client);
        Client.Frontend =
            std::make_unique<Frontend>(T.Player(P), P, O, Bots[P].Policy, Bots[P].Tuning);
    }
    Server.Backend->StartMatch();
    int Moves = 0;
    while (!T.Player(0).HasMatchEnded()) {
        bool Acted = false;
        for (int P = 0; P < 4; ++P) {
            auto& Bot = static_cast<Frontend&>(*T.Clients[P].Frontend);
            if (auto Action = Bot.TakeAction()) {
                if (P == Trace && Action->Type == Event::Discard)
                    TraceDiscard(T.Player(P), P, Bots[P], O, Moves);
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
        int Rank = 1;
        for (int I = 0; I < 4; ++I) {
            if (T.Player(P).GameInfo.PlayerPersistentStates[I].Score != Scores[I].Score)
                throw std::runtime_error("Client scores disagree");
            if (Scores[I].Score > Scores[P].Score || (Scores[I].Score == Scores[P].Score && I < P))
                ++Rank;
        }
        auto& S = *T.StatsBySeat[P];
        ++S.Games;
        S.Placement += Rank;
        S.Gain += Scores[P].Score - C.StartScore[P];
        S.First += Rank == 1;
        S.Last += Rank == 4;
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
PlayerSpec Parse(std::string_view Label, int Group) {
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
    auto S = Label.substr(Prefix.size());
    auto ReadWeight = [&]() {
        if (!S.starts_with(':'))
            throw std::invalid_argument("Expected balanced:C:V:U[:W]");
        double Weight = 0;
        const auto [Ptr, Ec] = std::from_chars(S.data() + 1, S.data() + S.size(), Weight);
        if (Ec != std::errc{} || !std::isfinite(Weight) || Weight < 0 || Weight > 10)
            throw std::invalid_argument("Weights must be numbers from 0 through 10");
        S.remove_prefix(Ptr - S.data());
        return Weight;
    };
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
    bool Short = false, Red = false;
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
        else if (Flag == "--red")
            Red = true;
        else if (Flag == "--players" && I + 4 < argc) {
            for (auto& Label : Labels)
                Label = argv[++I];
        } else {
            std::cout << "majorca-arena [--seed N] [--seeds N] [--hand] [--red] [--trace P] "
                         "[--players A B C D]\n"
                      << "styles: aggressive, balanced, defensive, efficiency, attack, "
                         "balanced:CAUTION:VALUE:UKEIRE[:WAIT]. "
                         "Four rotations per seed.\n";
            return Flag == "--help" ? 0 : 1;
        }
    }
    if (!Groups)
        throw std::invalid_argument("At least one seed is required");
    Lineup Bots{};
    for (int I = 0; I < 4; ++I) {
        const auto First = std::find(Labels.begin(), Labels.end(), Labels[I]);
        Bots[I] = Parse(Labels[I], static_cast<int>(First - Labels.begin()));
    }
    Results Scores{};
    // Each seed is one independent observation. Rotations and repeated copies
    // of the same policy within a seed share a deal.
    std::array<double, 4> Mean{}, SumSquaredDeviations{};
    const int Reference = Bots.front().Group;
    for (unsigned I = 0; I < Groups; ++I) {
        const auto Before = Scores;
        for (int R = 0; R < 4; ++R) {
            try {
                if (Trace >= 0)
                    std::clog << "seed " << Seed + I << " rotation " << R << "\n";
                Play(Seed + I, Bots, Scores, Short, Red, Trace);
            } catch (const std::exception& E) {
                std::cerr << "Seed " << Seed + I << ", rotation " << R << ": ";
                throw;
            }
            std::rotate(Bots.begin(), Bots.begin() + 1, Bots.end());
        }
        auto Placement = [&](int J) {
            return (Scores[J].Placement - Before[J].Placement) /
                   (Scores[J].Games - Before[J].Games);
        };
        for (int J = 0; J < 4; ++J) {
            if (!Scores[J].Games)
                continue;
            const double Difference = Placement(J) - Placement(Reference);
            const auto Delta = Difference - Mean[J];
            Mean[J] += Delta / (I + 1);
            SumSquaredDeviations[J] += Delta * (Difference - Mean[J]);
        }
    }
    std::cout << "seed=" << Seed << " seeds=" << Groups
              << " rotations=4 mode=" << (Short ? "hand" : "match") << " red=" << Red << "\n"
              << "style,entries,hands,avg_place,avg_points,first_pct,last_pct,wins_pct,ron_losses_"
                 "per_100,riichi_pct,exposures_per_100\n";
    std::cout << std::fixed << std::setprecision(2);
    for (int I = 0; I < 4; ++I) {
        const auto& S = Scores[I];
        if (!S.Games)
            continue;
        std::cout << Labels[I] << ',' << S.Games << ',' << S.Hands << ',' << std::setprecision(3)
                  << S.Placement / S.Games << ',' << std::setprecision(2) << S.Gain / S.Games << ','
                  << 100.0 * S.First / S.Games << ',' << 100.0 * S.Last / S.Games << ','
                  << 100.0 * S.Wins / S.Hands << ',' << 100.0 * S.Deals / S.Hands << ','
                  << 100.0 * S.Riichi / S.Hands << ',' << 100.0 * S.Calls / S.Hands << '\n';
    }
    if (Groups >= 2) {
        std::cout << "placement difference vs " << Labels[Reference]
                  << " (lower is better), standard error by seed\n";
        for (int J = 0; J < 4; ++J)
            if (J != Reference && Scores[J].Games) {
                const double SE = std::sqrt(SumSquaredDeviations[J] / (Groups - 1) / Groups);
                std::cout << std::setprecision(4) << Labels[J] << ',' << Mean[J] << ',' << SE
                          << '\n';
            }
    }
} catch (const std::exception& Error) {
    std::cerr << Error.what() << '\n';
    return 1;
}
