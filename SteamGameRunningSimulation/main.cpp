#include "view.h"

#include <base/lib.h>
#include <gpui/assets.h>
#include <gpui/scene.h>
#include <ui/lib.h>

#include <algorithm>
#include <format>

using namespace gpui;

void base::log(Str text) {
    OutputDebugStringA(std::string(text.s ? text.s : "", len(text)).c_str());
    OutputDebugStringA("\n");
}

namespace simulation {

void MainView::record(std::string text, Level level) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    log.push_front({std::format("{:02}:{:02}:{:02}", t.wHour, t.wMinute, t.wSecond),
                    std::move(text), level});
    if (log.size() > 1000) log.pop_back();
    logY = 0;
}

const Game* MainView::game(AppId id) const {
    const auto it = std::ranges::find(library.games, id, &Game::id);
    return it == library.games.end() ? nullptr : &*it;
}

void MainView::filter() {
    std::string_view query(InputCStr(&search));
    visible.clear();
    for (const auto& entry : library.games) {
        if (activeOnly && !sessions.find(entry.id)) continue;
        if (matches(entry, query)) visible.push_back(&entry);
    }
    if (!visible.empty() && std::ranges::none_of(visible, [&](const auto* entry) {
            return entry->id == selected;
        })) {
        selected = visible.front()->id;
    }
}

void MainView::reload() {
    const auto paths = localPaths();
    if (!paths.steam.empty()) {
        const auto cache = utf8(paths.steam / "appcache" / "librarycache");
        AssetsAddRoot(Str(cache.c_str()));
    }
    auto fresh = discover(paths);
    // A shortcut can disappear while its session is running. Keep that row
    // reachable until the process is stopped, even after a library rescan.
    for (const auto& entry : library.games) {
        if (sessions.find(entry.id) && std::ranges::find(fresh.games, entry.id, &Game::id) ==
                                           fresh.games.end()) {
            fresh.games.push_back(entry);
        }
    }
    library = std::move(fresh);
    gamesY = 0;
    filter();
    steamOpen = steamRunning();
    record(steamOpen ? "检测到 Steam 客户端" : "请先启动 Steam 客户端并登录",
           steamOpen ? Level::info : Level::warning);
    record(std::format("已扫描 {} 个 Steam 库和 {} 个桌面快捷方式",
                       library.folders, library.shortcuts));
    if (library.games.empty())
        record("未找到游戏，请检查 Steam 库或桌面快捷方式", Level::warning);
    else
        record(std::format("游戏库已更新，共 {} 款游戏", library.games.size()), Level::success);
}

void MainView::onTick(MainView* self, Ctx* cx, const TickEvent*) {
    bool changed = false;
    if (++self->ticks % 12 == 0) {
        const bool open = steamRunning();
        if (open != self->steamOpen) {
            self->steamOpen = open;
            self->record(open ? "Steam 已启动" : "Steam 已退出",
                         open ? Level::success : Level::warning);
            changed = true;
        }
    }
    if (self->sessions.size()) {
        auto changes = self->sessions.poll();
        for (const auto& change : changes) {
            const auto* entry = self->game(change.id);
            auto name = entry ? entry->name : std::to_string(change.id);
            self->record(name + " · " + change.message, change.error ? Level::error : Level::success);
        }
        if (!changes.empty()) {
            self->filter();
            if (self->activeOnly) self->gamesY = 0;
            changed = true;
        }
        if (self->ticks % 4 == 0) changed = true;
    }
    self->tray.tick(self->library, self->sessions, changed);
    if (changed && WindowIsVisible(cx->win)) Notify(cx);
}

void MainView::onRefresh(MainView* self, Ctx* cx, const ClickEvent*) {
    ImageCacheClear(cx->app);
    self->cachedCover = 0;
    self->reload();
    Notify(cx);
}

void MainView::onSelect(MainView* self, Ctx* cx, const ClickEvent*, int64_t id) {
    self->selected = static_cast<AppId>(id);
    Notify(cx);
}

void MainView::onFilter(MainView* self, Ctx* cx, const ClickEvent*, int64_t active) {
    self->activeOnly = active != 0;
    self->gamesY = 0;
    self->filter();
    Notify(cx);
}

void MainView::onSearch(MainView* self, Ctx* cx, const InputEvent*) {
    self->gamesY = 0;
    self->filter();
    Notify(cx);
}

void MainView::onKey(MainView* self, Ctx* cx, const KeyEvent* event) {
    if (!event->down || event->held || event->imeInProgress) return;
    if (event->vk == VK_F5) onRefresh(self, cx, nullptr);
    if (event->ctrl && event->vk == KeyF) InputFocus(&self->search, cx);
    if (event->vk == KeyEscape && self->search.focused) {
        InputSetValue(&self->search, {});
        onSearch(self, cx, nullptr);
    }
}

void MainView::onScroll(MainView* self, Ctx* cx, const ScrollEvent* event, int64_t isLog) {
    (isLog ? self->logY : self->gamesY) = event->offsetY;
    Notify(cx);
}

void MainView::onCopy(MainView* self, Ctx* cx, const ClickEvent*) {
    ClipboardSetText(cx->win, fmt("%u", self->selected));
    self->record("已复制 App ID " + std::to_string(self->selected));
    Notify(cx);
}

void MainView::onToggle(MainView* self, Ctx* cx, const ClickEvent*) {
    const auto* entry = self->game(self->selected);
    if (!entry) return;
    if (self->sessions.find(entry->id)) {
        self->sessions.stop(entry->id);
    } else {
        const auto error = self->sessions.start(entry->id);
        if (error.empty()) self->record(entry->name + " · 正在连接 Steam");
        else self->record(entry->name + " · " + error, Level::error);
    }
    Notify(cx);
}

void MainView::onStopAll(MainView* self, Ctx* cx, const ClickEvent*) {
    self->sessions.stopAll();
    Notify(cx);
}

void MainView::onClearLog(MainView* self, Ctx* cx, const ClickEvent*) {
    self->log.clear();
    self->logY = 0;
    Notify(cx);
}

} // namespace simulation

int GpuiMain(int, char**) {
    using simulation::MainView;
    // This GPUI revision can skip newly decoded bitmaps during scene replay.
    // Let GPUI draw the tree directly when a frame is requested.
    SceneTakeArg(StrL("__scene=off"));
    App* app = AppNew();
    if (!app) return 1;
    component::Init(app);
    component::LocaleSet(StrL("zh-CN"));
    ThemeSet(app, ThemeMode::Dark);
    ThemeSetRadius(app, 7);
    ThemeUpdate(app, [](Theme* t) {
        t->background = RgbaHex(0x10141b);
        t->titleBar = RgbaHex(0x151b24);
        t->foreground = RgbaHex(0xeff3fa);
        t->mutedFg = RgbaHex(0x97a4b7);
        t->border = t->titleBarBorder = RgbaHex(0x29313e);
        t->inputBg = RgbaHex(0x10151d);
        t->inputBorder = RgbaHex(0x303948);
        t->buttonPrimary = t->primary = t->ring = t->caret = RgbaHex(0x5ce3be);
        t->buttonPrimaryFg = t->primaryFg = RgbaHex(0x0a2721);
        t->buttonPrimaryHover = t->primaryHover = RgbaHex(0x83f2d3);
        t->buttonPrimaryActive = t->primaryActive = RgbaHex(0x3ac49f);
        t->secondaryHover = RgbaHex(0x27313d);
        t->secondaryActive = RgbaHex(0x333f50);
    });

    const auto view = EntityNew<MainView>(app);
    auto* self = view.Get(app);
    self->coverCache = EntityNewState<ImageCache>(app);
    InputSetPlaceholder(&self->search, StrL("搜索游戏或 App ID"));
    self->search.onChange = ListenTo(view, &MainView::onSearch);
    self->reload();

    WinOpts options{};
    options.clientTitleBar = true;
    options.minSize = {800, 540};
    auto* win = KitOpenWindow(app, StrL("Steam 运行模拟器"), 1100, 732, view.id, options);
    if (!win) {
        AppFree(app);
        return 1;
    }
    if (!self->tray.attach(win))
        self->record("托盘初始化失败，将使用普通最小化", simulation::Level::warning);
    WindowSetInterval(win, 250, ListenTo(view, &MainView::onTick));
    WindowOnKey(win, ListenTo(view, &MainView::onKey));
    const int rc = AppRun(app);
    AppFree(app);
    return rc;
}
