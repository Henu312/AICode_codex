#pragma once

#include <windows.h>

class TrayModule {
public:
    bool Create(HWND hWnd, HICON hIcon);
    void Destroy();
    void OnTrayMessage(WPARAM wParam, LPARAM lParam) const;

private:
    NOTIFYICONDATAW nid_{};

    void ShowContextMenu(HWND hWnd) const;
};
