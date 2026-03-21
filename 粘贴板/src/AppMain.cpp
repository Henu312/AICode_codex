#include "AppMain.h"

#include "AppIds.h"

#include <shellapi.h>

#include <filesystem>

bool AppMain::Initialize(HINSTANCE hInstance) {
    hInstance_ = hInstance;

    hMutex_ = CreateMutexW(nullptr, FALSE, kAppMutexName);
    if (hMutex_ == nullptr) {
        return false;
    }
    if (!CheckSingleInstance()) {
        return false;
    }

    if (!CreateMessageWindow()) {
        return false;
    }

    config_.Load(BuildConfigPath());
    if (!storage_.Initialize(BuildDatabasePath())) {
        ShowInfo(L"存储错误", L"SQLite 初始化失败，程序将以降级模式运行。");
    }
    clipboardListener_.SetImageCacheDirectory(BuildImageCachePath());
    dbWriteQueue_.Start(&storage_);
    clipboardListener_.SetOnItemCaptured([this](const ClipItem& item) {
        dbWriteQueue_.Enqueue(item);
    });
    listenerRunning_ = clipboardListener_.Start(hMsgWnd_);

    if (!RegisterHotKeyFromConfig()) {
        ShowInfo(L"快捷键错误", L"默认快捷键注册失败，程序将继续运行。");
    }

    HICON appIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!trayModule_.Create(hMsgWnd_, appIcon)) {
        return false;
    }
    if (!historyPanel_.Create(hInstance_, hMsgWnd_, &storage_)) {
        ShowInfo(L"界面错误", L"历史面板创建失败，程序将继续运行。");
    } else {
        historyPanel_.SetTheme(config_.theme);
        historyPanel_.SetBeforeCopyAction([this]() {
            clipboardListener_.SetIgnoreNextChange(true);
        });
    }
    if (!settingsWindow_.Create(hInstance_, hMsgWnd_, BuildDatabasePath())) {
        ShowInfo(L"界面错误", L"设置窗口创建失败，程序将继续运行。");
    } else {
        settingsWindow_.SetTheme(config_.theme);
        settingsWindow_.SetOnSave([this](const SettingsData& data, std::wstring* error) {
            return ApplySettings(data, error);
        });
        settingsWindow_.SetOnClearHistory([this]() {
            storage_.ClearAll();
            historyPanel_.RefreshList();
        });
    }

    return true;
}

int AppMain::Run() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            const HWND panelWnd = historyPanel_.GetWindowHandle();
            if (panelWnd != nullptr &&
                (msg.hwnd == panelWnd || IsChild(panelWnd, msg.hwnd))) {
                historyPanel_.Hide();
                continue;
            }
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void AppMain::Shutdown() {
    if (hotKeyRegistered_ && hMsgWnd_ != nullptr) {
        UnregisterHotKey(hMsgWnd_, kHotKeyIdShowPanel);
        hotKeyRegistered_ = false;
    }

    if (listenerRunning_) {
        clipboardListener_.Stop();
        listenerRunning_ = false;
    }
    settingsWindow_.Hide();
    historyPanel_.Hide();
    dbWriteQueue_.Stop();
    trayModule_.Destroy();
    storage_.Close();
    settingsWindow_.Destroy();

    if (hMsgWnd_ != nullptr) {
        DestroyWindow(hMsgWnd_);
        hMsgWnd_ = nullptr;
    }

    if (hMutex_ != nullptr) {
        ReleaseMutex(hMutex_);
        CloseHandle(hMutex_);
        hMutex_ = nullptr;
    }
}

LRESULT CALLBACK AppMain::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppMain* app =
        reinterpret_cast<AppMain*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(
            hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }

    if (app == nullptr) {
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }

    switch (msg) {
    case WM_CLIPBOARDUPDATE:
        app->clipboardListener_.OnClipboardUpdate();
        return 0;
    case WM_COMMAND:
        app->HandleCommand(LOWORD(wParam));
        return 0;
    case WM_HOTKEY:
        if (wParam == kHotKeyIdShowPanel) {
            if (app->historyPanel_.IsVisible()) {
                app->historyPanel_.Hide();
            } else {
                app->historyPanel_.Show();
            }
        }
        return 0;
    case kWMTrayIcon:
        app->trayModule_.OnTrayMessage(wParam, lParam);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
}

bool AppMain::CheckSingleInstance() const {
    if (GetLastError() != ERROR_ALREADY_EXISTS) {
        return true;
    }

    HWND existing = FindWindowW(kMessageWindowClassName, nullptr);
    if (existing != nullptr) {
        ShowWindow(existing, SW_SHOW);
        SetForegroundWindow(existing);
    }
    return false;
}

bool AppMain::CreateMessageWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = AppMain::WndProc;
    wc.hInstance = hInstance_;
    wc.lpszClassName = kMessageWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);

    if (RegisterClassExW(&wc) == 0) {
        const DWORD error = GetLastError();
        if (error != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
    }

    hMsgWnd_ = CreateWindowExW(
        0,
        kMessageWindowClassName,
        L"ClipboardHistoryTool.HiddenWindow",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        nullptr,
        nullptr,
        hInstance_,
        this);
    if (hMsgWnd_ == nullptr) {
        return false;
    }

    ShowWindow(hMsgWnd_, SW_HIDE);
    return true;
}

bool AppMain::RegisterHotKeyFromConfig() {
    if (hMsgWnd_ == nullptr) {
        return false;
    }
    hotKeyRegistered_ = RegisterHotKey(
        hMsgWnd_, kHotKeyIdShowPanel, config_.hotKeyModifiers, config_.hotKeyVk) == TRUE;
    return hotKeyRegistered_;
}

void AppMain::HandleCommand(UINT cmdId) {
    switch (cmdId) {
    case kCmdOpenHistory:
        if (historyPanel_.IsVisible()) {
            historyPanel_.Hide();
        } else {
            historyPanel_.Show();
        }
        break;
    case kCmdPauseListener:
        if (listenerRunning_) {
            clipboardListener_.Stop();
            listenerRunning_ = false;
            ShowInfo(L"监听状态", L"已暂停剪贴板监听。");
        } else {
            listenerRunning_ = clipboardListener_.Start(hMsgWnd_);
            ShowInfo(
                L"监听状态", listenerRunning_ ? L"已恢复剪贴板监听。" : L"恢复监听失败。");
        }
        break;
    case kCmdClearHistory:
        storage_.ClearAll();
        historyPanel_.RefreshList();
        break;
    case kCmdOpenSettings:
        settingsWindow_.Show(config_);
        break;
    case kCmdExitApp:
        PostMessageW(hMsgWnd_, WM_CLOSE, 0, 0);
        break;
    default:
        break;
    }
}

bool AppMain::ApplySettings(const SettingsData& data, std::wstring* outError) {
    const ConfigModule oldConfig = config_;

    const bool hotkeyChanged =
        (data.hotKeyModifiers != config_.hotKeyModifiers || data.hotKeyVk != config_.hotKeyVk);

    if (hotkeyChanged && hotKeyRegistered_ && hMsgWnd_ != nullptr) {
        UnregisterHotKey(hMsgWnd_, kHotKeyIdShowPanel);
        hotKeyRegistered_ = false;
    }

    if (hotkeyChanged) {
        if (RegisterHotKey(hMsgWnd_, kHotKeyIdShowPanel, data.hotKeyModifiers, data.hotKeyVk) != TRUE) {
            RegisterHotKey(hMsgWnd_, kHotKeyIdShowPanel, oldConfig.hotKeyModifiers, oldConfig.hotKeyVk);
            hotKeyRegistered_ = true;
            if (outError) {
                *outError = L"新快捷键注册失败，已回退到旧快捷键。";
            }
            return false;
        }
        hotKeyRegistered_ = true;
    }

    config_.autoStart = data.autoStart;
    config_.maxHistoryCount = data.maxHistoryCount;
    config_.theme = data.theme;
    config_.hotKeyModifiers = data.hotKeyModifiers;
    config_.hotKeyVk = data.hotKeyVk;

    if (data.autoStart != oldConfig.autoStart) {
        if (!config_.SetAutoStart(config_.autoStart)) {
            config_ = oldConfig;
            if (hotkeyChanged) {
                UnregisterHotKey(hMsgWnd_, kHotKeyIdShowPanel);
                RegisterHotKey(hMsgWnd_, kHotKeyIdShowPanel, oldConfig.hotKeyModifiers, oldConfig.hotKeyVk);
                hotKeyRegistered_ = true;
            }
            if (outError) {
                *outError = L"开机启动设置写入失败。";
            }
            return false;
        }
    }

    storage_.TrimToMaxCount(config_.maxHistoryCount);
    historyPanel_.SetTheme(config_.theme);
    settingsWindow_.SetTheme(config_.theme);
    historyPanel_.RefreshList();

    if (!config_.Save()) {
        if (outError) {
            *outError = L"配置文件保存失败。";
        }
        return false;
    }
    return true;
}

void AppMain::ShowInfo(const wchar_t* title, const wchar_t* message) const {
    MessageBoxW(hMsgWnd_, message, title, MB_OK | MB_ICONINFORMATION);
}

std::wstring AppMain::BuildConfigPath() const {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::filesystem::path p(exePath);
    return (p.parent_path() / L"config.ini").wstring();
}

std::wstring AppMain::BuildDatabasePath() const {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::filesystem::path p(exePath);
    return (p.parent_path() / L"data" / L"clipboard.db").wstring();
}

std::wstring AppMain::BuildImageCachePath() const {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::filesystem::path p(exePath);
    return (p.parent_path() / L"data" / L"images").wstring();
}
