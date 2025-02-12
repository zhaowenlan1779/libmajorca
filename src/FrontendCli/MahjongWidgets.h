// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <functional>
#include <optional>
#include <set>
#include <variant>
#include "Core/Calls/Call.h"
#include "Core/MahjongRule.h"
#include "FrontendCli/Curses.h"

class GameScreen;

enum class HighlightType {
    Active,
    Selected,
    Disabled,
    Normal,
    Count,
};

class TileTableWindow : public CursesWindow {
public:
    struct TileRow {
        std::vector<FTile> Tiles;
        std::vector<TileOrientation> Orientations;
        std::vector<HighlightType> Highlight;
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
    // Returns tile positions
    std::vector<std::pair<int, int>> Update(const std::vector<TileRow>& Rows);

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

struct HandHighlightInfo {
    std::vector<HighlightType> PureHand;
    std::vector<std::vector<HighlightType>> Exposures;
};

class HandWindow final : public TileTableWindow {
public:
    explicit HandWindow(const GameScreen& Parent, int MaxTilesInHand, int MaxExposures,
                        int32 SelfDisplayPosition);
    virtual ~HandWindow() override;

    void Update(const FHand& Hand, const std::optional<HandHighlightInfo>& Highlight = {});

    struct TileEntry {
        int y{};
        int x{};
        int32 ExposureIdx = -1;
        std::size_t TileIdx = 0;

        auto operator<=>(const TileEntry& other) const = default;
    };
    const std::vector<TileEntry>& GetTilePositions() const {
        return TilePositions;
    }

private:
    int GetSidewaysTileIndex(const FExposure& Exposure) const;

    const GameScreen& Parent;
    int32 SelfDisplayPosition;
    std::vector<TileEntry> TilePositions;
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

class ScrollableMenu;
class TileSelectionManager;

class GameScreen {
public:
    explicit GameScreen(CursesApplication& App, std::vector<int32> PlayerDisplayPositions);
    ~GameScreen();

    const CursesRect& GetCenterSquareDimensions() const;

    void SetGameInfo(const FGameInfo& GameInfo);
    void Update();

    CursesRect Dimensions;
    std::vector<int32> PlayerDisplayPositions;
    int32 SelfPlayerIndex;

    std::shared_ptr<TileSelectionManager> TileSelector;

private:
    std::shared_ptr<CenterSquare> Square;
    std::vector<std::shared_ptr<DiscardsWindow>> Discards;
    std::vector<std::shared_ptr<HandWindow>> Hands;
    std::shared_ptr<ScrollableMenu> Menu;

    FGameInfo GameInfo;

    friend class TileSelectionManager;
};

class ScrollableMenu : public CursesWindow, public Dialog {
public:
    explicit ScrollableMenu(const CursesRect& Rect, std::vector<std::string> Items,
                            std::function<void(int32)> OnItemSelected,
                            std::function<void()> OnCancel);
    virtual ~ScrollableMenu() override;

    void Update();
    virtual void ProcessEvents() override;

private:
    void MoveCursor(bool bForward, bool bShift);

    std::vector<std::string> Items;
    std::function<void(int32)> OnItemSelected;
    std::function<void()> OnCancel;

    int32 CurrentVisibleStart = 0;
    int32 CurrentActive = 0;
};

class TileSelectionManager final : public Dialog {
public:
    using AllowedDiscards = std::vector<std::vector<FTile>>;
    using SelectionRuleT = std::variant<AllowedEvents, AllowedDiscards>;

    explicit TileSelectionManager(GameScreen& Parent, SelectionRuleT SelectionRule,
                                  std::function<void(std::vector<FTile>)> OnComplete,
                                  std::function<void()> OnCancel, bool bAutoComplete,
                                  bool bAutoCompleteOnInitial, bool bIsMultiple);
    virtual ~TileSelectionManager() override;

    virtual void ProcessEvents() override;

    struct TileEntry : HandWindow::TileEntry {
        int32 HandIdx{-1};

        auto operator<=>(const TileEntry& other) const = default;
    };

    struct TileIndex {
        int32 HandIdx = -1;
        int32 ExposureIdx = -1;
        std::size_t TileIdx = 0;

        auto operator<=>(const TileIndex& other) const = default;
    };

    std::vector<HandHighlightInfo> GetHighlightInfo() const;

private:
    void MoveCursor(int Key, bool bShift);
    std::vector<FTile> GetSortedSelectedTiles() const;
    void UpdateSelectableTiles();
    void UpdateSelectableTiles(const AllowedDiscards& Discards);
    void UpdateSelectableTiles(const AllowedCalls& Extended);
    void UpdateSelectableTiles(const std::vector<FTranscriptEvent>& Candidates);

    void UpdateSelectableTilesByCandidates();

    // Joker exchange is quite different from everything else
    void UpdateSelectableTilesJokerExchange(const std::vector<FTranscriptEvent>& Candidates);
    std::vector<HandHighlightInfo> GetHighlightInfoJokerExchange() const;

    GameScreen& Parent;

    SelectionRuleT SelectionRule;
    std::vector<std::vector<FTile>> SortedCandidates;
    bool bAutoComplete;
    bool bAutoCompleteOnInitial;
    bool bIsMultiple;

    std::set<TileEntry> SelectableTiles;
    TileEntry CurrentActive{};
    std::vector<TileIndex> CurrentSelectedTiles;
    bool bIsJokerExchange = false;

    std::function<void(std::vector<FTile>)> OnComplete;
    std::function<void()> OnCancel;
};
