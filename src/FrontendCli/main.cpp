// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Rules/RiichiMahjong.h"
#include "FrontendCli/Curses.h"
#include "FrontendCli/MahjongWidgets.h"

#include <chrono>
#include <format>
#include <thread>

class DummyClient final : public MahjongClient {
public:
    explicit DummyClient() = default;
    virtual ~DummyClient() override = default;

    virtual void SendInput(const FTranscriptEvent& Event) override {}
};

using namespace std::chrono_literals;

int main_ScrollableMenuTest() {
    CursesApplication App;

    std::vector<std::vector<chtype>> Items;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto Str = std::format("Item {}", i);
        Items.emplace_back(Str.begin(), Str.end());
    }
    std::shared_ptr<ScrollableMenu> Menu = std::make_shared<ScrollableMenu>(
        CursesRect{.height = 5, .width = 20, .y = 5, .x = 0}, Items,
        [&Menu](int32 Item) {
            printw(std::format("Item {} Selected", Item).c_str());
            Menu.reset();
        },
        [&Menu] {
            printw("Cancelled");
            Menu.reset();
        });
    App.AddChild(Menu);
    App.AddDialog(Menu);

    while (Menu) {
        App.Refresh();
        App.ProcessEvents();
        std::this_thread::sleep_for(25ms);
    }

    App.Refresh();
    std::this_thread::sleep_for(2000ms);
    return 0;
}

int main() {
    CursesApplication App;

    std::vector<FExposure> Exposures{
        {
            .Type = ExposureType::ConcealedKong,
            .Tiles = ParseTilesSpec("5550m"),
            .OriginalTiles = ParseTilesSpec("5550m"),
            .CalledTileIndex = -1,
            .FromPlayer = -1,
        },
        {
            .Type = ExposureType::Chow,
            .Tiles = ParseTilesSpec("234m"),
            .OriginalTiles = ParseTilesSpec("234m"),
            .CalledTileIndex = 1,
            .FromPlayer = 0,
        },
        {
            .Type = ExposureType::SemiOpenKong,
            .Tiles = ParseTilesSpec("5550m"),
            .OriginalTiles = ParseTilesSpec("5550m"),
            .CalledTileIndex = 2,
            .FromPlayer = 1,
        },
        {
            .Type = ExposureType::Pung,
            .Tiles = ParseTilesSpec("777m"),
            .OriginalTiles = ParseTilesSpec("777m"),
            .CalledTileIndex = 2,
            .FromPlayer = 2,
        },
    };

    const auto GetExposures = [&Exposures](int32 Player) {
        auto Out = Exposures;
        for (auto& Exposure : Out) {
            if (Exposure.FromPlayer == Player) {
                ++Exposure.FromPlayer;
                Exposure.FromPlayer %= 4;
            }
        }
        return Out;
    };

    const FDiscards Discards{.Tiles = ParseTilesSpec("257m135s17z2356pWWw12w"),
                             .TileOrientations = {
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Concealed,
                                 TileOrientation::Sideways,
                                 TileOrientation::UpsideDown,
                                 TileOrientation::Normal,
                                 TileOrientation::SidewaysConcealed,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Concealed,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                                 TileOrientation::Normal,
                             }};

    MahjongClientSystem System{};
    System.Player = std::make_unique<RiichiMahjongPlayer>(RiichiMahjongOptions{}, System);
    System.Client = std::make_unique<DummyClient>();
    System.SelfPlayerIdx = 2;
    System.Frontend = std::make_unique<GameScreen>(App, System, 4);

    auto& Player = static_cast<CommonMahjongPlayer&>(*System.Player);
    Player.GameInfo =
        FGameInfo{.CommonData =
                      {
                          .SetIndex = 7,
                          .GameIndex = 2,
                          .GameRepeatIndex = 1,
                          .RiichiAmount = 3000,
                          .PlayerSeats = {1, 2, 3, 0},
                      },
                  .TotalNumTiles = 136,
                  .TotalRetainTiles = 14,
                  .WallIndex = 15,
                  .WallIndexBack = 0,
                  .DoraIndicators = {{TileSuit::Characters, 3}, {TileSuit::Bamboos, 4}},
                  .PlayerPersistentStates =
                      {
                          {.Score = 12300},
                          {.Score = 88000},
                          {.Score = 27400},
                          {.Score = 14800},
                      },
                  .PlayerStates = {{
                                       .Hand =
                                           {
                                               .PureHand = ParseTilesSpec("11z"),
                                               .Exposures = GetExposures(0),
                                           },
                                       .Discards = Discards,
                                   },
                                   {
                                       .Hand =
                                           {
                                               .PureHand = ParseTilesSpec("22z"),
                                               .Exposures = GetExposures(1),
                                           },
                                       .Discards = Discards,
                                   },
                                   {
                                       .Hand =
                                           {
                                               .PureHand = ParseTilesSpec("234056m550p"),
                                               .Exposures = {{
                                                   .Type = ExposureType::Pung,
                                                   .Tiles = ParseTilesSpec("777m"),
                                                   .OriginalTiles = ParseTilesSpec("777m"),
                                                   .CalledTileIndex = 0,
                                                   .FromPlayer = 0,
                                               }},
                                           },
                                       .Discards = Discards,
                                   },
                                   {
                                       .Hand =
                                           {
                                               .PureHand = ParseTilesSpec("44z"),
                                               .Exposures = GetExposures(3),
                                           },
                                       .Discards = Discards,
                                   }}};

    Player.CurrentAllowedCalls = {
        {CallType::Chow,
         {.Calls =
              {
                  {{.Tiles = ParseTilesSpec("456m"),
                    .Data = {static_cast<int32>(CallType::Chow),
                             static_cast<int32>(TileSuit::Characters), 4}},
                   0},
                  {{.Tiles = ParseTilesSpec("345m"),
                    .Data = {static_cast<int32>(CallType::Chow),
                             static_cast<int32>(TileSuit::Characters), 3}},
                   1},
                  {{.Tiles = ParseTilesSpec("234m"),
                    .Data = {static_cast<int32>(CallType::Chow),
                             static_cast<int32>(TileSuit::Characters), 2}},
                   2},
              }}},
        {CallType::Pung,
         {.Calls =
              {
                  {{.Tiles = ParseTilesSpec("555p"),
                    .Data = {static_cast<int32>(CallType::Pung), static_cast<int32>(TileSuit::Dots),
                             5}},
                   2},
              }}},
        {CallType::OpenKong,
         {.Calls = {
              {{.Tiles = ParseTilesSpec("5555p"),
                .Data = {static_cast<int32>(CallType::OpenKong), static_cast<int32>(TileSuit::Dots),
                         5}},
               3},
          }}}};

    auto& Game = static_cast<GameScreen&>(*System.Frontend);
    Game.SetGameInfo(Player.GameInfo);
    Game.Update();
    static_cast<MahjongFrontend&>(Game).ProcessCommand(MahjongFrontend::Command::ReadyForCall);
    App.Refresh();

    // App.AddDialog(Game.TileSelector);

    while (true) {
        App.Refresh();
        App.ProcessEvents();

        std::this_thread::sleep_for(25ms);
    }
}
