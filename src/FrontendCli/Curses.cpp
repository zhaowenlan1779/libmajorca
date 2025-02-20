// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "FrontendCli/Curses.h"
#include "Core/Common.h"

CursesWindow::CursesWindow(const CursesRect& Rect) : Dimensions(Rect) {
    Window = newwin(Rect.height, Rect.width, Rect.y, Rect.x);
    keypad(Window, true);
    meta(Window, true);
    nodelay(Window, true);
}

CursesWindow::CursesWindow(WINDOW* InWindow) : Window(InWindow) {
    keypad(Window, true);
    meta(Window, true);
    nodelay(Window, true);
}

CursesWindow::~CursesWindow() {
    if (Window == stdscr) {
        endwin();
    } else {
        werase(Window);
        wnoutrefresh(Window);
        delwin(Window);
    }
}

void CursesWindow::NoutRefresh(bool bRecursive) {
    wnoutrefresh(Window);
    if (bRecursive) {
        std::vector<std::weak_ptr<CursesWindow>> NewChildren;
        for (auto& WeakChild : Children) {
            if (auto Child = WeakChild.lock()) {
                Child->NoutRefresh(bRecursive);
                NewChildren.emplace_back(std::move(WeakChild));
            }
        }
        Children = std::move(NewChildren);
    }
}

void CursesWindow::Refresh(bool bRecursive) {
    NoutRefresh(bRecursive);
    doupdate();
}

void CursesWindow::AddChild(std::weak_ptr<CursesWindow> Child) {
    Children.emplace_back(std::move(Child));
}

Dialog::~Dialog() = default;

ColorPairs::ColorPair::ColorPair(short PairNumber, short Fg, short Bg) {
    init_pair(PairNumber, Fg, Bg);
}

static WINDOW* InitCurses() {
    initscr();
    cbreak();
    noecho();
    curs_set(0);
    if (has_colors()) {
        start_color();
        // This initializes all the color pairs
        ColorPairs{};
    }
    return stdscr;
}

CursesApplication::CursesApplication() : CursesWindow(InitCurses()) {}
CursesApplication::~CursesApplication() = default;

void CursesApplication::ProcessEvents() {
    if (Dialogs.empty()) {
        return;
    }

    for (int32 i = Dialogs.size() - 1; i >= 0; --i) {
        if (auto Dialog = Dialogs[i].lock()) {
            if (Dialog->bIsActive) {
                Dialog->ProcessEvents();
                break;
            }
        } else {
            Dialogs.erase(Dialogs.begin() + i);
        }
    }
}

void CursesApplication::AddDialog(std::weak_ptr<Dialog> Dialog) {
    Dialogs.emplace_back(std::move(Dialog));
}
