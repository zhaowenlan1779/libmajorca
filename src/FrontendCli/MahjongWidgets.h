// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/MahjongRule.h"
#include "FrontendCli/Curses.h"

class GameScreen;

class TileTableWindow : public CursesWindow {
public:
    struct TileRow {
        std::vector<FTile> Tiles;
        std::vector<TileOrientation> Orientations;
    };
    enum class Orientation {
        Normal,
        SidewaysFaceLeft,
        SidewaysFaceRight,
        UpsideDown,
    };

    explicit TileTableWindow(const CursesRect& Rect, Orientation Orien,
                             bool bTopLeftJustified = true);
    virtual ~TileTableWindow() override;

protected:
    void Update(const std::vector<TileRow>& Rows);

    Orientation Orien;
    bool bTopLeftJustified = true;
};

class DiscardsWindow final : public TileTableWindow {
public:
    explicit DiscardsWindow(const GameScreen& Parent, int MaxCol, int MaxRow, int MaxSideways,
                            int32 SelfDisplayPosition);
    virtual ~DiscardsWindow() override;

    void Update(const FDiscards& Discards, int TilesPerRow = 6);
};

class HandWindow final : public TileTableWindow {
public:
    explicit HandWindow(const GameScreen& Parent, int MaxTilesInHand, int MaxExposures,
                        int32 SelfDisplayPosition);
    virtual ~HandWindow() override;

    void Update(const FHand& Hand);

private:
    int GetSidewaysTileIndex(const FExposure& Exposure) const;

    const GameScreen& Parent;
    int32 SelfDisplayPosition;
};

struct CenterSquareOptions {
    int Height;
    int Width;
    int NumDoraIndicators = 5;
    bool bShowRiichiAmount = true;
    int32 RiichiAmountResolution = 1000;
    int32 ScoreResolution = 100;
};

class CenterSquare final : public CursesWindow {
public:
    explicit CenterSquare(const GameScreen& Parent, const CenterSquareOptions& Options);
    virtual ~CenterSquare() override;

    void Update(const FGameInfo& GameInfo);

private:
    const GameScreen& Parent;
    CenterSquareOptions Options;
};

class GameScreen {
public:
    explicit GameScreen(CursesApplication& App, std::vector<int32> PlayerDisplayPositions);
    ~GameScreen();

    const CursesRect& GetCenterSquareDimensions() const;

    void Update(const FGameInfo& GameInfo);

    CursesRect Dimensions;
    std::vector<int32> PlayerDisplayPositions;

private:
    std::shared_ptr<CenterSquare> Square;
    std::vector<std::shared_ptr<DiscardsWindow>> Discards;
    std::vector<std::shared_ptr<HandWindow>> Hands;
};
