#pragma once

#include "ConfigModule.h"
#include "Models.h"

#include <windows.h>

#include <functional>
#include <string>
#include <vector>

struct SettingsData {
    bool autoStart = false;
    int maxHistoryCount = 500;
    ThemeType theme = ThemeType::Light;
    UINT hotKeyModifiers = MOD_CONTROL | MOD_SHIFT;
    UINT hotKeyVk = 'V';
};

class SettingsWindow {
public:
    bool Create(HINSTANCE hInstance, HWND hOwner, const std::wstring& dbPath);
    void Destroy();
    void Show(const ConfigModule& config);
    void Hide();
    bool IsVisible() const;
    void SetTheme(ThemeType theme);

    void SetOnSave(std::function<bool(const SettingsData&, std::wstring*)> onSave);
    void SetOnClearHistory(std::function<void()> onClearHistory);

private:
    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateChildren();
    void LoadHotKeyChoices();
    void SyncControlsFromConfig(const ConfigModule& config);
    bool CollectSettings(SettingsData* outData, std::wstring* outError) const;
    void ApplyThemeToWindow();
    void RecreateThemeBrushes();
    int FindModifierIndex(UINT modifiers) const;
    int FindVkIndex(UINT vk) const;
    static UINT ModifierFromIndex(int index);
    static UINT VkFromIndex(int index);
    static std::wstring VkLabel(UINT vk);
    void ShowThemeMenu();
    void ShowModifierMenu();
    void ShowKeyMenu();
    void UpdateSelectorLabels();
    void ShowPopupMenuForControl(
        HWND control,
        const std::vector<std::wstring>& items,
        int* selectedIndex,
        bool previewThemeChange);

    HINSTANCE hInstance_ = nullptr;
    HWND hOwner_ = nullptr;
    HWND hWnd_ = nullptr;

    HWND hChkAutoStart_ = nullptr;
    HWND hEditMaxHistory_ = nullptr;
    HWND hCmbTheme_ = nullptr;
    HWND hCmbModifier_ = nullptr;
    HWND hCmbKey_ = nullptr;
    HWND hBtnSave_ = nullptr;
    HWND hBtnCancel_ = nullptr;
    HWND hBtnClearHistory_ = nullptr;
    HWND hStaticDbPath_ = nullptr;

    ThemeType theme_ = ThemeType::Light;
    HBRUSH windowBrush_ = nullptr;
    HBRUSH inputBrush_ = nullptr;

    std::wstring dbPath_;
    std::vector<UINT> keyChoices_;
    int themeSelectionIndex_ = 0;
    int modifierSelectionIndex_ = 2;
    int keySelectionIndex_ = 21; // 默认 V

    std::function<bool(const SettingsData&, std::wstring*)> onSave_;
    std::function<void()> onClearHistory_;
};
