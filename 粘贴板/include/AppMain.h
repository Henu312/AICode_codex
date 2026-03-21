#pragma once

#include "ClipboardListener.h"
#include "ConfigModule.h"
#include "DBWriteQueue.h"
#include "HistoryPanel.h"
#include "SettingsWindow.h"
#include "StorageModule.h"
#include "TrayModule.h"

#include <windows.h>

#include <string>

class AppMain {
public:
    bool Initialize(HINSTANCE hInstance);
    int Run();
    void Shutdown();

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    HANDLE hMutex_ = nullptr;
    HWND hMsgWnd_ = nullptr;
    HINSTANCE hInstance_ = nullptr;
    TrayModule trayModule_;
    ConfigModule config_;
    StorageModule storage_;
    DBWriteQueue dbWriteQueue_;
    ClipboardListener clipboardListener_;
    HistoryPanel historyPanel_;
    SettingsWindow settingsWindow_;
    bool listenerRunning_ = false;
    bool hotKeyRegistered_ = false;

    bool CheckSingleInstance() const;
    bool CreateMessageWindow();
    bool RegisterHotKeyFromConfig();
    void HandleCommand(UINT cmdId);
    bool ApplySettings(const SettingsData& data, std::wstring* outError);
    void ShowInfo(const wchar_t* title, const wchar_t* message) const;

    std::wstring BuildConfigPath() const;
    std::wstring BuildDatabasePath() const;
    std::wstring BuildImageCachePath() const;
};
