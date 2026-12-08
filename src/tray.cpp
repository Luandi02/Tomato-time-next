#include "tray.hpp"

#include <shellapi.h>
#include <strsafe.h>

namespace {
// The shell keeps its own copy of the icon. No shell DLL reference is needed while the clock waits.
struct Shell {
    HMODULE module = LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    using NotifyIcon = decltype(&Shell_NotifyIconW);
    NotifyIcon send = module ? reinterpret_cast<NotifyIcon>(GetProcAddress(module, "Shell_NotifyIconW")) : nullptr;

    ~Shell() { if (module) FreeLibrary(module); }
};

NOTIFYICONDATAW IconData(HWND host) {
    NOTIFYICONDATAW data{};
    data.cbSize = sizeof(data);
    data.hWnd = host;
    data.uID = Tray::id;
    return data;
}
} // namespace

bool Tray::Add(HWND host) {
    if (added) return true;
    Shell shell;
    if (!shell.send) return false;
    auto data = IconData(host);
    data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    data.uCallbackMessage = callback;
    data.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON,
                                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (!data.hIcon) return false;
    StringCchCopyW(data.szTip, ARRAYSIZE(data.szTip), L"番茄钟");
    added = shell.send(NIM_ADD, &data) || shell.send(NIM_MODIFY, &data);
    DestroyIcon(data.hIcon);
    data.hIcon = nullptr;
    if (added) {
        data.uVersion = NOTIFYICON_VERSION_4;
        version4 = shell.send(NIM_SETVERSION, &data) != FALSE;
    }
    return added;
}

bool Tray::Notify(HWND host) const {
    Shell shell;
    auto data = IconData(host);
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    StringCchCopyW(data.szInfoTitle, ARRAYSIZE(data.szInfoTitle), L"番茄钟");
    StringCchCopyW(data.szInfo, ARRAYSIZE(data.szInfo), L"专注时间已到，休息一下吧。");
    return shell.send && shell.send(NIM_MODIFY, &data);
}

void Tray::Remove(HWND host) {
    if (added) {
        Shell shell;
        auto data = IconData(host);
        if (shell.send) shell.send(NIM_DELETE, &data);
        added = false;
    }
}

TrayCommand Tray::Menu(HWND host, POINT point, const Clock& clock, bool lightweight) const {
    HMENU menu = CreatePopupMenu();
    if (!menu) return TrayCommand::None;
    wchar_t time[7], status[40];
    FormatTime(time, clock.Seconds(clock.ElapsedMs(GetTickCount64())));
    const wchar_t* state = L"待开始";
    if (clock.mode == Mode::Running) state = clock.countUp ? L"已计时" : L"剩余";
    if (clock.mode == Mode::Paused) state = L"已暂停";
    if (clock.mode == Mode::Done) state = L"已完成";
    StringCchCopyW(status, ARRAYSIZE(status), state);
    StringCchCatW(status, ARRAYSIZE(status), L"    ");
    StringCchCatW(status, ARRAYSIZE(status), time);
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, status);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    auto item = [&](TrayCommand cmd, const wchar_t* label) {
        AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(cmd), label);
    };
    if (clock.mode == Mode::Running) item(TrayCommand::Pause, L"暂停计时");
    else if (clock.mode == Mode::Paused) item(TrayCommand::Resume, L"继续计时");
    else item(TrayCommand::Start, L"开始计时");
    if (clock.Active()) item(TrayCommand::Reset, L"重置计时");
    item(TrayCommand::Open, lightweight ? L"关闭轻量化并打开窗口" : L"打开窗口");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    item(TrayCommand::Exit, L"退出番茄钟");
    SetForegroundWindow(host);
    const auto command = static_cast<TrayCommand>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY |
             TPM_RIGHTBUTTON | TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_WORKAREA, point.x, point.y, host, nullptr));
    DestroyMenu(menu);
    PostMessageW(host, WM_NULL, 0, 0);
    if (command == TrayCommand::None) {
        Shell shell;
        auto data = IconData(host);
        if (shell.send) shell.send(NIM_SETFOCUS, &data);
    }
    return command;
}
