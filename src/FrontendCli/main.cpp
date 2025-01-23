// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "FrontendCli/Curses.h"
#include "FrontendCli/MahjongWidgets.h"

int main() {
    CursesApplication App;
    attron(A_UNDERLINE);
    printw("Hello Curses!");
    attroff(A_UNDERLINE);
    printw(" This is non-bold text.");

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

    GameScreen Game(App, {2, 3, 0, 1});
    Game.Update(FGameInfo{.CommonData =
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
                                                       .PureHand = ParseTilesSpec("33z"),
                                                       .Exposures = GetExposures(2),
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
                                           }}});
    App.Refresh();

    while (true) {
        if (getch() == KEY_RESIZE) {
            App.Refresh();
        } else {
            break;
        }
    }
}
