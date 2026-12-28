// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/spdlog.h>
#include "Core/Network/DummyNetwork.h"
#include "Core/Rules/RiichiMahjong.h"
#include "FrontendCli/Curses.h"
#include "FrontendCli/MahjongWidgets.h"

#include <chrono>
// #include <format>
#include <queue>

using namespace std::chrono_literals;

namespace {
using EventRecord = std::pair<std::chrono::system_clock::time_point, FTranscriptEvent>;
struct EventRecordCmp {
    bool operator()(const EventRecord& a, const EventRecord& b) {
        return std::get<0>(a) > std::get<0>(b);
    }
};

static std::priority_queue<EventRecord, std::vector<EventRecord>, EventRecordCmp> PendingEvents;

class DummyAIFrontend final : public MahjongFrontend {
public:
    explicit DummyAIFrontend(MahjongClientSystem& InSystem, MahjongGameView& InGameView)
        : System(InSystem), GameView(InGameView) {}
    virtual ~DummyAIFrontend() override = default;

    virtual void ProcessEvent(const FTranscriptEvent& Event) override {}

    virtual void ProcessCommand(Command Command) override {
        switch (Command) {
        case Command::ReadyForDiscard: {
            FTranscriptEvent Event{
                .Type = TranscriptEventType::Discard,
                .Player = System.SelfPlayerIdx,
                .Tiles =
                    {GameView.GameInfo.PlayerStates[System.SelfPlayerIdx].Hand.PureHand.back()},
                .Data = {static_cast<int32>(TileOrientation::Normal)},
                .bIsLastPickedTile = true,
            };
            PendingEvents.emplace(std::chrono::system_clock::now() + DiscardDelay,
                                  std::move(Event));
            break;
        }
        case Command::ReadyForCall: {
            FTranscriptEvent Event{
                .Type = TranscriptEventType::Pass,
                .Player = System.SelfPlayerIdx,
            };
            PendingEvents.emplace(std::chrono::system_clock::now() + CallDelay, std::move(Event));
            break;
        }
        case Command::ReadyForWallGameDeclaration: {
            FTranscriptEvent Event{
                .Type = TranscriptEventType::WallGameDeclaration,
                .Player = System.SelfPlayerIdx,
                .Data = {0},
            };
            PendingEvents.emplace(std::chrono::system_clock::now() + CallDelay, std::move(Event));
            break;
        }
        case Command::ReadyForGameEnd: {
            FTranscriptEvent Event{
                .Type = TranscriptEventType::GameEndOk,
                .Player = System.SelfPlayerIdx,
                .Data = {1},
            };
            PendingEvents.emplace(std::chrono::system_clock::now() + CallDelay, std::move(Event));
            break;
        }
        default: {
            break;
        }
        }
    }

private:
    static constexpr std::chrono::duration DiscardDelay = 500ms;
    static constexpr std::chrono::duration CallDelay = 0s;

    MahjongClientSystem& System;
    MahjongGameView& GameView;
};

} // namespace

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

int main() {
    auto new_logger = spdlog::basic_logger_mt("logger", "log.txt", true);
    spdlog::set_default_logger(new_logger);
    spdlog::set_level(spdlog::level::debug);
    spdlog::flush_on(spdlog::level::debug);

    CursesApplication App;

    MahjongServerSystem ServerSystem{};
    ServerSystem.Server = std::make_unique<DummyServer>(ServerSystem);
    const RiichiMahjongOptions Options{
        .CommonOptions = {
            .AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z"),
            .WallTiles = ParseTilesSpec(
                "111122223333444455506666777788889999m111122223333444455506666777788889999s11112222"
                "3333444455506666777788889999p1111222233334444555566667777z")}};
    ServerSystem.Backend = std::make_unique<RiichiMahjongMatch>(Options, ServerSystem);

    std::vector<MahjongClient*> Clients(4);

    MahjongClientSystem ClientSystem{};
    ClientSystem.Player = std::make_unique<RiichiMahjongPlayer>(Options, ClientSystem);
    ClientSystem.Client = std::make_unique<DummyClient>(
        ClientSystem, static_cast<DummyServer&>(*ServerSystem.Server));
    ClientSystem.SelfPlayerIdx = 2;

    auto& Player = static_cast<CommonMahjongPlayer&>(*ClientSystem.Player);
    ClientSystem.Frontend = std::make_unique<GameScreen>(App, ClientSystem, Player, Player.GetWinMatcher(), 4);

    static_cast<DummyServer&>(*ServerSystem.Server)
        .SetClient(2, static_cast<DummyClient*>(ClientSystem.Client.get()));
    Clients[2] = ClientSystem.Client.get();

    std::vector<MahjongClientSystem> AIClients;
    AIClients.resize(3);
    std::size_t j = 0;
    for (int32 Idx : {0, 1, 3}) {
        auto& AISystem = AIClients[j++];
        AISystem.Player = std::make_unique<RiichiMahjongPlayer>(Options, AISystem);
        AISystem.Client = std::make_unique<DummyClient>(
            AISystem, static_cast<DummyServer&>(*ServerSystem.Server));
        AISystem.Frontend = std::make_unique<DummyAIFrontend>(
            AISystem, static_cast<CommonMahjongPlayer&>(*AISystem.Player));
        static_cast<DummyServer&>(*ServerSystem.Server)
            .SetClient(Idx, static_cast<DummyClient*>(AISystem.Client.get()));
        Clients[Idx] = AISystem.Client.get();
    }
    // App.AddDialog(Game.TileSelector);
    ServerSystem.Backend->StartMatch();

    while (!Player.HasMatchEnded()) {
        App.Refresh();
        App.ProcessEvents();
        while (!PendingEvents.empty()) {
            if (std::chrono::system_clock::now() >= PendingEvents.top().first) {
                const auto& Event = PendingEvents.top().second;
                Clients[Event.Player]->SendInput(Event);
                PendingEvents.pop();
            } else {
                break;
            }
        }

        std::this_thread::sleep_for(25ms);
    }
}
