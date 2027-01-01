// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>
#include "AI/MCRAI.h"
#include "AI/RiichiAI.h"
#include "Core/Network/DummyNetwork.h"
#include "Core/Rules/MCRMahjong.h"
#include "Core/Rules/RiichiMahjong.h"
#include "FrontendCli/Curses.h"
#include "FrontendCli/MahjongWidgets.h"
#ifdef MAJORCA_NETWORK
#include <charconv>
#include "Network/RemoteClient.h"
#endif

#include <array>
#include <chrono>
#include <iostream>
#include <thread>
#include <utility>

using namespace std::chrono_literals;

// int main_ScrollableMenuTest() {
//     CursesApplication App;

//     std::vector<std::vector<chtype>> Items;
//     for (std::size_t i = 0; i < 3; ++i) {
//         const auto Str = std::format("Item {}", i);
//         Items.emplace_back(Str.begin(), Str.end());
//     }
//     std::shared_ptr<ScrollableMenu> Menu = std::make_shared<ScrollableMenu>(
//         CursesRect{.height = 5, .width = 20, .y = 5, .x = 0}, Items,
//         [&Menu](int32 Item) {
//             printw(std::format("Item {} Selected", Item).c_str());
//             Menu.reset();
//         },
//         [&Menu] {
//             printw("Cancelled");
//             Menu.reset();
//         });
//     App.AddChild(Menu);
//     App.AddDialog(Menu);

//     while (Menu) {
//         App.Refresh();
//         App.ProcessEvents();
//         std::this_thread::sleep_for(25ms);
//     }

//     App.Refresh();
//     std::this_thread::sleep_for(2000ms);
//     return 0;
// }

#ifdef MAJORCA_NETWORK
static int PlayOnline(const char* Host, std::string_view Service) try {
    unsigned short Port = 0;
    const auto End = Service.data() + Service.size();
    const auto Parsed = std::from_chars(Service.data(), End, Port);
    if (Parsed.ec != std::errc{} || Parsed.ptr != End || !Port)
        throw std::invalid_argument("Invalid port");
    spdlog::set_level(spdlog::level::off);
    MahjongClientSystem System;
    System.Client = std::make_unique<MajorcaNet::RemoteClient>(System, Host, Port);
    auto& Network = static_cast<MajorcaNet::RemoteClient&>(*System.Client);
    Network.Join();
    auto& Player = static_cast<CommonMahjongPlayer&>(*System.Player);
    try {
        CursesApplication App;
        System.Frontend = std::make_unique<GameScreen>(App, System, Player, Player.GetWinMatcher(), 4);
        SCOPE_EXIT({ System.Frontend.reset(); });
        printw("Connected. Waiting for players...");
        refresh();
        while (Player.GameInfo.PlayerStates.empty()) {
            Network.Poll();
            std::this_thread::sleep_for(25ms);
        }
        erase();
        while (!Player.HasMatchEnded()) {
            App.Refresh();
            App.ProcessEvents();
            std::this_thread::sleep_for(25ms);
            Network.Poll();
        }
    } catch (const std::exception&) {
        if (!Player.GameInfo.PlayerStates.empty()) {
            const std::string Address = std::string_view(Host).find(':') == std::string_view::npos
                                            ? Host : "[" + std::string(Host) + "]";
            std::cerr << "If the table is still running, resume in a browser with this private link.\n"
                      << "http://" << Address << ":" << Port << "/#seat=" << Network.SeatToken() << '\n';
        }
        throw;
    }
    return 0;
} catch (const std::exception& E) {
    std::cerr << "Unable to play online: " << E.what() << '\n';
    return 1;
}
#endif

namespace {
class MCRBot final : public MahjongFrontend {
public:
    void ProcessEvent(const FTranscriptEvent&) override {}
    void ProcessCommand(Command Next) override {
        Pending = Next;
    }
    Command Pending = Command::None;
};
} // namespace

int main(int argc, char** argv) {
#ifdef MAJORCA_NETWORK
    if (argc == 4 && std::string_view(argv[1]) == "--connect")
        return PlayOnline(argv[2], argv[3]);
#endif
    namespace Profiles = RiichiAI::Profiles;
    std::array Bots{Profiles::Aggressive, Profiles::Balanced, Profiles::Defensive};
    std::optional<MCRMahjongOptions> MCR;
    bool DeclarePatterns = false;
    bool ManualTenPai = false, RevealNoTen = false, RevealAll = false, OptionalOya = false;
    for (int I = 1; I < argc; ++I) {
        const std::string_view Arg = argv[I];
        if (Arg == "--mcr" && I + 1 < argc) {
            const std::string_view Name = argv[++I];
            MCR.emplace();
            if (Name == "1998")
                MCR = MCRMahjongOptions::China1998();
            else if (Name == "mil")
                MCR = MCRMahjongOptions::MIL2025();
            else if (Name != "wmo") {
                std::cerr << "Expected 1998, mil or wmo\n";
                return 1;
            }
        } else if (Arg == "--declare-patterns") {
            DeclarePatterns = true;
        } else if (Arg == "--manual-tenpai") {
            ManualTenPai = true;
        } else if (Arg == "--reveal-all-hands") {
            RevealAll = true;
        } else if (Arg == "--reveal-no-ten") {
            RevealNoTen = true;
        } else if (Arg == "--optional-oya") {
            OptionalOya = true;
        } else if (Arg == "--bots" && I + 3 < argc) {
            for (auto& Bot : Bots) {
                const auto Profile = Profiles::Find(argv[++I]);
                if (!Profile) {
                    std::cerr << "Unknown bot profile: " << argv[I] << '\n';
                    return 1;
                }
                Bot = *Profile;
            }
        } else {
#ifdef MAJORCA_NETWORK
            std::cout << "frontend --connect HOST PORT\n";
#endif
            std::cout << "frontend --mcr 1998|mil|wmo [--declare-patterns] [--reveal-all-hands]\n"
                         "frontend [--bots PLAYER0 PLAYER1 PLAYER3] [--manual-tenpai] "
                         "[--reveal-no-ten] [--reveal-all-hands] [--optional-oya]\n"
                         "Profiles: aggressive, balanced, defensive\n";
            return Arg == "--help" ? 0 : 1;
        }
    }

    if (DeclarePatterns && !MCR) {
        std::cerr << "--declare-patterns requires --mcr\n";
        return 1;
    }
    if (MCR)
        MCR->bDeclarePatterns = DeclarePatterns;

    auto new_logger = spdlog::basic_logger_mt("logger", "log.txt", true);
    spdlog::set_default_logger(new_logger);
    spdlog::set_level(spdlog::level::debug);
    spdlog::flush_on(spdlog::level::debug);

    CursesApplication App;

    MahjongServerSystem ServerSystem{};
    ServerSystem.Server = std::make_unique<DummyServer>(ServerSystem);
    auto Options = StandardRiichiOptions();
    Options.CommonOptions.bAutoDetermineTenPai = !ManualTenPai;
    Options.CommonOptions.bRevealNoTenAtWallGame = RevealNoTen;
    Options.CommonOptions.bRevealAllHandsAtGameEnd = RevealAll;
    if (MCR)
        MCR->bRevealAllHandsAtGameEnd = RevealAll;
    Options.CommonOptions.bIsOyaRepeatOptional = OptionalOya;
    if (MCR)
        ServerSystem.Backend = std::make_unique<MCRMahjongMatch>(*MCR, ServerSystem);
    else
        ServerSystem.Backend = std::make_unique<RiichiMahjongMatch>(Options, ServerSystem);
    auto CreatePlayer = [&](MahjongClientSystem& System) {
        if (MCR)
            System.Player = std::make_unique<MCRMahjongPlayer>(*MCR, System);
        else
            System.Player = std::make_unique<RiichiMahjongPlayer>(Options, System);
    };

    MahjongClientSystem ClientSystem{};
    CreatePlayer(ClientSystem);
    ClientSystem.Client = std::make_unique<DummyClient>(
        ClientSystem, static_cast<DummyServer&>(*ServerSystem.Server));
    ClientSystem.SelfPlayerIdx = 2;

    auto& Player = static_cast<CommonMahjongPlayer&>(*ClientSystem.Player);
    ClientSystem.Frontend = std::make_unique<GameScreen>(App, ClientSystem, Player, Player.GetWinMatcher(), 4);

    static_cast<DummyServer&>(*ServerSystem.Server)
        .SetClient(2, static_cast<DummyClient*>(ClientSystem.Client.get()));

    std::vector<MahjongClientSystem> AIClients;
    AIClients.resize(3);
    std::size_t j = 0;
    for (int32 Idx : {0, 1, 3}) {
        auto& AISystem = AIClients[j];
        CreatePlayer(AISystem);
        AISystem.Client = std::make_unique<DummyClient>(
            AISystem, static_cast<DummyServer&>(*ServerSystem.Server));
        if (MCR)
            AISystem.Frontend = std::make_unique<MCRBot>();
        else
            AISystem.Frontend = std::make_unique<RiichiAI::Frontend>(
                static_cast<CommonMahjongPlayer&>(*AISystem.Player), Idx, Options,
                RiichiAI::Style::Balanced, Bots[j]);
        ++j;
        static_cast<DummyServer&>(*ServerSystem.Server)
            .SetClient(Idx, static_cast<DummyClient*>(AISystem.Client.get()));
    }
    ServerSystem.Backend->StartMatch();

    // SendInput delivers events synchronously, including actions triggered by
    // keyboard input. Time visible responses from the first frame of each state.
    const auto TableState = [&] {
        return std::pair{Player.GameInfo.CommonData.TotalGameIndex, Player.FullTranscript.size()};
    };
    constexpr auto BotDelay = 500ms;
    using Clock = std::chrono::steady_clock;
    decltype(TableState()) Presented{};
    Clock::time_point NextAction{};
    while (!Player.HasMatchEnded()) {
        // Resolve passes before drawing the table so the next pick appears
        // alongside the discard, even when a bot had the option to call.
        for (auto& Client : AIClients) {
            if (MCR)
                break;
            auto& Bot = static_cast<RiichiAI::Frontend&>(*Client.Frontend);
            if (auto Pass = Bot.TakePass())
                Client.Client->SendInput(*Pass);
        }
        App.Refresh();
        if (Presented != TableState()) {
            Presented = TableState();
            NextAction = Clock::now() + BotDelay;
        }
        App.ProcessEvents();
        for (auto& Client : AIClients) {
            if (Presented != TableState() || Clock::now() < NextAction)
                break;
            if (MCR) {
                auto& Agent = static_cast<MCRBot&>(*Client.Frontend);
                auto Cmd = std::exchange(Agent.Pending, MahjongFrontend::Command::None);
                if (auto Action = MCRAI::Choose(static_cast<CommonMahjongPlayer&>(*Client.Player),
                                                Client.SelfPlayerIdx, Cmd, *MCR))
                    Client.Client->SendInput(*Action);
                continue;
            }
            auto& Bot = static_cast<RiichiAI::Frontend&>(*Client.Frontend);
            if (auto Action = Bot.TakeAction())
                Client.Client->SendInput(*Action);
        }
        std::this_thread::sleep_for(25ms);
    }
}
