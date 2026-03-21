#include "TrayModule.h"

#include "AppIds.h"

#include <shellapi.h>

bool TrayModule::Create(HWND hWnd, HICON hIcon) {
    nid_ = {};
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = hWnd;
    nid_.uID = 1;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = kWMTrayIcon;
    nid_.hIcon = hIcon;
    wcscpy_s(nid_.szTip, L"Clipboard History Tool");
    return Shell_NotifyIconW(NIM_ADD, &nid_) == TRUE;
}

void TrayModule::Destroy() {
    if (nid_.hWnd != nullptr) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        nid_ = {};
    }
}

void TrayModule::OnTrayMessage(WPARAM, LPARAM lParam) const {
    const UINT mouseMsg = static_cast<UINT>(lParam);
    if (mouseMsg == WM_LBUTTONUP) {
        PostMessageW(nid_.hWnd, WM_COMMAND, kCmdOpenHistory, 0);
        return;
    }

    if (mouseMsg == WM_RBUTTONUP || mouseMsg == WM_CONTEXTMENU) {
        ShowContextMenu(nid_.hWnd);
    }
}

void TrayModule::ShowContextMenu(HWND hWnd) const {
    POINT pt{};
    GetCursorPos(&pt);

    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }

    AppendMenuW(menu, MF_STRING, kCmdOpenHistory, L"打开历史面板");
    AppendMenuW(menu, MF_STRING, kCmdPauseListener, L"暂停监听");
    AppendMenuW(menu, MF_STRING, kCmdClearHistory, L"清空历史");
    AppendMenuW(menu, MF_STRING, kCmdOpenSettings, L"打开设置");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExitApp, L"退出程序");

    SetForegroundWindow(hWnd);
    const UINT cmd =
        TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hWnd, nullptr);
    if (cmd != 0) {
        PostMessageW(hWnd, WM_COMMAND, cmd, 0);
    }
    DestroyMenu(menu);
}
