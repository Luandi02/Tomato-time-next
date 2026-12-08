#include "view.hpp"
#include "tray.hpp"

#include <windowsx.h>
#include <shellapi.h>
#include <imm.h>

namespace {
constexpr wchar_t kWindowClass[] = L"TomatoClockWindow";
constexpr wchar_t kHostClass[] = L"TomatoClockTrayHost";
constexpr wchar_t kSettingsKey[] = L"Software\\TomatoClock";
constexpr UINT_PTR kClockTimer = 1, kShellRetry = 2;
constexpr UINT kReleaseIdleMemory = WM_APP + 2;
constexpr DWORD kCountUp = 1, kNotify = 2, kLightweight = 4;

LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK HostProc(HWND, UINT, WPARAM, LPARAM);

struct App {
    HINSTANCE instance{};
    HWND host{}, window{};
    Clock clock;
    View view;
    Tray tray;
    bool notifications = false, lightweight = false;
    bool wantTray = false, pendingNotice = false, menuOpen = false;
    UINT taskbarCreated = 0;
    unsigned shellRetries = 0;
    std::uint64_t wakeAt = 0;

    void LoadSettings() {
        DWORD value = 0, size = sizeof(value);
        if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, L"Minutes", RRF_RT_REG_DWORD, nullptr, &value, &size)
                == ERROR_SUCCESS && value >= 1 && value <= 180) {
            clock.minutes = static_cast<int>(value);
        }
        size = sizeof(value);
        if (RegGetValueW(HKEY_CURRENT_USER, kSettingsKey, L"Options", RRF_RT_REG_DWORD, nullptr, &value, &size)
                == ERROR_SUCCESS) {
            clock.countUp = (value & kCountUp) != 0;
            lightweight = (value & kLightweight) != 0;
            notifications = lightweight || (value & kNotify) != 0;
        }
    }

    void SaveOptions() const {
        const DWORD value = (clock.countUp ? kCountUp : 0) | (notifications ? kNotify : 0) | (lightweight ? kLightweight : 0);
        RegSetKeyValueW(HKEY_CURRENT_USER, kSettingsKey, L"Options", REG_DWORD, &value, sizeof(value));
    }

    void Redraw() const {
        if (window && IsWindowVisible(window) && !IsIconic(window)) InvalidateRect(window, nullptr, FALSE);
    }

    bool OpenWindow(int show = SW_SHOWNORMAL) {
        if (!window) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = WindowProc;
            wc.hInstance = instance;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(101));
            wc.lpszClassName = kWindowClass;
            if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
            const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
            if (!CreateWindowExW(0, kWindowClass, L"番茄钟", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                 420, 320, nullptr, nullptr, instance, nullptr)) return false;
            view.Fit(window);
        }
        ShowWindow(window, IsIconic(window) ? SW_RESTORE : show);
        UpdateWindow(window);
        return true;
    }

    void Restore() {
        if (!OpenWindow()) {
            MessageBoxW(nullptr, L"无法打开番茄钟窗口。", L"番茄钟", MB_OK | MB_ICONERROR);
            return;
        }
        if (lightweight) {
            lightweight = false;
            SaveOptions();
        }
        SetForegroundWindow(window);
        SyncTimer();
    }

    void Hide(bool enterLightweight) {
        if (!tray.Add(host)) {
            MessageBoxW(window, L"Windows 通知区域暂不可用，请稍后重试。", L"番茄钟", MB_OK | MB_ICONINFORMATION);
            return;
        }
        wantTray = true;
        if (enterLightweight) {
            lightweight = notifications = true;
            SaveOptions();
            view.SetScreen(Screen::Clock);
            DestroyWindow(window);
            UnregisterClassW(kWindowClass, instance);
            PostMessageW(host, kReleaseIdleMemory, 0, 0);
        } else {
            ShowWindow(window, SW_HIDE);
        }
        SyncTimer();
    }

    // Shell recovery only schedules retries after a failed registration or notification.
    void ServiceTray() {
        if (!wantTray) return;
        if (tray.Add(host) && (!pendingNotice || tray.Notify(host))) {
            pendingNotice = false;
            if (shellRetries) KillTimer(host, kShellRetry);
            shellRetries = 0;
            return;
        }
        if (shellRetries < 5) {
            ++shellRetries;
            SetTimer(host, kShellRetry, 1500, nullptr);
        } else {
            KillTimer(host, kShellRetry);
            shellRetries = 0;
            if (!tray.added && (!window || !IsWindowVisible(window))) Restore();
        }
    }

    bool SyncTimer(std::uint64_t now = GetTickCount64()) {
        const bool finished = clock.FinishIfDue(now);
        const bool showingDigits = window && view.screen == Screen::Clock && IsWindowVisible(window) && !IsIconic(window);
        const auto elapsed = clock.ElapsedMs(now);
        const unsigned delay = clock.NextWakeMs(elapsed, showingDigits);
        const auto target = delay ? now + delay : 0;
        if (target != wakeAt) {
            if (delay) {
                wakeAt = SetTimer(host, kClockTimer, delay, nullptr) ? target : 0;
            } else {
                KillTimer(host, kClockTimer);
                wakeAt = 0;
            }
        }
        if (finished) Redraw();
        if (showingDigits && view.shownSecond != clock.Seconds(elapsed)) {
            view.shownSecond = clock.Seconds(elapsed);
            const RECT digits = view.Digits();
            InvalidateRect(window, &digits, FALSE);
        }
        if (finished && notifications) {
            pendingNotice = wantTray = true;
            ServiceTray();
        }
        return finished;
    }

    void Activate(Action action) {
        const auto now = GetTickCount64();
        const bool finished = SyncTimer(now);
        switch (action) {
        case Action::Primary:
            if (finished) return;
            if (clock.mode == Mode::Running) clock.Pause(now);
            else clock.Start(now);
            break;
        case Action::Secondary:
            if (finished) return;
            if (clock.Active()) clock.Reset();
            else view.SetScreen(Screen::Settings);
            break;
        case Action::Settings: view.SetScreen(Screen::Settings); break;
        case Action::Back: view.SetScreen(Screen::Clock); break;
        case Action::Minus:
        case Action::Plus: {
            if (clock.Active()) return;
            clock.minutes = std::clamp(clock.minutes + (action == Action::Plus ? 1 : -1), 1, 180);
            clock.Reset();
            const DWORD value = static_cast<DWORD>(clock.minutes);
            RegSetKeyValueW(HKEY_CURRENT_USER, kSettingsKey, L"Minutes", REG_DWORD, &value, sizeof(value));
            break;
        }
        case Action::CountDown:
        case Action::CountUp:
            if (clock.Active() || clock.countUp == (action == Action::CountUp)) return;
            clock.countUp = action == Action::CountUp;
            clock.Reset();
            SaveOptions();
            break;
        case Action::Notify:
            if (lightweight) return;
            notifications = !notifications;
            if (!notifications) pendingNotice = false;
            SaveOptions();
            break;
        case Action::Lightweight: Hide(true); return;
        default: return;
        }
        SyncTimer();
        Redraw();
    }

    void TrayMenu(POINT point) {
        if (menuOpen) return;
        menuOpen = true;
        SyncTimer();
        const auto command = tray.Menu(host, point, clock, lightweight);
        menuOpen = false;
        const bool finished = SyncTimer();
        switch (command) {
        case TrayCommand::Pause:
            if (!finished && clock.mode == Mode::Running) Activate(Action::Primary);
            break;
        case TrayCommand::Start:
            if (!clock.Active()) Activate(Action::Primary);
            break;
        case TrayCommand::Resume:
            if (clock.mode == Mode::Paused) Activate(Action::Primary);
            break;
        case TrayCommand::Reset:
            if (clock.Active()) Activate(Action::Secondary);
            break;
        case TrayCommand::Open: Restore(); break;
        case TrayCommand::Exit: DestroyWindow(host); break;
        default: break;
        }
    }
};

App app;

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto& view = app.view;
    switch (message) {
    case WM_NCCREATE:
        app.window = window;
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (IsWindowVisible(window) && !IsIconic(window)) {
            view.Paint(dc, paint.rcPaint, app.clock, app.notifications, app.lightweight);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DPICHANGED:
        view.Fit(window, reinterpret_cast<const RECT*>(lParam));
        app.Redraw();
        return 0;
    case WM_WINDOWPOSCHANGED: {
        const auto result = DefWindowProcW(window, message, wParam, lParam);
        app.SyncTimer();
        return result;
    }
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const Action hit = view.HitTest(point, app.clock);
        if (message == WM_LBUTTONDOWN) {
            if (view.focus != Action::None) { view.focus = Action::None; app.Redraw(); }
            view.pressed = hit;
            if (hit != Action::None) SetCapture(window);
        } else {
            const Action action = hit == view.pressed ? hit : Action::None;
            view.pressed = Action::None;
            if (GetCapture() == window) ReleaseCapture();
            if (action != Action::None) app.Activate(action);
        }
        return 0;
    }
    case WM_CAPTURECHANGED: view.pressed = Action::None; return 0;
    case WM_KEYDOWN:
        if (wParam == VK_TAB) {
            view.NextFocus(app.clock, GetKeyState(VK_SHIFT) < 0);
            app.Redraw();
            return 0;
        }
        if (wParam == VK_ESCAPE && view.screen == Screen::Settings) { app.Activate(Action::Back); return 0; }
        if (wParam == VK_SPACE || wParam == VK_RETURN) {
            if (!(lParam & (1LL << 30)) && view.focus != Action::None) app.Activate(view.focus);
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(window, &point);
            if (view.HitTest(point, app.clock) != Action::None) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_CLOSE: app.Hide(false); return 0;
    case WM_NCDESTROY:
        app.window = nullptr;
        view.ReleaseFonts();
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT CALLBACK HostProc(HWND host, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == app.taskbarCreated && app.taskbarCreated) {
        app.tray.added = false;
        app.ServiceTray();
        return 0;
    }
    switch (message) {
    case kReleaseIdleMemory:
        if (app.lightweight && !app.window) {
            // Release unused heap pages left by window destruction and the shell call.
            HEAP_OPTIMIZE_RESOURCES_INFORMATION info{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
            HeapSetInformation(nullptr, HeapOptimizeResources, &info, sizeof(info));
        }
        return 0;
    case WM_TIMER:
        if (wParam == kClockTimer) {
            KillTimer(host, kClockTimer);
            app.wakeAt = 0;
            app.SyncTimer();
        } else if (wParam == kShellRetry) app.ServiceTray();
        return 0;
    case WM_POWERBROADCAST:
        if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
            KillTimer(host, kClockTimer);
            app.wakeAt = 0;
            app.SyncTimer();
        }
        return TRUE;
    case Tray::callback: {
        const bool v4 = app.tray.version4;
        if ((v4 ? HIWORD(lParam) : wParam) != Tray::id) return 0;
        const UINT event = v4 ? LOWORD(lParam) : static_cast<UINT>(lParam);
        if (event == WM_CONTEXTMENU || (!v4 && event == WM_RBUTTONUP) || (app.lightweight && event == NIN_KEYSELECT)) {
            POINT pt{GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)};
            if (!v4 || (pt.x == -1 && pt.y == -1)) GetCursorPos(&pt);
            app.TrayMenu(pt);
        } else if (!app.lightweight && (event == NIN_SELECT || event == NIN_KEYSELECT ||
                       event == NIN_BALLOONUSERCLICK || (!v4 && event == WM_LBUTTONUP))) {
            app.Restore();
        }
        return 0;
    }
    case WM_CLOSE: DestroyWindow(host); return 0;
    case WM_DESTROY:
        KillTimer(host, kClockTimer);
        KillTimer(host, kShellRetry);
        app.tray.Remove(host);
        if (app.window) DestroyWindow(app.window);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(host, message, wParam, lParam);
}
} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    // All controls are buttons. Avoid creating a text input context on this UI thread.
    ImmDisableIME(0);
    app.instance = instance;
    app.LoadSettings();
    app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW wc{};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClass;
    if (!RegisterClassW(&wc)) return 1;
    // A hidden top-level window receives Explorer and power broadcasts. It has no rendering surface.
    app.host = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP, kHostClass, nullptr, WS_POPUP,
                               0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!app.host) return 1;
    if (app.lightweight) {
        app.wantTray = true;
        app.ServiceTray();
        PostMessageW(app.host, kReleaseIdleMemory, 0, 0);
    } else if (!app.OpenWindow(show)) {
        MessageBoxW(nullptr, L"无法创建窗口。", L"番茄钟", MB_ICONERROR | MB_OK);
        DestroyWindow(app.host);
        return 1;
    }
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
