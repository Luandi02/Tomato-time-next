#pragma once

#include <windows.h>
#include "clock.hpp"

enum class TrayCommand { None, Open = 1, Start, Pause, Resume, Reset, Exit };

struct Tray {
    static constexpr UINT callback = WM_APP + 1;
    static constexpr UINT id = 1;
    bool added = false;
    bool version4 = false;

    bool Add(HWND host);
    bool Notify(HWND host) const;
    void Remove(HWND host);
    TrayCommand Menu(HWND host, POINT point, const Clock& clock, bool lightweight) const;
};
