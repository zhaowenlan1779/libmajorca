// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

// This is a C++ wrapper of common curses stuff
// Similar to libncurses++, but I intended it to be usable with other implementations like PDCurses

#pragma once

#include <memory>
#include <vector>
#ifdef USE_NCURSES_INCLUDE_DIR
#include <ncurses/curses.h>
#else
#include <curses.h>
#endif

struct ColorPairs {
    struct ColorPair {
        explicit ColorPair(short PairNumber, short FgColor, short BgColor);
    };

#define DEFINE_PAIR(Fg, Bg)                                                                        \
    static constexpr int Fg##_##Bg = COLOR_PAIR(__LINE__);                                         \
    ColorPair Color##Fg##_##Bg {                                                                   \
        __LINE__, COLOR_##Fg, COLOR_##Bg                                                           \
    }

    DEFINE_PAIR(BLACK, WHITE);
    DEFINE_PAIR(RED, BLACK);
    DEFINE_PAIR(GREEN, BLACK);
    DEFINE_PAIR(BLUE, BLACK);
    DEFINE_PAIR(WHITE, BLACK);
    DEFINE_PAIR(RED, WHITE);
    DEFINE_PAIR(GREEN, WHITE);
    DEFINE_PAIR(BLUE, WHITE);
    DEFINE_PAIR(RED, YELLOW);
    DEFINE_PAIR(GREEN, YELLOW);
    DEFINE_PAIR(BLUE, YELLOW);
    DEFINE_PAIR(BLACK, YELLOW);

#undef DEFINE_PAIR
};

struct CursesRect {
    int height;
    int width;
    int y;
    int x;
};

class CursesWindow {
public:
    explicit CursesWindow(const CursesRect& Rect);
    virtual ~CursesWindow();

    void NoutRefresh(bool bRecursive = true);
    void Refresh(bool bRecursive = true);
    void AddChild(std::weak_ptr<CursesWindow> Child);

    operator WINDOW*() {
        return Window;
    }
    operator const WINDOW*() const {
        return Window;
    }

    const CursesRect& GetDimensions() const {
        return Dimensions;
    }

protected:
    explicit CursesWindow(WINDOW* Window);

    WINDOW* Window;
    CursesRect Dimensions;
    std::vector<std::weak_ptr<CursesWindow>> Children;
};

class Dialog {
public:
    virtual ~Dialog();
    virtual void ProcessEvents() = 0;

    bool bIsActive = true;
};

class CursesApplication : public CursesWindow {
public:
    explicit CursesApplication();
    virtual ~CursesApplication() override;

    void ProcessEvents();
    void AddDialog(std::weak_ptr<Dialog> Dialog);

private:
    std::vector<std::weak_ptr<Dialog>> Dialogs;
};
