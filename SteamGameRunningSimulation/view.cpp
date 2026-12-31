#include "view.h"

#include <base/lib.h>
#include <ui/lib.h>

#include <algorithm>

using namespace gpui;

namespace simulation {
namespace {

constexpr float rowHeight = 60;
const auto sidebar = RgbaHex(0x161c25);
const auto secondary = RgbaHex(0xc3cedd);
const auto positive = RgbaHex(0x5ce3be);
const auto warning = RgbaHex(0xffca77);
const auto negative = RgbaHex(0xff8b93);

El* row(Ctx* cx, float gap = 0) {
    return Div(cx->a)->FlexRow()->ItemsCenter()->Gap(gap);
}

El* label(Ctx* cx, Str text, float size, Rgba color) {
    return TextEl(cx->a, text)->Font(size)->Fg(color);
}

El* dot(Ctx* cx, Rgba color) {
    return Div(cx->a)->W(7)->H(7)->Radius(4)->Bg(color)->Shrink0();
}

El* separator(Ctx* cx, float height) {
    return Div(cx->a)->W(1)->H(height)->Shrink0()->Bg(ThemeNow(cx->app).border);
}

El* tool(Ctx* cx, Str id, Str tip, IconName icon, Listener onClick) {
    return component::Button::New(cx, id)->Ghost()->WithSize(UiSize::Small)
        ->Icon(icon)->AccessibilityLabel(tip)->Tooltip(tip)->OnClick(onClick)
        ->IntoEl()->Fg(secondary)->Cursor(CursorKind::Pointer);
}

El* brand(Ctx* cx) {
    const auto& th = ThemeNow(cx->app);
    return row(cx, 10)
        ->Child(row(cx)->W(23)->H(23)->Radius(7)->Bg(positive)->JustifyCenter()
                 ->Child(IconEl(cx->a, IconName::Play, 15)->Fg(th.primaryFg)))
        ->Child(label(cx, StrL("Steam 运行模拟器"), 14, th.foreground)->Semibold());
}

El* titleBar(Ctx* cx, bool steamOpen) {
    auto* status = row(cx, 8)->PadR(10)
        ->Child(dot(cx, steamOpen ? positive : warning))
        ->Child(label(cx, steamOpen ? StrL("Steam 已启动") : StrL("Steam 未启动"),
                      12, secondary))
        ->Child(separator(cx, 16)->MarginL(10));
    return component::TitleBar::New(cx)->Child(brand(cx))->Child(status)->IntoEl()
        ->H(46)->PadL(18)->Bg(RgbaHex(0x121720));
}

El* filterTab(Ctx* cx, MainView* self, bool active) {
    const auto& th = ThemeNow(cx->app);
    const bool chosen = self->activeOnly == active;
    const auto name = active ? StrL("运行中") : StrL("全部游戏");
    const auto count = active ? self->sessions.size() : self->library.games.size();
    const int key = HashClickId(active ? StrL("running") : StrL("all"));
    return row(cx, 7)->H(38)->PadX(3)
        ->BorderB(2, chosen ? positive : RgbaTransparent())
        ->Click(key)->FocusId(key)->TabStop(true)->FocusRing()
        ->Role(AccessibilityRole::Button)->AriaLabel(name)->AriaSelected(chosen)
        ->Cursor(CursorKind::Pointer)->Fg(chosen ? positive : th.mutedFg)
        ->HoverFg(th.foreground)->OnClick(Listen(cx, &MainView::onFilter, active))
        ->Child(TextEl(cx->a, name)->Font(13)->Medium())
        ->Child(TextEl(cx->a, fmt("%zu", count))->Font(12)->Semibold());
}

El* gameIcon(Ctx* cx, const Game& entry) {
    auto* fallback = row(cx)->JustifyCenter()->Bg(RgbaHex(0x2a3341))->Radius(6)->W(34)->H(34)
        ->Child(IconEl(cx->a, IconName::GalleryVerticalEnd, 18)->Fg(secondary));
    auto* icon = entry.icon.empty() ? fallback :
        ImageEl(cx->a, Str(entry.icon.c_str()))->ObjectFitMode(ObjectFit::Cover)->WithFallback(fallback);
    return icon->W(34)->H(34)->Radius(6)->Shrink0();
}

El* gameRow(Ctx* cx, MainView* self, const Game& entry) {
    const auto& th = ThemeNow(cx->app);
    const bool chosen = self->selected == entry.id;
    const auto* state = self->sessions.find(entry.id);
    const auto name = Str(entry.name.c_str());
    const int key = HashClickId(fmt("game-%u", entry.id));
    auto* line = row(cx, 12)->SizeFull()->PadX(12)->Radius(8)
        ->Bg(chosen ? RgbaHex(0x203c3b) : RgbaTransparent())
        ->HoverBg(chosen ? RgbaHex(0x274746) : RgbaHex(0x202834))
        ->Cursor(CursorKind::Pointer)->Click(key)->FocusId(key)->TabStop(true)->FocusRing()
        ->Role(AccessibilityRole::Button)->AriaLabel(name)->AriaSelected(chosen)
        ->OnClick(Listen(cx, &MainView::onSelect, entry.id))
        ->Child(gameIcon(cx, entry))
        ->Child(Div(cx->a)->FlexCol()->Flex1()->MinW(0)->Gap(3)
            ->Child(label(cx, name, 14, chosen ? th.foreground : secondary)
                ->W(kFill)->Truncate()->Medium())
            ->Child(label(cx, fmt("App ID  %u", entry.id), 12, chosen ? positive : th.mutedFg)));
    if (chosen) line->Child(Div(cx->a)->Absolute()->Left(0)->Top(14)
        ->W(3)->H(28)->Radius(2)->Bg(positive));
    if (state) line->Child(dot(cx, state->phase == Phase::running ? positive : warning));
    return Div(cx->a)->H(rowHeight)->Shrink0()->W(kFill)->PadY(2)->PadX(10)->Child(line);
}

El* scrollArea(Ctx* cx, MainView* self, bool isLog) {
    return Div(cx->a)->FlexCol()->Flex1()->MinH(0)->W(kFill)->ClipY()
        ->ScrollY(isLog ? self->logY : self->gamesY)
        ->ScrollId(HashClickId(isLog ? StrL("logs") : StrL("library")))
        ->OnScroll(Listen(cx, &MainView::onScroll, isLog));
}

El* gameList(Ctx* cx, MainView* self) {
    const int count = static_cast<int>(self->visible.size());
    auto* list = scrollArea(cx, self, false);
    const auto range = VirtualListVisibleRows(count, rowHeight, self->gamesY,
                                              WindowSize(cx->win).dipH);
    if (range.first > 0) list->Child(Div(cx->a)->H(rowHeight * range.first)->Shrink0());
    for (int i = range.first; i < range.end; ++i)
        list->Child(gameRow(cx, self, *self->visible[i]));
    if (range.end < count)
        list->Child(Div(cx->a)->H(rowHeight * (count - range.end))->Shrink0());
    if (!count) {
        const auto message = len(InputValue(&self->search)) ? StrL("没有匹配的游戏") :
                             self->activeOnly ? StrL("暂无运行中的游戏") : StrL("游戏库为空");
        list->Child(label(cx, message, 13, ThemeNow(cx->app).mutedFg)->TextCenter()->PadT(32));
    }
    return list;
}

El* libraryPane(Ctx* cx, MainView* self, float width) {
    const auto& th = ThemeNow(cx->app);
    auto* header = Div(cx->a)->FlexCol()->W(kFill)->Shrink0()
        ->PadX(20)->PadT(16)->Gap(10)->BorderB(1, th.border)
        ->Child(row(cx)->W(kFill)->JustifyBetween()
            ->Child(label(cx, StrL("游戏库"), 20, th.foreground)->Semibold())
            ->Child(tool(cx, StrL("reload"), StrL("刷新游戏库  F5"),
                         IconName::RefreshCw, Listen(cx, &MainView::onRefresh))))
        ->Child(component::Input::New(cx, StrL("search"), &self->search)
            ->AriaLabel(StrL("搜索游戏或 App ID"))->W(kFill)->Cleanable()
            ->Prefix(IconEl(cx->a, IconName::Search, 16)->Fg(th.mutedFg))
            ->IntoEl()->H(36))
        ->Child(row(cx, 24)->Child(filterTab(cx, self, false))->Child(filterTab(cx, self, true)));
    auto* pane = Div(cx->a)->FlexCol()->W(width)->H(kFill)->Shrink0()
        ->Bg(sidebar)->BorderR(1, th.border)->Child(header)
        ->Child(gameList(cx, self)->MarginY(8));
    if (self->sessions.size()) {
        pane->Child(row(cx)->W(kFill)->PadX(18)->H(56)->Shrink0()->BorderT(1, th.border)
            ->JustifyBetween()
            ->Child(label(cx, fmt("%zu 个模拟进程", self->sessions.size()), 13, positive))
            ->Child(component::Button::New(cx, StrL("stop-all"))->Ghost()
                ->Label(StrL("全部停止"))->Icon(IconName::Square)->WithSize(UiSize::Small)
                ->OnClick(Listen(cx, &MainView::onStopAll))->IntoEl()->Fg(negative)));
    }
    return pane;
}

El* banner(Ctx* cx, MainView* self, const Game& entry, float height, float inset, bool narrow) {
    const auto& th = ThemeNow(cx->app);
    auto* hero = Div(cx->a)->FlexCol()->W(kFill)->H(height)->Shrink0()->ClipY()->ClipX()
        ->Bg(BackgroundLinear(125, {RgbaHex(0x254557), 0}, {RgbaHex(0x17212f), 1}));
    if (!entry.hero.empty()) {
        // Only keep one full-resolution cover. The small library icons use
        // the application cache and remain available while scrolling.
        if (self->cachedCover != entry.id) {
            if (auto* cache = self->coverCache.Get(cx)) cache->Clear();
            self->cachedCover = entry.id;
        }
        hero->Child(ImageEl(cx->a, Str(entry.hero.c_str()))
            ->WithImageCache(self->coverCache.id)
            ->Absolute()->Inset0()->SizeFull()->ObjectFitMode(ObjectFit::Cover));
    }
    // Fade the image into the control strip so a light cover cannot obscure the title.
    hero->Child(Div(cx->a)->Absolute()->Inset0()->Bg(BackgroundLinear(
        180, {RgbaOpacity(th.background, 0), 0.22f}, {th.background, 1})));
    hero->Child(Div(cx->a)->Absolute()->Inset0()->Bg(BackgroundLinear(
        180, {RgbaOpacity(th.background, 0), 0.55f}, {th.background, 1})));
    const auto name = Str(entry.name.c_str());
    const float titleSize = narrow || len(name) > 36 ? 25.f : 32.f;
    hero->Child(Div(cx->a)->Absolute()->Bottom(0)->Left(inset)->Right(inset)
        ->FlexCol()->Gap(6)
        ->Child(label(cx, name, titleSize, RgbaHex(0xffffff))
            ->Semibold()->Wrap()->LineHeight(1.16f)->MaxH(3 * titleSize * 1.16f))
        ->Child(row(cx, 6)
            ->Child(label(cx, fmt("App ID  %u", entry.id), 13, secondary))
            ->Child(tool(cx, StrL("copy-id"), StrL("复制 App ID"), IconName::Copy,
                         Listen(cx, &MainView::onCopy)))));
    return hero;
}

El* metric(Ctx* cx, Str title, El* value) {
    return Div(cx->a)->FlexCol()->Gap(6)->ItemsStart()
        ->Child(label(cx, title, 12, ThemeNow(cx->app).mutedFg))->Child(value);
}

Str sessionTime(const Session* state) {
    if (!state || state->phase != Phase::running) return StrL("00:00:00");
    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - state->since).count();
    return fmt("%02d:%02d:%02d", elapsed / 3600, elapsed / 60 % 60, elapsed % 60);
}

El* controls(Ctx* cx, const Session* state, bool narrow) {
    const auto& th = ThemeNow(cx->app);
    const bool stopping = state && state->phase == Phase::stopping;
    const bool running = state && state->phase == Phase::running;
    Str status = !state ? StrL("未运行") : running ? StrL("运行中")
                      : stopping ? StrL("停止中") : StrL("启动中");
    auto* button = component::Button::New(cx, StrL("toggle-session"))
        ->Label(!state ? StrL("开始模拟") : stopping ? StrL("正在停止") : StrL("停止模拟"))
        ->Icon(!state ? IconName::Play : IconName::Square)
        ->WithSize(UiSize::Large)->Rounded(9)->Disabled(stopping)
        ->OnClick(Listen(cx, &MainView::onToggle));
    if (state) button->Danger();
    else button->Primary();
    const auto color = !state ? th.mutedFg : running ? positive : warning;
    auto* strip = row(cx)->JustifyBetween()->W(kFill)->Shrink0()
        ->Child(button->IntoEl()->W(narrow ? 124.f : 150.f)->H(46)->Cursor(CursorKind::Pointer))
        ->Child(separator(cx, 36))
        ->Child(metric(cx, StrL("模拟状态"), row(cx, 7)
            ->Child(dot(cx, color))->Child(label(cx, status, 15, state ? color : th.foreground))))
        ->Child(metric(cx, StrL("本次时长"), label(cx, sessionTime(state), 16, th.foreground)->Mono()));
    if (!narrow) {
        strip->Child(metric(cx, StrL("进程 ID"),
            label(cx, state ? fmt("%u", state->pid) : StrL("—"), 15, secondary)->Mono())->MinW(70));
    }
    return strip;
}

El* logPanel(Ctx* cx, MainView* self) {
    const auto& th = ThemeNow(cx->app);
    auto* header = row(cx, 10)->W(kFill)->H(52)->Shrink0()->PadL(20)->PadR(12)
        ->BorderB(1, th.border)
        ->Child(IconEl(cx->a, IconName::SquareTerminal, 18)->Fg(th.mutedFg))
        ->Child(label(cx, StrL("运行日志"), 15, th.foreground)->Semibold())
        ->Child(component::Button::New(cx, StrL("clear-log"))->Ghost()
            ->Label(StrL("清空"))->WithSize(UiSize::Small)->Disabled(self->log.empty())
            ->OnClick(Listen(cx, &MainView::onClearLog))->IntoEl()->MlAuto()->Fg(th.mutedFg));
    auto* body = scrollArea(cx, self, true)->PadX(20)->PadY(10);
    if (self->log.empty()) {
        body->ItemsCenter()->JustifyCenter()->Child(label(cx, StrL("暂无日志"), 13, th.mutedFg));
    }
    for (const auto& line : self->log) {
        IconName icon = IconName::Info;
        Rgba tint = RgbaHex(0x87b9ee);
        switch (line.level) {
        case Level::success: icon = IconName::CircleCheck; tint = positive; break;
        case Level::warning: icon = IconName::TriangleAlert; tint = warning; break;
        case Level::error: icon = IconName::CircleAlert; tint = negative; break;
        case Level::info: break;
        }
        body->Child(row(cx, 12)->W(kFill)->Shrink0()->PadY(8)
            ->Child(label(cx, Str(line.time.c_str()), 12, th.mutedFg)->Mono()->Shrink0())
            ->Child(IconEl(cx->a, icon, 15)->Fg(tint))
            ->Child(label(cx, Str(line.text.c_str()), 13, line.level == Level::error ? tint : secondary)
                ->MinW(0)->Flex1()->Wrap()));
    }
    return Div(cx->a)->FlexCol()->W(kFill)->MinH(0)->Flex1()->Radius(12)
        ->Border(1, th.border)->Bg(sidebar)->Child(header)->Child(body);
}

El* emptySelection(Ctx* cx, MainView* self) {
    const auto& th = ThemeNow(cx->app);
    const auto hint = len(InputValue(&self->search)) ? StrL("试试其他游戏名或 App ID") :
        self->activeOnly ? StrL("从全部游戏中选择一款游戏开始模拟") :
                           StrL("请在 Steam 中安装游戏或创建桌面快捷方式，然后刷新游戏库");
    return Div(cx->a)->FlexCol()->W(kFill)->Flex1()->JustifyCenter()->ItemsCenter()->Gap(16)
        ->Child(IconEl(cx->a, IconName::Inbox, 36)->Fg(th.mutedFg))
        ->Child(label(cx, hint, 15, secondary)->TextCenter()->Wrap());
}

} // namespace

void TrayView::onScroll(TrayView* self, Ctx* cx, const ScrollEvent* event) {
    self->scroll = event->offsetY;
    Notify(cx);
}

El* TrayView::Render(TrayView* self, Ctx* cx) {
    const auto& th = ThemeNow(cx->app);
    const int count = static_cast<int>(self->games.size());
    auto* top = row(cx)->W(kFill)->H(header)->Shrink0()->PadX(16)
        ->JustifyBetween()->BorderB(1, th.border)->Child(brand(cx));
    const float listHeight = WindowSize(cx->win).dipH - header - 8;
    const float overflow = std::max(0.f, count * rowHeight - listHeight);
    if (count) {
        auto* status = row(cx, 7)->Child(dot(cx, positive))
            ->Child(label(cx, fmt("正在模拟 %d 款", count), 12, positive)->Medium());
        if (overflow > 1)
            status->Child(IconEl(cx->a, IconName::ChevronsUpDown, 14)->Fg(th.mutedFg));
        top->Child(status);
    }
    self->scroll = std::min(self->scroll, overflow);
    auto* list = Div(cx->a)->FlexCol()->W(kFill)->Flex1()->MinH(0)->MarginY(4)->ClipY()
        ->ScrollId(HashClickId(StrL("tray-games")))->ScrollY(self->scroll)
        ->OnScroll(Listen(cx, &TrayView::onScroll));
    if (!count) {
        list->ItemsCenter()->JustifyCenter()
            ->Child(label(cx, StrL("暂无正在模拟的游戏"), 13, th.mutedFg));
    }
    for (const auto& [game, session] : self->games) {
        auto* meta = row(cx, 8)->W(kFill)->JustifyBetween()
            ->Child(label(cx, fmt("App ID %u  ·  PID %u", game.id, session.pid), 12, th.mutedFg))
            ->Child(label(cx, sessionTime(&session), 13, positive)->Mono()->Shrink0());
        auto* info = Div(cx->a)->FlexCol()->Flex1()->MinW(0)->Gap(4)
            ->Child(label(cx, Str(game.name.c_str()), 14, th.foreground)->W(kFill)->Truncate()->Medium())
            ->Child(meta);
        list->Child(row(cx, 12)->W(kFill)->H(rowHeight)->Shrink0()->PadX(16)
            ->Child(gameIcon(cx, game))->Child(info));
    }
    const Str chinese = StrL("Microsoft YaHei UI");
    return Div(cx->a)->FlexCol()->SizeFull()->FontFallbacks(&chinese, 1)
        ->Bg(sidebar)->Border(1, RgbaHex(0x394657))->Radius(12)
        ->Child(top)->Child(list);
}

El* MainView::Render(MainView* self, Ctx* cx) {
    const auto& th = ThemeNow(cx->app);
    const auto win = WindowSize(cx->win);
    const float width = std::clamp(win.dipW * .29f, 260.f, 360.f);
    const bool narrow = win.dipW - width < 620;
    const float inset = narrow ? 20.f : 32.f;
    const float gap = win.dipH < 640 ? 18.f : 28.f;
    auto* detail = Div(cx->a)->FlexCol()->MinW(0)->Flex1()->H(kFill);
    auto* content = Div(cx->a)->FlexCol()->MinH(0)->Flex1()->W(kFill)
        ->PadX(inset)->PadB(gap)->PadT(gap)->Gap(gap);
    const Game* entry = self->visible.empty() ? nullptr : self->game(self->selected);
    if (entry) {
        const float height = std::clamp(win.dipH * .45f, 224.f, 440.f);
        detail->Child(banner(cx, self, *entry, height, inset, narrow));
        content->Child(controls(cx, self->sessions.find(entry->id), narrow));
    } else {
        detail->Child(emptySelection(cx, self));
    }
    detail->Child(content->Child(logPanel(cx, self)));
    const Str chinese = StrL("Microsoft YaHei UI");
    return Div(cx->a)->FlexCol()->SizeFull()->Bg(th.background)->Fg(th.foreground)
        ->FontFallbacks(&chinese, 1)
        ->Child(titleBar(cx, self->steamOpen))
        ->Child(Div(cx->a)->FlexRow()->W(kFill)->Flex1()->MinH(0)
            ->Child(libraryPane(cx, self, width))->Child(detail));
}

} // namespace simulation
