#pragma once

#include "StorageModule.h"

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class HistoryPanel {
public:
    bool Create(HINSTANCE hInstance, HWND hOwner, StorageModule* storage);
    void Show();
    void Hide();
    bool IsVisible() const;
    void RefreshList();
    void SetBeforeCopyAction(std::function<void()> action);
    void SetTheme(ThemeType theme);

    HWND GetWindowHandle() const;

private:
    enum class FilterType {
        All = 0,
        Favorite = 1,
        Image = 2,
        ShortText = 3,
        LongText = 4
    };

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ListBoxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void CreateChildren();
    void LayoutChildren(int clientW, int clientH);
    void LoadIconBitmaps();
    std::wstring ResolveIconDirectory() const;
    static HBITMAP LoadPngAsBitmap(const std::wstring& filePath, int targetSize);
    void OnSearchChanged();
    int GetSelectedIndex() const;
    void CopySelectedItem();
    void DeleteSelectedItem();
    void DrawListItem(const DRAWITEMSTRUCT* dis) const;
    bool WriteTextToClipboard(const std::wstring& text) const;
    bool WriteImageToClipboard(const std::wstring& dibPath) const;
    static bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* outBytes);
    std::wstring FormatItemText(const ClipItem& item) const;
    std::wstring FormatTime(uint64_t epochMs) const;

    HINSTANCE hInstance_ = nullptr;
    HWND hWnd_ = nullptr;
    HWND hOwner_ = nullptr;
    HWND hSearchEdit_ = nullptr;
    HWND hListBox_ = nullptr;
    HWND hBtnFavorite_ = nullptr;
    HWND hBtnImage_ = nullptr;
    HWND hBtnShortText_ = nullptr;
    HWND hBtnLongText_ = nullptr;
    HWND hBtnSearch_ = nullptr;
    HWND hBtnSettings_ = nullptr;
    HWND hStaticHint_ = nullptr;
    StorageModule* storage_ = nullptr;
    std::wstring searchKeyword_;
    FilterType currentFilter_ = FilterType::All;
    WNDPROC listBoxOldProc_ = nullptr;
    std::function<void()> beforeCopyAction_;
    std::vector<ClipItem> displayItems_;
    int hoverIndex_ = -1;
    RECT searchFrameRect_{};
    bool searchFocused_ = false;
    ThemeType theme_ = ThemeType::Light;
    std::vector<HBITMAP> iconBitmaps_;
    ULONG_PTR gdiplusToken_ = 0;
    bool gdiplusStarted_ = false;
};
