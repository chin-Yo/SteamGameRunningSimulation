#include "tray.h"

#include <gpui/platform.h>

#include <commctrl.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>

using namespace gpui;

namespace simulation {
namespace {

constexpr UINT trayMessage = WM_APP + 31;
constexpr UINT minimizeMessage = WM_APP + 32;
constexpr UINT iconId = 1;
const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

NOTIFYICONDATAW iconData(HWND owner) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = owner;
    data.uID = iconId;
    return data;
}

ScreenBounds popupBounds(RECT anchor, int rows) {
    const auto monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    const auto area = info.rcWork;
    UINT dpi = 96, vertical = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &vertical);
    const auto px = [dpi](int dip) { return MulDiv(dip, dpi, 96); };
    const int w = std::min<int>(px(390), area.right - area.left);
    const int h = std::min<int>(px(TrayView::header + rows * TrayView::rowHeight + 8),
                                area.bottom - area.top);
    const int gap = px(6);
    int x = (anchor.left + anchor.right - w) / 2;
    int y = anchor.top - gap - h;
    if (y < area.top) y = anchor.bottom + gap;
    if (y + h > area.bottom) {
        x = anchor.left - w - gap >= area.left ? anchor.left - w - gap : anchor.right + gap;
        y = (anchor.top + anchor.bottom - h) / 2;
    }
    return ScreenBoundsShiftInto({x, y, w, h},
        {area.left, area.top, area.right - area.left, area.bottom - area.top}, true);
}

} // namespace

bool TrayIcon::attach(Window* window) {
    owner_ = window;
    hwnd_ = static_cast<HWND>(PlatWindowHandle(window));
    if (!hwnd_ || !SetWindowSubclass(hwnd_, dispatch, iconId, reinterpret_cast<DWORD_PTR>(this)))
        return false;
    AppOnWindowClosed(window->app, [](void* data, Window* closed) {
        auto* tray = static_cast<TrayIcon*>(data);
        if (closed == tray->popup_) tray->popup_ = nullptr;
    }, this);
    return true;
}

bool TrayIcon::add() {
    auto data = iconData(hwnd_);
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
        IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    data.uCallbackMessage = trayMessage;
    wcscpy_s(data.szTip, L"Steam 运行模拟器");
    if (!data.hIcon || !Shell_NotifyIconW(NIM_ADD, &data)) return false;
    // Version 4 uses our GPUI popup instead of the shell's short text tooltip.
    data.uVersion = NOTIFYICON_VERSION_4;
    if (!Shell_NotifyIconW(NIM_SETVERSION, &data)) {
        Shell_NotifyIconW(NIM_DELETE, &data);
        return false;
    }
    installed_ = true;
    return true;
}

void TrayIcon::remove() {
    dismiss();
    if (!installed_) return;
    installed_ = false;
    auto data = iconData(hwnd_);
    Shell_NotifyIconW(NIM_DELETE, &data);
}

void TrayIcon::restore() {
    remove();
    ShowWindow(hwnd_, SW_RESTORE);
    SetForegroundWindow(hwnd_);
    AppInvalidate(owner_);
}

void TrayIcon::menu(POINT cursor) {
    dismiss();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"显示主窗口");
    AppendMenuW(menu, MF_STRING, 2, L"退出模拟器");
    SetMenuDefaultItem(menu, 1, FALSE);
    SetForegroundWindow(hwnd_);
    const auto cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                    cursor.x, cursor.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    if (cmd == 1) restore();
    if (cmd == 2) PostMessageW(hwnd_, WM_CLOSE, 0, 0);
}

void TrayIcon::hover() {
    POINT cursor{};
    if (!GetCursorPos(&cursor) || PtInRect(&anchor_, cursor)) return;
    NOTIFYICONIDENTIFIER icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = hwnd_;
    icon.uID = iconId;
    if (FAILED(Shell_NotifyIconGetRect(&icon, &anchor_)) || !PtInRect(&anchor_, cursor)) {
        // The overflow flyout can report the chevron's bounds instead.
        anchor_ = {cursor.x - 12, cursor.y - 12, cursor.x + 12, cursor.y + 12};
    }
    hoverStart_ = GetTickCount64();
}

void TrayIcon::dismiss() {
    SetRectEmpty(&anchor_);
    if (popup_ && WindowIsVisible(popup_)) WindowSetVisible(popup_, false, false);
}

void TrayIcon::show(const Library& library, const Sessions& sessions) {
    if (!view_.IsValid()) view_ = EntityNew<TrayView>(owner_->app);
    auto* view = view_.Get(owner_->app);
    view->games = sessions.runningGames(library);
    const int count = static_cast<int>(view->games.size());
    const auto bounds = popupBounds(anchor_, std::clamp(count, 1, TrayView::maxRows));
    if (!popup_) {
        WinOpts opts{};
        opts.kind = WindowKind::PopUp;
        opts.resizable = opts.activatable = opts.focus = opts.show = false;
        opts.frameless = opts.transparent = true;
        opts.bounds = bounds;
        popup_ = WindowOpenView(owner_->app, StrL("模拟概览"), 0, 0, view_.id, opts);
        if (!popup_) {
            dismiss();
            return;
        }
    }
    if (WindowFrameBounds(popup_) != bounds) WindowSetFrameBounds(popup_, bounds);
    if (!WindowIsVisible(popup_)) {
        view->scroll = 0;
        WindowSetVisible(popup_, true, false);
    }
    AppInvalidate(popup_);
}

void TrayIcon::tick(const Library& library, const Sessions& sessions, bool changed) {
    if (IsRectEmpty(&anchor_)) return;
    POINT cursor{};
    const bool open = popup_ && WindowIsVisible(popup_);
    RECT card{};
    if (open) {
        GetWindowRect(static_cast<HWND>(PlatWindowHandle(popup_)), &card);
        // Let the pointer cross the gap to scroll without dismissing the card.
        const int margin = static_cast<int>(8 * WindowScaleFactor(popup_));
        InflateRect(&card, margin, margin);
    }
    if (!GetCursorPos(&cursor) || (!PtInRect(&anchor_, cursor) && !PtInRect(&card, cursor))) {
        dismiss();
    } else if (open ? changed : GetTickCount64() - hoverStart_ >= 200) {
        show(library, sessions);
    }
}

LRESULT CALLBACK TrayIcon::dispatch(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                    UINT_PTR id, DWORD_PTR data) {
    auto* self = reinterpret_cast<TrayIcon*>(data);
    if (msg == WM_SIZE) {
        // Finish the native minimize before hiding, preserving the restore placement.
        if (wp == SIZE_MINIMIZED) PostMessageW(hwnd, minimizeMessage, 0, 0);
        else if ((wp == SIZE_RESTORED || wp == SIZE_MAXIMIZED) &&
                 self->installed_ && IsWindowVisible(hwnd)) self->remove();
    } else if (msg == minimizeMessage) {
        if (IsIconic(hwnd) && !self->installed_ && self->add()) ShowWindow(hwnd, SW_HIDE);
        return 0;
    } else if (msg == trayMessage && self->installed_ && HIWORD(lp) == iconId) {
        switch (LOWORD(lp)) {
        case WM_MOUSEMOVE:
        case NIN_POPUPOPEN: self->hover(); break;
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case WM_LBUTTONUP: self->restore(); break;
        case WM_CONTEXTMENU: self->menu({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)}); break;
        }
        return 0;
    } else if (msg == taskbarCreated && self->installed_) {
        self->remove();
        if (!self->add()) self->restore();
    } else if (msg == WM_DESTROY) {
        self->remove();
        if (self->popup_) AppQuit(self->popup_);
        RemoveWindowSubclass(hwnd, dispatch, id);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace simulation
