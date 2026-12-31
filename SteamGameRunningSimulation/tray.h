#pragma once

#include "sessions.h"

#include <gpui/gpui.h>

namespace simulation {

struct TrayView {
    static constexpr int header = 48;
    static constexpr int rowHeight = 60;
    static constexpr int maxRows = 5;

    std::vector<RunningGame> games;
    float scroll = 0;

    static void onScroll(TrayView*, gpui::Ctx*, const gpui::ScrollEvent*);
    static gpui::El* Render(TrayView*, gpui::Ctx*);
};

class TrayIcon {
public:
    bool attach(gpui::Window* window);
    void tick(const Library& library, const Sessions& sessions, bool changed);

private:
    static LRESULT CALLBACK dispatch(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    bool add();
    void remove();
    void restore();
    void menu(POINT cursor);
    void hover();
    void dismiss();
    void show(const Library& library, const Sessions& sessions);

    gpui::Window* owner_ = nullptr;
    gpui::Window* popup_ = nullptr;
    gpui::Entity<TrayView> view_;
    HWND hwnd_ = nullptr;
    bool installed_ = false;
    RECT anchor_{};
    ULONGLONG hoverStart_ = 0;
};

} // namespace simulation
