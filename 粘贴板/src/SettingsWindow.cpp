#include "SettingsWindow.h"

#include "ThemeManager.h"

#include <algorithm>
#include <cwctype>
#include <string>

namespace {
constexpr wchar_t kSettingsWindowClassName[] = L"ClipboardHistoryTool.SettingsWindow";

constexpr int kCtrlAutoStart = 7001;
constexpr int kCtrlMaxHistory = 7002;
constexpr int kCtrlTheme = 7003;
constexpr int kCtrlModifier = 7004;
constexpr int kCtrlKey = 7005;
constexpr int kCtrlSave = 7006;
constexpr int kCtrlCancel = 7007;
constexpr int kCtrlClearHistory = 7008;
constexpr int kCtrlDbPath = 7009;
}

bool SettingsWindow::Create(HINSTANCE hInstance, HWND hOwner, const std::wstring& dbPath) {
    hInstance_ = hInstance;
    hOwner_ = hOwner;
    dbPath_ = dbPath;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SettingsWindow::WndProc;
    wc.hInstance = hInstance_;
    wc.lpszClassName = kSettingsWindowClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    hWnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kSettingsWindowClassName,
        L"设置",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        560,
        460,
        hOwner_,
        nullptr,
        hInstance_,
        this);
    return hWnd_ != nullptr;
}

void SettingsWindow::Destroy() {
    if (hWnd_ != nullptr) {
        DestroyWindow(hWnd_);
        hWnd_ = nullptr;
    }
    if (windowBrush_ != nullptr) {
        DeleteObject(windowBrush_);
        windowBrush_ = nullptr;
    }
    if (inputBrush_ != nullptr) {
        DeleteObject(inputBrush_);
        inputBrush_ = nullptr;
    }
}

void SettingsWindow::Show(const ConfigModule& config) {
    if (hWnd_ == nullptr) {
        return;
    }
    theme_ = config.theme;
    RecreateThemeBrushes();
    SyncControlsFromConfig(config);
    ApplyThemeToWindow();
    AnimateWindow(hWnd_, 120, AW_BLEND);
    ShowWindow(hWnd_, SW_SHOWNORMAL);
    SetForegroundWindow(hWnd_);
}

void SettingsWindow::Hide() {
    if (hWnd_ != nullptr) {
        ShowWindow(hWnd_, SW_HIDE);
    }
}

bool SettingsWindow::IsVisible() const {
    return hWnd_ != nullptr && IsWindowVisible(hWnd_) == TRUE;
}

void SettingsWindow::SetTheme(ThemeType theme) {
    theme_ = theme;
    RecreateThemeBrushes();
    ApplyThemeToWindow();
}

void SettingsWindow::SetOnSave(std::function<bool(const SettingsData&, std::wstring*)> onSave) {
    onSave_ = std::move(onSave);
}

void SettingsWindow::SetOnClearHistory(std::function<void()> onClearHistory) {
    onClearHistory_ = std::move(onClearHistory);
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* self =
        reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }

    if (self == nullptr) {
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    self->hWnd_ = hWnd;
    return self->HandleMessage(msg, wParam, lParam);
}

LRESULT SettingsWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateChildren();
        LoadHotKeyChoices();
        RecreateThemeBrushes();
        ApplyThemeToWindow();
        return 0;
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == kCtrlTheme && HIWORD(wParam) == BN_CLICKED) {
            ShowThemeMenu();
            return 0;
        }
        if (id == kCtrlModifier && HIWORD(wParam) == BN_CLICKED) {
            ShowModifierMenu();
            return 0;
        }
        if (id == kCtrlKey && HIWORD(wParam) == BN_CLICKED) {
            ShowKeyMenu();
            return 0;
        }
        if (id == kCtrlSave) {
            SettingsData data;
            std::wstring error;
            if (!CollectSettings(&data, &error)) {
                MessageBoxW(
                    hWnd_,
                    error.c_str(),
                    L"设置错误",
                    MB_OK | MB_ICONWARNING);
                return 0;
            }
            if (onSave_) {
                std::wstring saveError;
                if (!onSave_(data, &saveError)) {
                    if (saveError.empty()) {
                        saveError = L"保存设置失败。";
                    }
                    MessageBoxW(
                        hWnd_,
                        saveError.c_str(),
                        L"保存失败",
                        MB_OK | MB_ICONWARNING);
                    return 0;
                }
            }
            Hide();
            return 0;
        }
        if (id == kCtrlCancel) {
            Hide();
            return 0;
        }
        if (id == kCtrlClearHistory) {
            if (MessageBoxW(
                    hWnd_,
                    L"确认清空全部历史记录吗？",
                    L"清空历史",
                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
                if (onClearHistory_) {
                    onClearHistory_();
                }
            }
            return 0;
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            Hide();
            return 0;
        }
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT: {
        const ThemeColors& c = ThemeManager::GetColors(theme_);
        HDC hdc = reinterpret_cast<HDC>(wParam);
        if (msg == WM_CTLCOLOREDIT) {
            SetBkMode(hdc, OPAQUE);
            SetBkColor(hdc, c.searchBoxBg);
            SetTextColor(hdc, c.primaryText);
            return reinterpret_cast<LRESULT>(
                inputBrush_ != nullptr ? inputBrush_ : GetStockObject(WHITE_BRUSH));
        }
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, c.primaryText);
        SetBkColor(hdc, c.windowBg);
        return reinterpret_cast<LRESULT>(
            windowBrush_ != nullptr ? windowBrush_ : GetStockObject(WHITE_BRUSH));
    }
    case WM_CLOSE:
        Hide();
        return 0;
    case WM_DESTROY:
        if (windowBrush_ != nullptr) {
            DeleteObject(windowBrush_);
            windowBrush_ = nullptr;
        }
        if (inputBrush_ != nullptr) {
            DeleteObject(inputBrush_);
            inputBrush_ = nullptr;
        }
        return 0;
    default:
        return DefWindowProcW(hWnd_, msg, wParam, lParam);
    }
}

void SettingsWindow::CreateChildren() {
    CreateWindowExW(
        0,
        L"STATIC",
        L"通用",
        WS_CHILD | WS_VISIBLE,
        20,
        20,
        80,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hChkAutoStart_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"开机启动",
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        20,
        50,
        120,
        24,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlAutoStart)),
        hInstance_,
        nullptr);

    CreateWindowExW(
        0,
        L"STATIC",
        L"最大历史条数",
        WS_CHILD | WS_VISIBLE,
        20,
        84,
        120,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hEditMaxHistory_ = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        150,
        82,
        120,
        26,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlMaxHistory)),
        hInstance_,
        nullptr);

    CreateWindowExW(
        0,
        L"STATIC",
        L"主题",
        WS_CHILD | WS_VISIBLE,
        20,
        118,
        80,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hCmbTheme_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        150,
        116,
        180,
        28,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlTheme)),
        hInstance_,
        nullptr);

    CreateWindowExW(
        0,
        L"STATIC",
        L"快捷键",
        WS_CHILD | WS_VISIBLE,
        20,
        168,
        80,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hCmbModifier_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        20,
        196,
        150,
        28,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlModifier)),
        hInstance_,
        nullptr);

    hCmbKey_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        180,
        196,
        150,
        28,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlKey)),
        hInstance_,
        nullptr);

    CreateWindowExW(
        0,
        L"STATIC",
        L"数据",
        WS_CHILD | WS_VISIBLE,
        20,
        244,
        80,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hBtnClearHistory_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"清空历史",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        20,
        272,
        120,
        30,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlClearHistory)),
        hInstance_,
        nullptr);

    CreateWindowExW(
        0,
        L"STATIC",
        L"数据库路径",
        WS_CHILD | WS_VISIBLE,
        20,
        312,
        100,
        24,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    hStaticDbPath_ = CreateWindowExW(
        0,
        L"STATIC",
        dbPath_.c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        20,
        338,
        520,
        36,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlDbPath)),
        hInstance_,
        nullptr);

    hBtnSave_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"保存",
        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        330,
        390,
        100,
        32,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlSave)),
        hInstance_,
        nullptr);

    hBtnCancel_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"取消",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        440,
        390,
        100,
        32,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCtrlCancel)),
        hInstance_,
        nullptr);
}

void SettingsWindow::LoadHotKeyChoices() {
    keyChoices_.clear();
    for (UINT vk = 'A'; vk <= 'Z'; ++vk) {
        keyChoices_.push_back(vk);
    }
    for (UINT vk = VK_F1; vk <= VK_F12; ++vk) {
        keyChoices_.push_back(vk);
    }
}

void SettingsWindow::SyncControlsFromConfig(const ConfigModule& config) {
    SendMessageW(
        hChkAutoStart_,
        BM_SETCHECK,
        config.autoStart ? BST_CHECKED : BST_UNCHECKED,
        0);

    SetWindowTextW(hEditMaxHistory_, std::to_wstring(config.maxHistoryCount).c_str());

    themeSelectionIndex_ = config.theme == ThemeType::Dark ? 1 : 0;
    modifierSelectionIndex_ = FindModifierIndex(config.hotKeyModifiers);
    keySelectionIndex_ = FindVkIndex(config.hotKeyVk);
    UpdateSelectorLabels();

    RedrawWindow(hCmbTheme_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    RedrawWindow(hCmbModifier_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
    RedrawWindow(hCmbKey_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
}

bool SettingsWindow::CollectSettings(SettingsData* outData, std::wstring* outError) const {
    if (outData == nullptr) {
        return false;
    }

    SettingsData data;
    data.autoStart = SendMessageW(hChkAutoStart_, BM_GETCHECK, 0, 0) == BST_CHECKED;

    BOOL translated = FALSE;
    const UINT maxHistory = GetDlgItemInt(hWnd_, kCtrlMaxHistory, &translated, FALSE);
    if (!translated) {
        if (outError) {
            *outError = L"最大历史条数格式不正确。";
        }
        return false;
    }
    data.maxHistoryCount = static_cast<int>(maxHistory);
    if (data.maxHistoryCount < 1) {
        if (outError) {
            *outError = L"最大历史条数必须大于 0。";
        }
        return false;
    }

    const int themeIndex = themeSelectionIndex_;
    if (themeIndex != 0 && themeIndex != 1) {
        if (outError) {
            *outError = L"请选择主题。";
        }
        return false;
    }
    data.theme = themeIndex == 1 ? ThemeType::Dark : ThemeType::Light;

    const int modIndex = modifierSelectionIndex_;
    if (modIndex < 0 || modIndex > 2) {
        if (outError) {
            *outError = L"请选择快捷键修饰键。";
        }
        return false;
    }
    data.hotKeyModifiers = ModifierFromIndex(modIndex);

    const int vkIndex = keySelectionIndex_;
    if (vkIndex < 0 || vkIndex >= static_cast<int>(keyChoices_.size())) {
        if (outError) {
            *outError = L"请选择快捷键主键。";
        }
        return false;
    }
    data.hotKeyVk = VkFromIndex(vkIndex);

    *outData = data;
    return true;
}

void SettingsWindow::ApplyThemeToWindow() {
    if (hWnd_ == nullptr) {
        return;
    }

    const ThemeColors& c = ThemeManager::GetColors(theme_);
    SetClassLongPtrW(hWnd_, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(windowBrush_));
    if (hStaticDbPath_ != nullptr) {
        SendMessageW(hStaticDbPath_, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(dbPath_.c_str()));
    }
    RedrawWindow(
        hWnd_,
        nullptr,
        nullptr,
        RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);

    (void)c;
}

void SettingsWindow::RecreateThemeBrushes() {
    const ThemeColors& c = ThemeManager::GetColors(theme_);
    if (windowBrush_ != nullptr) {
        DeleteObject(windowBrush_);
        windowBrush_ = nullptr;
    }
    if (inputBrush_ != nullptr) {
        DeleteObject(inputBrush_);
        inputBrush_ = nullptr;
    }
    windowBrush_ = CreateSolidBrush(c.windowBg);
    inputBrush_ = CreateSolidBrush(c.searchBoxBg);
}

void SettingsWindow::ShowPopupMenuForControl(
    HWND control,
    const std::vector<std::wstring>& items,
    int* selectedIndex,
    bool previewThemeChange) {
    if (control == nullptr || selectedIndex == nullptr || items.empty()) {
        return;
    }

    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }

    constexpr UINT_PTR kMenuBase = 9000;
    for (UINT_PTR i = 0; i < static_cast<UINT_PTR>(items.size()); ++i) {
        UINT flags = MF_STRING;
        if (static_cast<int>(i) == *selectedIndex) {
            flags |= MF_CHECKED;
        }
        AppendMenuW(menu, flags, kMenuBase + i, items[i].c_str());
    }

    RECT rc{};
    GetWindowRect(control, &rc);
    const int cmd = static_cast<int>(
        TrackPopupMenu(
            menu,
            TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON,
            rc.left,
            rc.bottom,
            0,
            hWnd_,
            nullptr));

    if (cmd >= static_cast<int>(kMenuBase) &&
        cmd < static_cast<int>(kMenuBase + static_cast<UINT_PTR>(items.size()))) {
        *selectedIndex = cmd - static_cast<int>(kMenuBase);
        if (previewThemeChange) {
            SetTheme(*selectedIndex == 1 ? ThemeType::Dark : ThemeType::Light);
        }
        UpdateSelectorLabels();
    }

    DestroyMenu(menu);
}

void SettingsWindow::ShowThemeMenu() {
    const std::vector<std::wstring> items = {L"Light", L"Dark"};
    ShowPopupMenuForControl(hCmbTheme_, items, &themeSelectionIndex_, true);
}

void SettingsWindow::ShowModifierMenu() {
    const std::vector<std::wstring> items = {L"Ctrl", L"Alt", L"Ctrl+Shift"};
    ShowPopupMenuForControl(hCmbModifier_, items, &modifierSelectionIndex_, false);
}

void SettingsWindow::ShowKeyMenu() {
    std::vector<std::wstring> items;
    items.reserve(keyChoices_.size());
    for (UINT vk : keyChoices_) {
        items.push_back(VkLabel(vk));
    }
    ShowPopupMenuForControl(hCmbKey_, items, &keySelectionIndex_, false);
}

void SettingsWindow::UpdateSelectorLabels() {
    if (hCmbTheme_ != nullptr) {
        SetWindowTextW(hCmbTheme_, themeSelectionIndex_ == 1 ? L"Dark" : L"Light");
    }

    if (hCmbModifier_ != nullptr) {
        const wchar_t* text = L"Ctrl+Shift";
        if (modifierSelectionIndex_ == 0) {
            text = L"Ctrl";
        } else if (modifierSelectionIndex_ == 1) {
            text = L"Alt";
        }
        SetWindowTextW(hCmbModifier_, text);
    }

    if (hCmbKey_ != nullptr) {
        if (keySelectionIndex_ >= 0 && keySelectionIndex_ < static_cast<int>(keyChoices_.size())) {
            const std::wstring label = VkLabel(keyChoices_[keySelectionIndex_]);
            SetWindowTextW(hCmbKey_, label.c_str());
        } else {
            SetWindowTextW(hCmbKey_, L"V");
        }
    }
}

int SettingsWindow::FindModifierIndex(UINT modifiers) const {
    if (modifiers == MOD_CONTROL) {
        return 0;
    }
    if (modifiers == MOD_ALT) {
        return 1;
    }
    return 2;
}

int SettingsWindow::FindVkIndex(UINT vk) const {
    for (int i = 0; i < static_cast<int>(keyChoices_.size()); ++i) {
        if (keyChoices_[i] == vk) {
            return i;
        }
    }
    return 0;
}

UINT SettingsWindow::ModifierFromIndex(int index) {
    switch (index) {
    case 0:
        return MOD_CONTROL;
    case 1:
        return MOD_ALT;
    default:
        return MOD_CONTROL | MOD_SHIFT;
    }
}

UINT SettingsWindow::VkFromIndex(int index) {
    if (index >= 0 && index < 26) {
        return static_cast<UINT>('A' + index);
    }
    const int fIndex = index - 26;
    if (fIndex >= 0 && fIndex < 12) {
        return static_cast<UINT>(VK_F1 + fIndex);
    }
    return 'V';
}

std::wstring SettingsWindow::VkLabel(UINT vk) {
    if (vk >= 'A' && vk <= 'Z') {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F12) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    return L"";
}
