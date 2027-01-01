// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <chrono>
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

    void Update(const FDiscards& Discards, bool bIsLastDiscard, bool bIsPicked,
                int TilesPerRow = 6);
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

    void Update(const FHand& Hand, bool bWasLastPick, bool ShowKongs,
                const std::optional<HandHighlightInfo>& Highlight = {});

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

class CallLabel final : public CursesWindow {
public:
    explicit CallLabel(int32 SelfDisplayPosition, const CursesRect& HandRect,
                       const CursesRect& DiscardRect);
    virtual ~CallLabel() override;

    void Update(CallType Type, bool Announced = false, const std::vector<FTile>& Tiles = {});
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

    void Update(const FGameInfo& GameInfo, int32 NextDiscardPlayer);

private:
    const GameScreen& Parent;
    CenterSquareOptions Options;
};

struct WinDialogOptions {
    int Height = 30;
    int Width = 75;
    int NumDoraIndicators = 5;
    bool bShowUraDoraIfRiichi = true;
    bool bShowUraDoraIfNoRiichi = false;
    bool bShowRiichiAmount = true;
    int32 RiichiAmountResolution = 1000;
    std::chrono::seconds AutoConfirmTime = std::chrono::seconds{5};
};

class WinDialog final : public CursesWindow, public Dialog {
public:
    // Scored combination, source of the winning tile, and settlement.
    using WinPage = std::tuple<WinningCombination, FTranscriptEvent, FTranscriptEvent>;
    using NoGamePage = FTranscriptEvent;
    using Page = std::pair<std::variant<WinPage, NoGamePage>, FGameInfo>;

    explicit WinDialog(const GameScreen& Parent, const WinDialogOptions& Options,
                       std::vector<Page> Pages,
                       std::function<void()> OnComplete);
    virtual ~WinDialog() override;

    virtual void ProcessEvents() override;

private:
    void NextPage();
    void UpdateCommon(const FGameInfo& GameInfo, const FTranscriptEvent& ScoreEvent);
    void UpdateWin(const FGameInfo& GameInfo, const WinningCombination& Win,
                   const FTranscriptEvent& Source, const FTranscriptEvent& WinEvent);
    void UpdateNoGame(const FGameInfo& GameInfo, const FTranscriptEvent& NoGameEvent);

    const GameScreen& Parent;
    WinDialogOptions Options;
    std::vector<Page> Pages;
    std::function<void()> OnComplete;
    int32 CurPage = -1;

    std::chrono::system_clock::time_point StartTime;
};

struct MahjongGameView;
class WinMatcher;
class ScrollableMenu;
class EventSelectionManager;

class GameScreen : public MahjongFrontend {
public:
    explicit GameScreen(CursesApplication& App, MahjongClientSystem& System,
                        MahjongGameView& GameView, const WinMatcher& WinMatch, std::size_t NumPlayers);
    virtual ~GameScreen() override;

    const CursesRect& GetCenterSquareDimensions() const;

    void UpdatePlayerDisplayPositions();
    void Update();

    CursesRect Dimensions;
    std::vector<int32> PlayerDisplayPositions;

protected:
    virtual void ProcessEvent(const FTranscriptEvent& Event) override;
    virtual void ProcessCommand(Command Command) override;
    virtual void StartDiscard();
    virtual void StartCall(bool bStartDiscardIfCancelled = false);
    virtual void StartWinDialog();
    void StartDeclaration(TranscriptEventType Type, bool AllowYes = true);
    void StartPatternMenu(int32 Cursor = 0, bool Retry = false, bool Confirm = false);
    std::vector<int32> Claimed;
    virtual void CancelInteractive();
    virtual std::vector<chtype> GetCallEventName(const FTranscriptEvent& Event) const;

private:
    const FHand& GetHand(int32 Player = -1) const;

    CursesApplication& App;
    MahjongClientSystem& System;
    MahjongGameView& GameView;
    const WinMatcher& WinMatch;
    std::shared_ptr<CenterSquare> Square;
    std::vector<std::shared_ptr<DiscardsWindow>> Discards;
    std::vector<std::shared_ptr<HandWindow>> Hands;
    std::vector<std::shared_ptr<CallLabel>> CallLabels;

    std::vector<std::pair<CallType, AllowedEvents>> AllowedCalls;
    std::shared_ptr<ScrollableMenu> Menu;
    std::shared_ptr<EventSelectionManager> EventSelector;
    std::shared_ptr<WinDialog> WinnerDialog;

    int32 LastDiscardPlayer = -1;
    bool bLastDiscardWasPicked = false;

    static constexpr std::chrono::duration CallDisplayDuration = std::chrono::seconds{2};
    struct DisplayedCall {
        CallType Type = CallType::None;
        std::chrono::system_clock::time_point Time;
        bool Announced = false;
        std::vector<FTile> Tiles;
    };
    std::vector<DisplayedCall> PlayerLastCalls;

    friend class EventSelectionManager;
    friend class WinDialog;
};

class ScrollableMenu final : public CursesWindow, public Dialog {
public:
    explicit ScrollableMenu(const CursesRect& Rect, std::vector<std::vector<chtype>> Items,
                            std::function<void(int32)> OnItemSelected,
                            std::function<void()> OnCancel);
    virtual ~ScrollableMenu() override;
    void Select(int32 Index);

    void Update();
    virtual void ProcessEvents() override;

private:
    void MoveCursor(bool bForward, bool bShift);

    std::vector<std::vector<chtype>> Items;
    std::function<void(int32)> OnItemSelected;
    std::function<void()> OnCancel;

    int32 CurrentVisibleStart = 0;
    int32 CurrentActive = 0;
};

class EventSelectionManager final : public Dialog {
public:
    struct TileIndex {
        int32 HandIdx = -1;
        int32 ExposureIdx = -1;
        std::size_t TileIdx = 0;

        auto operator<=>(const TileIndex& other) const = default;
    };

    struct TileEntry : HandWindow::TileEntry {
        int32 HandIdx{-1};

        auto operator<=>(const TileEntry& other) const = default;
        operator TileIndex() const {
            return TileIndex{HandIdx, ExposureIdx, TileIdx};
        }
    };

    explicit EventSelectionManager(GameScreen& Parent, AllowedEvents SelectionRule,
                                   std::function<void(FTranscriptEvent)> OnComplete,
                                   std::function<void()> OnCancel, bool bAutoComplete,
                                   bool bAutoCompleteOnInitial, bool bIsMultiple);
    void Initialize();
    virtual ~EventSelectionManager() override;

    virtual void ProcessEvents() override;
    std::vector<HandHighlightInfo> GetHighlightInfo() const;

private:
    void MoveCursor(int Key, bool bShift);
    std::vector<FTile> GetSelectedTiles() const;
    void UpdateSelectableTiles();
    bool CheckCompleteSelection(bool bIsInit);

    // Joker exchange is quite different from everything else
    void UpdateSelectableTilesByCandidates();
    void UpdateSelectableTilesJokerExchange();
    std::vector<HandHighlightInfo> GetHighlightInfoJokerExchange() const;

    void CompleteSelection(std::vector<FTile> Tiles);
    void CompleteSelectionJokerExchange();

    GameScreen& Parent;
    std::shared_ptr<ScrollableMenu> Menu;

    AllowedEvents SelectionRule;
    std::vector<std::vector<FTile>> SortedCandidates;
    std::map<TileIndex, std::pair<TileEntry, std::vector<TileEntry>>> JokerExchangeMapSelf;
    std::map<TileIndex, std::pair<TileEntry, std::vector<TileEntry>>> JokerExchangeMapOther;
    bool bAutoComplete;
    bool bAutoCompleteOnInitial;
    bool bIsMultiple;

    std::set<TileEntry> SelectableTiles;
    TileEntry CurrentActive{};
    std::vector<TileIndex> CurrentSelectedTiles;
    bool bIsJokerExchange = false;
    bool bPartlyFixed = false;
    bool bFullyFixed = false;

    std::function<void(FTranscriptEvent)> OnComplete;
    std::function<void()> OnCancel;
};
