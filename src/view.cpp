#include "view.hpp"

namespace {
constexpr COLORREF white = RGB(255, 255, 255), ink = RGB(36, 34, 32), muted = RGB(100, 95, 89);
constexpr COLORREF paper = RGB(249, 248, 246), line = RGB(225, 222, 218), soft = RGB(241, 239, 236);
constexpr COLORREF accent = RGB(166, 58, 42), disabled = RGB(157, 152, 146);

HFONT Font(int height, int weight = FW_NORMAL, const wchar_t* family = L"Microsoft YaHei UI") {
    return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, family);
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    SetDCBrushColor(dc, color);
    FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

void Rounded(HDC dc, const RECT& rect, int radius, COLORREF fill, COLORREF border) {
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, fill);
    SetDCPenColor(dc, border);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius * 2, radius * 2);
}

void Text(HDC dc, RECT rect, HFONT font, const wchar_t* text, COLORREF color = ink, UINT align = DT_LEFT) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &rect, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

bool Intersects(const RECT& a, const RECT& b) {
    RECT overlap{};
    return IntersectRect(&overlap, &a, &b) != FALSE;
}
} // namespace

RECT View::Rect(int left, int top, int right, int bottom) const {
    return {Scale(left), Scale(top), Scale(right), Scale(bottom)};
}

void View::ReleaseFonts() {
    for (HFONT font : {digits, title, label, small}) {
        if (font) DeleteObject(font);
    }
    digits = title = label = small = nullptr;
}

void View::EnsureFonts() {
    if (!label) label = Font(Scale(screen == Screen::Clock ? 20 : 15));
    if (screen == Screen::Clock) {
        if (!digits) digits = Font(Scale(72), FW_NORMAL, L"Segoe UI");
    } else {
        if (!title) title = Font(Scale(25), FW_SEMIBOLD);
        if (!small) small = Font(Scale(12));
    }
}

void View::SetScreen(Screen page) {
    if (screen != page) ReleaseFonts();
    screen = page;
    focus = pressed = Action::None;
    shownSecond = -1;
}

void View::Fit(HWND window, const RECT* position) {
    int newDpi = static_cast<int>(GetDpiForWindow(window));
    if (!newDpi) newDpi = 96;
    if (newDpi != dpi) {
        ReleaseFonts();
        dpi = newDpi;
    }
    RECT frame = Rect(0, 0, 420, 320);
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
    AdjustWindowRectExForDpi(&frame, style, FALSE, exStyle, dpi);
    const int width = frame.right - frame.left, height = frame.bottom - frame.top;
    MONITORINFO monitor{sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT work = monitor.rcWork;
    const int x = position ? position->left : work.left + (work.right - work.left - width) / 2;
    const int y = position ? position->top : work.top + (work.bottom - work.top - height) / 2;
    SetWindowPos(window, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

RECT View::Bounds(Action action, const Clock& clock) const {
    if (screen == Screen::Clock) {
        switch (action) {
        case Action::Primary: return Rect(95, 192, 203, 240);
        case Action::Secondary: return Rect(217, 192, 325, 240);
        case Action::Settings: if (clock.Active()) return Rect(339, 12, 401, 46); break;
        default: break;
        }
    } else {
        switch (action) {
        case Action::Back: return Rect(337, 12, 398, 42);
        case Action::Minus: if (!clock.Active() && clock.minutes > 1) return Rect(241, 77, 279, 115); break;
        case Action::Plus: if (!clock.Active() && clock.minutes < 180) return Rect(350, 77, 388, 115); break;
        case Action::CountDown: if (!clock.Active()) return Rect(248, 120, 316, 152); break;
        case Action::CountUp: if (!clock.Active()) return Rect(316, 120, 384, 152); break;
        case Action::Notify: return Rect(22, 192, 398, 241);
        case Action::Lightweight: return Rect(22, 242, 398, 293);
        default: break;
        }
    }
    return {};
}

Action View::HitTest(POINT point, const Clock& clock) const {
    for (int index = 1; index < static_cast<int>(Action::End); ++index) {
        const auto action = static_cast<Action>(index);
        const RECT rect = Bounds(action, clock);
        if (PtInRect(&rect, point)) return action;
    }
    return Action::None;
}

void View::NextFocus(const Clock& clock, bool reverse) {
    const int count = static_cast<int>(Action::End);
    int index = static_cast<int>(focus);
    do {
        index = (index + (reverse ? count - 1 : 1)) % count;
        const RECT rect = Bounds(static_cast<Action>(index), clock);
        if (!IsRectEmpty(&rect)) break;
    } while (index != static_cast<int>(focus));
    focus = static_cast<Action>(index);
}

void View::PaintSettings(HDC dc, const Clock& clock, bool notifications, bool lightweight) const {
    Text(dc, Rect(22, 6, 260, 47), title, L"设置");
    const RECT back = Bounds(Action::Back, clock);
    Rounded(dc, back, Scale(8), white, line);
    Text(dc, back, label, L"返回", ink, DT_CENTER);
    Text(dc, Rect(24, 50, 395, 74), small, clock.Active() ? L"计时  ·  重置后可调整" : L"计时", muted);
    Rounded(dc, Rect(22, 75, 398, 158), Scale(10), white, line);
    Fill(dc, Rect(37, 116, 383, 117), line);
    Text(dc, Rect(38, 77, 225, 115), label, L"专注时长");
    Text(dc, Rect(38, 117, 225, 156), label, L"计时方向");

    const bool locked = clock.Active();
    const RECT minus = Rect(246, 82, 274, 110), plus = Rect(355, 82, 383, 110);
    Rounded(dc, minus, Scale(7), soft, soft);
    Rounded(dc, plus, Scale(7), soft, soft);
    Text(dc, minus, label, L"−", locked || clock.minutes == 1 ? disabled : ink, DT_CENTER);
    Text(dc, plus, label, L"+", locked || clock.minutes == 180 ? disabled : ink, DT_CENTER);
    wchar_t duration[10];
    wchar_t* unit = WriteMinutes(duration, clock.minutes);
    lstrcpyW(unit, L" 分钟");
    Text(dc, Rect(274, 78, 355, 115), label, duration, locked ? muted : ink, DT_CENTER);

    Rounded(dc, Rect(246, 122, 384, 151), Scale(8), soft, soft);
    const RECT down = Rect(249, 124, 315, 149), up = Rect(316, 124, 382, 149);
    Rounded(dc, clock.countUp ? up : down, Scale(6), white, line);
    Text(dc, down, small, L"倒计时", clock.countUp || locked ? muted : accent, DT_CENTER);
    Text(dc, up, small, L"正计时", !clock.countUp || locked ? muted : accent, DT_CENTER);

    Text(dc, Rect(24, 165, 395, 190), small, L"提醒与运行", muted);
    Rounded(dc, Rect(22, 191, 398, 294), Scale(10), white, line);
    Fill(dc, Rect(37, 241, 383, 242), line);
    auto toggleRow = [&](int top, const wchar_t* name, const wchar_t* hint, bool on) {
        Text(dc, Rect(38, top + 4, 332, top + 27), label, name);
        Text(dc, Rect(38, top + 25, 338, top + 44), small, hint, muted);
        const COLORREF color = on ? accent : RGB(113, 111, 108);
        Rounded(dc, Rect(343, top + 15, 383, top + 37), Scale(11), color, color);
        const int left = on ? 363 : 346;
        Rounded(dc, Rect(left, top + 18, left + 17, top + 34), Scale(8), white, white);
    };
    toggleRow(192, L"系统提示", L"计时结束时显示 Windows 通知", notifications);
    toggleRow(243, L"轻量化模式", L"收起窗口并开启系统提示，右键托盘查看时间", lightweight);
    Text(dc, Rect(24, 296, 396, 318), small, L"番茄钟  1.00.0", muted, DT_RIGHT);
}

void View::Paint(HDC dc, const RECT& dirty, const Clock& clock, bool notifications, bool lightweight) {
    if (IsRectEmpty(&dirty)) return;
    EnsureFonts();
    SetBkMode(dc, TRANSPARENT);
    if (screen == Screen::Settings) {
        Fill(dc, dirty, paper);
        PaintSettings(dc, clock, notifications, lightweight);
    } else {
        const RECT bounds = Digits();
        RECT overlap{};
        const bool onlyDigits = IntersectRect(&overlap, &dirty, &bounds) && EqualRect(&overlap, &dirty);
        if (!onlyDigits) Fill(dc, dirty, white);
        if (Intersects(dirty, bounds)) {
            wchar_t text[7];
            const int length = FormatTime(text, clock.Seconds(clock.ElapsedMs(GetTickCount64())));
            SelectObject(dc, digits);
            SIZE size{};
            GetTextExtentPoint32W(dc, text, length, &size);
            SetTextColor(dc, ink);
            SetBkColor(dc, white);
            ExtTextOutW(dc, (bounds.left + bounds.right - size.cx) / 2, (bounds.top + bounds.bottom - size.cy) / 2,
                        ETO_OPAQUE | ETO_CLIPPED, &bounds, text, length, nullptr);
        }
        if (onlyDigits) return;
        const RECT primary = Bounds(Action::Primary, clock), secondary = Bounds(Action::Secondary, clock);
        const wchar_t* primaryLabel = clock.mode == Mode::Running ? L"暂停" : clock.mode == Mode::Paused ? L"继续" : L"开始";
        Rounded(dc, primary, Scale(24), ink, ink);
        Rounded(dc, secondary, Scale(24), ink, ink);
        Text(dc, primary, label, primaryLabel, white, DT_CENTER);
        Text(dc, secondary, label, clock.Active() ? L"重置" : L"设置", white, DT_CENTER);
        if (clock.Active()) Text(dc, Bounds(Action::Settings, clock), label, L"设置", muted, DT_CENTER);
    }
    if (focus != Action::None) {
        RECT rect = Bounds(focus, clock);
        InflateRect(&rect, -Scale(2), -Scale(2));
        DrawFocusRect(dc, &rect);
    }
}
