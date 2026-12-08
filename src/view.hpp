#pragma once

#include <windows.h>
#include "clock.hpp"

enum class Action { None, Primary, Secondary, Settings, Back, Minus, Plus, CountDown, CountUp, Notify, Lightweight, End };
enum class Screen { Clock, Settings };

class View {
public:
    Screen screen = Screen::Clock;
    Action pressed = Action::None;
    Action focus = Action::None;
    int shownSecond = -1;

    void Fit(HWND window, const RECT* position = nullptr);
    void SetScreen(Screen page);
    void ReleaseFonts();
    void Paint(HDC dc, const RECT& dirty, const Clock& clock, bool notifications, bool lightweight);
    RECT Digits() const { return Rect(16, 72, 404, 177); }
    Action HitTest(POINT point, const Clock& clock) const;
    void NextFocus(const Clock& clock, bool reverse);

private:
    int dpi = 96;
    HFONT digits{}, title{}, label{}, small{};
    int Scale(int dip) const { return MulDiv(dip, dpi, 96); }
    RECT Rect(int left, int top, int right, int bottom) const;
    RECT Bounds(Action action, const Clock& clock) const;
    void PaintSettings(HDC dc, const Clock& clock, bool notifications, bool lightweight) const;
    void EnsureFonts();
};
