#pragma once

#include "library.h"
#include "sessions.h"
#include "tray.h"

#include <gpui/gpui.h>
#include <gpui/image.h>

#include <deque>

namespace simulation {

enum class Level { info, success, warning, error };

struct LogLine {
    std::string time;
    std::string text;
    Level level;
};

struct MainView {
    Library library;
    Sessions sessions;
    TrayIcon tray;
    std::vector<const Game*> visible;
    std::deque<LogLine> log;
    gpui::InputState search;
    gpui::Entity<gpui::ImageCache> coverCache;
    AppId cachedCover = 0;
    AppId selected = 0;
    float gamesY = 0;
    float logY = 0;
    bool activeOnly = false;
    bool steamOpen = false;
    unsigned ticks = 0;

    void record(std::string text, Level level = Level::info);
    void reload();
    void filter();
    const Game* game(AppId id) const;

    static void onSearch(MainView*, gpui::Ctx*, const gpui::InputEvent*);
    static void onKey(MainView*, gpui::Ctx*, const gpui::KeyEvent*);
    static void onTick(MainView*, gpui::Ctx*, const gpui::TickEvent*);
    static void onScroll(MainView*, gpui::Ctx*, const gpui::ScrollEvent*, int64_t);
    static void onRefresh(MainView*, gpui::Ctx*, const gpui::ClickEvent*);
    static void onSelect(MainView*, gpui::Ctx*, const gpui::ClickEvent*, int64_t);
    static void onFilter(MainView*, gpui::Ctx*, const gpui::ClickEvent*, int64_t);
    static void onCopy(MainView*, gpui::Ctx*, const gpui::ClickEvent*);
    static void onToggle(MainView*, gpui::Ctx*, const gpui::ClickEvent*);
    static void onStopAll(MainView*, gpui::Ctx*, const gpui::ClickEvent*);
    static void onClearLog(MainView*, gpui::Ctx*, const gpui::ClickEvent*);

    static gpui::El* Render(MainView*, gpui::Ctx*);
};

} // namespace simulation
