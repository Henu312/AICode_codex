#include "HistoryPanel.h"

#include "AppIds.h"
#include "ThemeManager.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <commctrl.h>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <gdiplus.h>
#include <iterator>
#include <string>
#include <thread>
#include <utility>

namespace {
constexpr wchar_t kHistoryPanelClassName[] = L"ClipboardHistoryTool.HistoryPanel";
constexpr wchar_t kListBoxOwnerProp[] = L"ClipboardHistoryTool.HistoryPanel.ListBoxOwner";
constexpr int kSearchEditId = 6001;
constexpr int kListBoxId = 6002;
constexpr int kBtnFavoriteId = 6101;
constexpr int kBtnImageId = 6102;
constexpr int kBtnShortTextId = 6103;
constexpr int kBtnLongTextId = 6104;
constexpr int kBtnSearchFocusId = 6105;
constexpr int kBtnSettingsId = 6106;
constexpr int kCardHeight = 80;
constexpr int kIconButtonSize = 32;
constexpr int kIconBitmapSize = 32;
constexpr double kPanelAspectRatio = 0.6; // 宽/高
constexpr int kPanelMinWidth = 372;
constexpr int kPanelMinHeight = 620;
constexpr int kPanelScreenMargin = 80;

bool HasLeftEdge(WPARAM edge) {
    return edge == WMSZ_LEFT || edge == WMSZ_TOPLEFT || edge == WMSZ_BOTTOMLEFT;
}

bool HasRightEdge(WPARAM edge) {
    return edge == WMSZ_RIGHT || edge == WMSZ_TOPRIGHT || edge == WMSZ_BOTTOMRIGHT;
}

bool HasTopEdge(WPARAM edge) {
    return edge == WMSZ_TOP || edge == WMSZ_TOPLEFT || edge == WMSZ_TOPRIGHT;
}

bool HasBottomEdge(WPARAM edge) {
    return edge == WMSZ_BOTTOM || edge == WMSZ_BOTTOMLEFT || edge == WMSZ_BOTTOMRIGHT;
}

void ApplyAspectSizing(RECT* rc, WPARAM edge, int maxWidth, int maxHeight) {
    if (rc == nullptr) {
        return;
    }

    int width = rc->right - rc->left;
    int height = rc->bottom - rc->top;
    if (width <= 0 || height <= 0) {
        return;
    }

    int maxW = std::max(kPanelMinWidth, maxWidth);
    int maxH = std::max(kPanelMinHeight, maxHeight);
    maxW = std::min(maxW, static_cast<int>(std::lround(maxH * kPanelAspectRatio)));
    maxH = std::min(maxH, static_cast<int>(std::lround(maxW / kPanelAspectRatio)));

    bool lockByWidth = false;
    if (edge == WMSZ_LEFT || edge == WMSZ_RIGHT) {
        lockByWidth = true;
    } else if (edge == WMSZ_TOP || edge == WMSZ_BOTTOM) {
        lockByWidth = false;
    } else {
        const int hFromW = static_cast<int>(std::lround(width / kPanelAspectRatio));
        const int wFromH = static_cast<int>(std::lround(height * kPanelAspectRatio));
        const int deltaByWidth = std::abs(hFromW - height);
        const int deltaByHeight = std::abs(wFromH - width);
        lockByWidth = deltaByWidth <= deltaByHeight;
    }

    if (lockByWidth) {
        width = std::clamp(width, kPanelMinWidth, maxW);
        height = static_cast<int>(std::lround(width / kPanelAspectRatio));
        if (height > maxH) {
            height = maxH;
            width = static_cast<int>(std::lround(height * kPanelAspectRatio));
        }
    } else {
        height = std::clamp(height, kPanelMinHeight, maxH);
        width = static_cast<int>(std::lround(height * kPanelAspectRatio));
        if (width > maxW) {
            width = maxW;
            height = static_cast<int>(std::lround(width / kPanelAspectRatio));
        }
    }

    if (!HasLeftEdge(edge) && !HasRightEdge(edge)) {
        const int centerX = (rc->left + rc->right) / 2;
        rc->left = centerX - width / 2;
        rc->right = rc->left + width;
    } else if (HasLeftEdge(edge)) {
        rc->left = rc->right - width;
    } else {
        rc->right = rc->left + width;
    }

    if (!HasTopEdge(edge) && !HasBottomEdge(edge)) {
        const int centerY = (rc->top + rc->bottom) / 2;
        rc->top = centerY - height / 2;
        rc->bottom = rc->top + height;
    } else if (HasTopEdge(edge)) {
        rc->top = rc->bottom - height;
    } else {
        rc->bottom = rc->top + height;
    }
}
}

bool HistoryPanel::Create(HINSTANCE hInstance, HWND hOwner, StorageModule* storage) {
    hInstance_ = hInstance;
    hOwner_ = hOwner;
    storage_ = storage;

    Gdiplus::GdiplusStartupInput startupInput;
    if (!gdiplusStarted_ &&
        Gdiplus::GdiplusStartup(&gdiplusToken_, &startupInput, nullptr) == Gdiplus::Ok) {
        gdiplusStarted_ = true;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HistoryPanel::WndProc;
    wc.hInstance = hInstance_;
    wc.lpszClassName = kHistoryPanelClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    const int screenW = GetSystemMetrics(SM_CXSCREEN);
    const int screenH = GetSystemMetrics(SM_CYSCREEN);
    const int maxHeight = screenH - kPanelScreenMargin;
    const int maxWidth = std::min(
        screenW - kPanelScreenMargin,
        static_cast<int>(std::lround(maxHeight * kPanelAspectRatio)));
    int height = std::min(maxHeight, 680);
    if (height < kPanelMinHeight) {
        height = kPanelMinHeight;
    }
    int width = static_cast<int>(std::lround(height * kPanelAspectRatio));
    if (width > maxWidth) {
        width = maxWidth;
        height = static_cast<int>(std::lround(width / kPanelAspectRatio));
    }
    const int x = (screenW - width) / 2;
    const int y = (screenH - height) / 2;

    hWnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kHistoryPanelClassName,
        L"剪贴板历史",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
        x,
        y,
        width,
        height,
        hOwner_,
        nullptr,
        hInstance_,
        this);

    return hWnd_ != nullptr;
}

void HistoryPanel::Show() {
    if (hWnd_ == nullptr) {
        return;
    }
    RefreshList();
    AnimateWindow(hWnd_, 120, AW_BLEND);
    ShowWindow(hWnd_, SW_SHOWNORMAL);
    InvalidateRect(hWnd_, nullptr, TRUE);
    UpdateWindow(hWnd_);
    SetForegroundWindow(hWnd_);
}

void HistoryPanel::Hide() {
    if (hWnd_ != nullptr) {
        ShowWindow(hWnd_, SW_HIDE);
    }
}

bool HistoryPanel::IsVisible() const {
    return hWnd_ != nullptr && IsWindowVisible(hWnd_) == TRUE;
}

void HistoryPanel::RefreshList() {
    if (hListBox_ == nullptr || storage_ == nullptr) {
        return;
    }

    SendMessageW(hListBox_, LB_RESETCONTENT, 0, 0);
    displayItems_.clear();
    hoverIndex_ = -1;

    QueryParams params;
    params.limit = 200;
    params.keyword = searchKeyword_;
    if (currentFilter_ == FilterType::Favorite) {
        params.favoriteOnly = true;
    } else if (currentFilter_ == FilterType::Image) {
        params.contentType = static_cast<int>(ContentType::Image);
    } else if (currentFilter_ == FilterType::ShortText) {
        params.contentType = static_cast<int>(ContentType::Text);
        params.maxTextLength = 50;
    } else if (currentFilter_ == FilterType::LongText) {
        params.contentType = static_cast<int>(ContentType::Text);
        params.minTextLength = 51;
    }
    const auto items = storage_->Query(params);
    for (const auto& item : items) {
        displayItems_.push_back(item);
        SendMessageW(hListBox_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
    }
}

void HistoryPanel::SetBeforeCopyAction(std::function<void()> action) {
    beforeCopyAction_ = std::move(action);
}

void HistoryPanel::SetTheme(ThemeType theme) {
    const bool themeChanged = theme_ != theme;
    theme_ = theme;
    if (hWnd_ != nullptr) {
        if (themeChanged) {
            LoadIconBitmaps();
        }
        InvalidateRect(hWnd_, nullptr, TRUE);
    }
}

void HistoryPanel::LoadIconBitmaps() {
    for (auto* bmp : iconBitmaps_) {
        if (bmp != nullptr) {
            DeleteObject(bmp);
        }
    }
    iconBitmaps_.clear();

    const std::wstring iconDir = ResolveIconDirectory();
    if (iconDir.empty()) {
        return;
    }

    const wchar_t* lightFiles[5] = {
        L"icon-01.png", L"icon-02.png", L"icon-03.png", L"icon-04.png", L"icon-05.png"};
    const wchar_t* darkFiles[5] = {
        L"icon-06.png", L"icon-07.png", L"icon-08.png", L"icon-09.png", L"icon-10.png"};
    const wchar_t** files = (theme_ == ThemeType::Dark) ? darkFiles : lightFiles;

    HWND targets[5] = {hBtnFavorite_, hBtnImage_, hBtnShortText_, hBtnLongText_, hBtnSearch_};
    for (HWND target : targets) {
        if (target != nullptr) {
            SendMessageW(target, BM_SETIMAGE, IMAGE_BITMAP, 0);
        }
    }

    for (int i = 0; i < 5; ++i) {
        std::filesystem::path p(iconDir);
        p /= files[i];
        if (!std::filesystem::exists(p)) {
            // 回退到亮色图标，避免某套资源缺失时按钮空白。
            p = std::filesystem::path(iconDir) / lightFiles[i];
        }
        HBITMAP bmp = LoadPngAsBitmap(p.wstring(), kIconBitmapSize);
        if (bmp != nullptr && targets[i] != nullptr) {
            SendMessageW(targets[i], BM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(bmp));
            iconBitmaps_.push_back(bmp);
            InvalidateRect(targets[i], nullptr, TRUE);
        }
    }
}

void HistoryPanel::LayoutChildren(int clientW, int clientH) {
    if (clientW <= 0 || clientH <= 0) {
        return;
    }

    const int margin = 16;
    const int iconTop = 14;
    const int iconSize = kIconButtonSize;
    const int iconGap = 8;
    const int settingsW = 120;
    const int settingsH = 36;

    const int settingsX = clientW - margin - settingsW;
    const int iconsStartX = margin;
    const int firstRowY = iconTop;

    if (hBtnFavorite_ != nullptr) {
        MoveWindow(hBtnFavorite_, iconsStartX, firstRowY, iconSize, iconSize, TRUE);
    }
    if (hBtnImage_ != nullptr) {
        MoveWindow(hBtnImage_, iconsStartX + (iconSize + iconGap) * 1, firstRowY, iconSize, iconSize, TRUE);
    }
    if (hBtnShortText_ != nullptr) {
        MoveWindow(hBtnShortText_, iconsStartX + (iconSize + iconGap) * 2, firstRowY, iconSize, iconSize, TRUE);
    }
    if (hBtnLongText_ != nullptr) {
        MoveWindow(hBtnLongText_, iconsStartX + (iconSize + iconGap) * 3, firstRowY, iconSize, iconSize, TRUE);
    }
    if (hBtnSearch_ != nullptr) {
        MoveWindow(hBtnSearch_, iconsStartX + (iconSize + iconGap) * 4, firstRowY, iconSize, iconSize, TRUE);
    }
    if (hBtnSettings_ != nullptr) {
        MoveWindow(hBtnSettings_, settingsX, firstRowY, settingsW, settingsH, TRUE);
    }

    const int searchTop = firstRowY + iconSize + 10;
    const int searchH = 40;
    int searchRight = settingsX - 12;
    if (searchRight < margin + 200) {
        searchRight = margin + 200;
    }
    searchFrameRect_.left = margin;
    searchFrameRect_.top = searchTop;
    searchFrameRect_.right = searchRight;
    searchFrameRect_.bottom = searchTop + searchH;

    if (hSearchEdit_ != nullptr) {
        int searchEditW = (searchFrameRect_.right - searchFrameRect_.left) - 24;
        if (searchEditW < 100) {
            searchEditW = 100;
        }
        MoveWindow(
            hSearchEdit_,
            searchFrameRect_.left + 12,
            searchFrameRect_.top + 7,
            searchEditW,
            26,
            TRUE);
    }

    const int hintH = 22;
    const int hintY = clientH - margin - hintH;
    if (hStaticHint_ != nullptr) {
        int hintW = clientW - margin * 2;
        if (hintW < 220) {
            hintW = 220;
        }
        MoveWindow(hStaticHint_, margin, hintY, hintW, hintH, TRUE);
    }

    const int listTop = searchFrameRect_.bottom + 12;
    int listH = hintY - 8 - listTop;
    if (listH < 120) {
        listH = 120;
    }
    if (hListBox_ != nullptr) {
        int listW = clientW - margin * 2;
        if (listW < 220) {
            listW = 220;
        }
        MoveWindow(
            hListBox_,
            margin,
            listTop,
            listW,
            listH,
            TRUE);
    }
}

std::wstring HistoryPanel::ResolveIconDirectory() const {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    const std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();

    const std::filesystem::path candidates[] = {
        exeDir / L"extracted_icons_56px",
        exeDir.parent_path() / L"extracted_icons_56px",
        exeDir.parent_path().parent_path() / L"extracted_icons_56px",
        std::filesystem::current_path() / L"extracted_icons_56px",
    };

    for (const auto& dir : candidates) {
        if (std::filesystem::exists(dir / L"icon-01.png")) {
            return dir.wstring();
        }
    }
    return L"";
}

HBITMAP HistoryPanel::LoadPngAsBitmap(const std::wstring& filePath, int targetSize) {
    Gdiplus::Bitmap src(filePath.c_str());
    if (src.GetLastStatus() != Gdiplus::Ok) {
        return nullptr;
    }

    // 自动裁掉图标透明边缘，避免按钮内看起来有额外留白。
    UINT left = src.GetWidth();
    UINT top = src.GetHeight();
    UINT right = 0;
    UINT bottom = 0;
    bool hasOpaquePixel = false;
    for (UINT y = 0; y < src.GetHeight(); ++y) {
        for (UINT x = 0; x < src.GetWidth(); ++x) {
            Gdiplus::Color pixel;
            if (src.GetPixel(x, y, &pixel) == Gdiplus::Ok && pixel.GetAlpha() > 0) {
                hasOpaquePixel = true;
                if (x < left) {
                    left = x;
                }
                if (y < top) {
                    top = y;
                }
                if (x > right) {
                    right = x;
                }
                if (y > bottom) {
                    bottom = y;
                }
            }
        }
    }

    Gdiplus::Rect srcRect(0, 0, static_cast<INT>(src.GetWidth()), static_cast<INT>(src.GetHeight()));
    if (hasOpaquePixel && right >= left && bottom >= top) {
        srcRect.X = static_cast<INT>(left);
        srcRect.Y = static_cast<INT>(top);
        srcRect.Width = static_cast<INT>(right - left + 1);
        srcRect.Height = static_cast<INT>(bottom - top + 1);
    }

    Gdiplus::Bitmap canvas(targetSize, targetSize, PixelFormat32bppARGB);
    Gdiplus::Graphics g(&canvas);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    g.DrawImage(
        &src,
        Gdiplus::Rect(0, 0, targetSize, targetSize),
        srcRect.X,
        srcRect.Y,
        srcRect.Width,
        srcRect.Height,
        Gdiplus::UnitPixel);

    HBITMAP hBmp = nullptr;
    if (canvas.GetHBITMAP(Gdiplus::Color(0, 0, 0, 0), &hBmp) != Gdiplus::Ok) {
        return nullptr;
    }
    return hBmp;
}

HWND HistoryPanel::GetWindowHandle() const {
    return hWnd_;
}

LRESULT CALLBACK HistoryPanel::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    HistoryPanel* self = reinterpret_cast<HistoryPanel*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        const CREATESTRUCTW* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<HistoryPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        return TRUE;
    }
    if (self == nullptr) {
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    self->hWnd_ = hWnd;
    return self->HandleMessage(msg, wParam, lParam);
}

LRESULT CALLBACK HistoryPanel::ListBoxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<HistoryPanel*>(GetPropW(hWnd, kListBoxOwnerProp));
    if (self != nullptr) {
        if (msg == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hWnd;
            TrackMouseEvent(&tme);

            const LRESULT hit = SendMessageW(hWnd, LB_ITEMFROMPOINT, 0, lParam);
            const int index = static_cast<int>(LOWORD(hit));
            const bool outside = HIWORD(hit) != 0;
            const int newHover = outside ? -1 : index;
            if (newHover != self->hoverIndex_) {
                self->hoverIndex_ = newHover;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        if (msg == WM_MOUSELEAVE) {
            if (self->hoverIndex_ != -1) {
                self->hoverIndex_ = -1;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        if (msg == WM_SETCURSOR && self->hoverIndex_ >= 0) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        if (msg == WM_KEYDOWN) {
            if (wParam == VK_RETURN) {
                self->CopySelectedItem();
                return 0;
            }
            if (wParam == VK_DELETE) {
                self->DeleteSelectedItem();
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                self->Hide();
                return 0;
            }
        }
        if (msg == WM_LBUTTONDBLCLK) {
            const LRESULT result = CallWindowProcW(self->listBoxOldProc_, hWnd, msg, wParam, lParam);
            self->CopySelectedItem();
            return result;
        }
        return CallWindowProcW(self->listBoxOldProc_, hWnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

LRESULT HistoryPanel::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateChildren();
        return 0;
    case WM_SIZE: {
        const int clientW = LOWORD(lParam);
        const int clientH = HIWORD(lParam);
        LayoutChildren(clientW, clientH);
        InvalidateRect(hWnd_, nullptr, TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rcClient{};
        GetClientRect(hWnd_, &rcClient);
        const ThemeColors& c = ThemeManager::GetColors(theme_);
        HBRUSH bg = CreateSolidBrush(c.windowBg);
        FillRect(hdc, &rcClient, bg);
        DeleteObject(bg);
        return 1;
    }
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        if (mmi != nullptr) {
            const int screenW = GetSystemMetrics(SM_CXSCREEN);
            const int screenH = GetSystemMetrics(SM_CYSCREEN);
            const int maxHeight = screenH - kPanelScreenMargin;
            const int maxWidth = std::min(
                screenW - kPanelScreenMargin,
                static_cast<int>(std::lround(maxHeight * kPanelAspectRatio)));
            mmi->ptMinTrackSize.x = kPanelMinWidth;
            mmi->ptMinTrackSize.y = kPanelMinHeight;
            mmi->ptMaxTrackSize.x = maxWidth;
            mmi->ptMaxTrackSize.y = maxHeight;
            return 0;
        }
        return 0;
    }
    case WM_SIZING: {
        auto* rc = reinterpret_cast<RECT*>(lParam);
        const int screenW = GetSystemMetrics(SM_CXSCREEN);
        const int screenH = GetSystemMetrics(SM_CYSCREEN);
        ApplyAspectSizing(rc, wParam, screenW - kPanelScreenMargin, screenH - kPanelScreenMargin);
        return TRUE;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hWnd_, &ps);
        const ThemeColors& c = ThemeManager::GetColors(theme_);

        RECT rcClient{};
        GetClientRect(hWnd_, &rcClient);
        HBRUSH bg = CreateSolidBrush(c.windowBg);
        FillRect(hdc, &rcClient, bg);
        DeleteObject(bg);

        HBRUSH searchBg = CreateSolidBrush(c.searchBoxBg);
        HPEN searchPen = CreatePen(
            PS_SOLID,
            1,
            searchFocused_ ? c.accentBlue : c.searchBoxBorder);
        HGDIOBJ oldBrush = SelectObject(hdc, searchBg);
        HGDIOBJ oldPen = SelectObject(hdc, searchPen);
        RoundRect(
            hdc,
            searchFrameRect_.left,
            searchFrameRect_.top,
            searchFrameRect_.right,
            searchFrameRect_.bottom,
            10,
            10);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(searchPen);
        DeleteObject(searchBg);
        EndPaint(hWnd_, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        const ThemeColors& c = ThemeManager::GetColors(theme_);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, c.primaryText);
        SetDCBrushColor(hdc, c.searchBoxBg);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        const ThemeColors& c = ThemeManager::GetColors(theme_);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, c.primaryText);
        SetDCBrushColor(hdc, c.windowBg);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        const ThemeColors& c = ThemeManager::GetColors(theme_);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, c.primaryText);
        SetDCBrushColor(hdc, c.windowBg);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_MEASUREITEM: {
        auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
        if (mis != nullptr && mis->CtlID == kListBoxId) {
            mis->itemHeight = kCardHeight;
            return TRUE;
        }
        return FALSE;
    }
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        if (dis != nullptr && dis->CtlID == kListBoxId) {
            DrawListItem(dis);
            return TRUE;
        }
        return FALSE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == kSearchEditId && HIWORD(wParam) == EN_SETFOCUS) {
            searchFocused_ = true;
            InvalidateRect(hWnd_, &searchFrameRect_, TRUE);
            return 0;
        }
        if (LOWORD(wParam) == kSearchEditId && HIWORD(wParam) == EN_KILLFOCUS) {
            searchFocused_ = false;
            InvalidateRect(hWnd_, &searchFrameRect_, TRUE);
            return 0;
        }
        if (LOWORD(wParam) == kSearchEditId && HIWORD(wParam) == EN_CHANGE) {
            OnSearchChanged();
            return 0;
        }
        if (LOWORD(wParam) == kListBoxId && HIWORD(wParam) == LBN_DBLCLK) {
            CopySelectedItem();
            return 0;
        }
        if (LOWORD(wParam) == kBtnFavoriteId) {
            currentFilter_ = FilterType::Favorite;
            RefreshList();
            return 0;
        }
        if (LOWORD(wParam) == kBtnImageId) {
            currentFilter_ = FilterType::Image;
            RefreshList();
            return 0;
        }
        if (LOWORD(wParam) == kBtnShortTextId) {
            currentFilter_ = FilterType::ShortText;
            RefreshList();
            return 0;
        }
        if (LOWORD(wParam) == kBtnLongTextId) {
            currentFilter_ = FilterType::LongText;
            RefreshList();
            return 0;
        }
        if (LOWORD(wParam) == kBtnSearchFocusId) {
            currentFilter_ = FilterType::All;
            SetFocus(hSearchEdit_);
            RefreshList();
            return 0;
        }
        if (LOWORD(wParam) == kBtnSettingsId) {
            if (hOwner_ != nullptr) {
                PostMessageW(hOwner_, WM_COMMAND, kCmdOpenSettings, 0);
            }
            return 0;
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            Hide();
            return 0;
        }
        return 0;
    case WM_CLOSE:
        Hide();
        return 0;
    case WM_DESTROY:
        if (hListBox_ != nullptr && listBoxOldProc_ != nullptr) {
            RemovePropW(hListBox_, kListBoxOwnerProp);
            SetWindowLongPtrW(hListBox_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(listBoxOldProc_));
            listBoxOldProc_ = nullptr;
        }
        for (auto* bmp : iconBitmaps_) {
            if (bmp != nullptr) {
                DeleteObject(bmp);
            }
        }
        iconBitmaps_.clear();
        if (gdiplusStarted_) {
            Gdiplus::GdiplusShutdown(gdiplusToken_);
            gdiplusStarted_ = false;
            gdiplusToken_ = 0;
        }
        return 0;
    default:
        return DefWindowProcW(hWnd_, msg, wParam, lParam);
    }
}

void HistoryPanel::CreateChildren() {
    hBtnFavorite_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_FLAT,
        0,
        0,
        kIconButtonSize,
        kIconButtonSize,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnFavoriteId)),
        hInstance_,
        nullptr);

    hBtnImage_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_FLAT,
        0,
        0,
        kIconButtonSize,
        kIconButtonSize,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnImageId)),
        hInstance_,
        nullptr);

    hBtnShortText_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_FLAT,
        0,
        0,
        kIconButtonSize,
        kIconButtonSize,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnShortTextId)),
        hInstance_,
        nullptr);

    hBtnLongText_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_FLAT,
        0,
        0,
        kIconButtonSize,
        kIconButtonSize,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnLongTextId)),
        hInstance_,
        nullptr);

    hBtnSearch_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"",
        WS_CHILD | WS_VISIBLE | BS_BITMAP | BS_FLAT,
        0,
        0,
        kIconButtonSize,
        kIconButtonSize,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnSearchFocusId)),
        hInstance_,
        nullptr);

    searchFrameRect_.left = 0;
    searchFrameRect_.top = 0;
    searchFrameRect_.right = 0;
    searchFrameRect_.bottom = 0;
    hSearchEdit_ = CreateWindowExW(
        0,
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        0,
        0,
        100,
        26,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSearchEditId)),
        hInstance_,
        nullptr);

    hBtnSettings_ = CreateWindowExW(
        0,
        L"BUTTON",
        L"设置",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0,
        0,
        120,
        36,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kBtnSettingsId)),
        hInstance_,
        nullptr);

    hListBox_ = CreateWindowExW(
        0,
        L"LISTBOX",
        L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
        0,
        0,
        100,
        100,
        hWnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kListBoxId)),
        hInstance_,
        nullptr);
    if (hListBox_ != nullptr) {
        SetPropW(hListBox_, kListBoxOwnerProp, this);
        listBoxOldProc_ = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(hListBox_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&HistoryPanel::ListBoxProc)));
    }

    hStaticHint_ = CreateWindowExW(
        0,
        L"STATIC",
        L"Enter 复制  Delete 删除  Esc 关闭",
        WS_CHILD | WS_VISIBLE,
        0,
        0,
        400,
        22,
        hWnd_,
        nullptr,
        hInstance_,
        nullptr);

    SendMessageW(hSearchEdit_, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(L"搜索"));
    RECT rcClient{};
    GetClientRect(hWnd_, &rcClient);
    LayoutChildren(rcClient.right - rcClient.left, rcClient.bottom - rcClient.top);
    LoadIconBitmaps();
}

void HistoryPanel::OnSearchChanged() {
    if (hSearchEdit_ == nullptr) {
        return;
    }
    const int len = GetWindowTextLengthW(hSearchEdit_);
    std::wstring text(static_cast<size_t>(len), L'\0');
    GetWindowTextW(hSearchEdit_, text.data(), len + 1);
    searchKeyword_ = text;
    RefreshList();
}

int HistoryPanel::GetSelectedIndex() const {
    if (hListBox_ == nullptr) {
        return LB_ERR;
    }
    return static_cast<int>(SendMessageW(hListBox_, LB_GETCURSEL, 0, 0));
}

void HistoryPanel::CopySelectedItem() {
    const int index = GetSelectedIndex();
    if (index == LB_ERR || index < 0 || index >= static_cast<int>(displayItems_.size())) {
        return;
    }

    const ClipItem& item = displayItems_[index];
    if (beforeCopyAction_) {
        beforeCopyAction_();
    }

    bool ok = false;
    if (item.contentType == ContentType::Text) {
        ok = WriteTextToClipboard(item.contentText);
    } else {
        ok = WriteImageToClipboard(item.imagePath);
    }

    if (!ok) {
        MessageBoxW(hWnd_, L"写入系统剪贴板失败。", L"复制失败", MB_OK | MB_ICONWARNING);
    }
}

void HistoryPanel::DeleteSelectedItem() {
    const int index = GetSelectedIndex();
    if (index == LB_ERR || index < 0 || index >= static_cast<int>(displayItems_.size()) ||
        storage_ == nullptr) {
        return;
    }

    const ClipItem item = displayItems_[index];
    if (!storage_->DeleteItem(item.id)) {
        MessageBoxW(hWnd_, L"删除记录失败。", L"删除失败", MB_OK | MB_ICONWARNING);
        return;
    }

    if (!item.imagePath.empty()) {
        std::error_code ec;
        std::filesystem::remove(item.imagePath, ec);
    }
    RefreshList();
}

void HistoryPanel::DrawListItem(const DRAWITEMSTRUCT* dis) const {
    if (dis == nullptr || dis->hDC == nullptr) {
        return;
    }

    const ThemeColors& c = ThemeManager::GetColors(theme_);

    RECT rcItem = dis->rcItem;
    HBRUSH bg = CreateSolidBrush(c.windowBg);
    FillRect(dis->hDC, &rcItem, bg);
    DeleteObject(bg);

    if (dis->itemID == static_cast<UINT>(-1) ||
        dis->itemID >= displayItems_.size()) {
        return;
    }

    const ClipItem& item = displayItems_[dis->itemID];

    RECT rcCard = rcItem;
    rcCard.left += 6;
    rcCard.right -= 8;
    rcCard.top += 4;
    rcCard.bottom -= 4;

    const bool selected = (dis->itemState & ODS_SELECTED) != 0;
    const bool hover = static_cast<int>(dis->itemID) == hoverIndex_;

    COLORREF cardColor = c.cardBg;
    COLORREF borderColor = c.searchBoxBorder;
    if (selected) {
        cardColor = c.cardSelectedBg;
        borderColor = c.cardSelectedBorder;
    } else if (hover) {
        cardColor = c.cardHoverBg;
        borderColor = c.searchBoxBorder;
    }

    HPEN pen = CreatePen(PS_SOLID, 1, borderColor);
    HBRUSH brush = CreateSolidBrush(cardColor);
    HGDIOBJ oldPen = SelectObject(dis->hDC, pen);
    HGDIOBJ oldBrush = SelectObject(dis->hDC, brush);
    RoundRect(dis->hDC, rcCard.left, rcCard.top, rcCard.right, rcCard.bottom, 14, 14);
    SelectObject(dis->hDC, oldPen);
    SelectObject(dis->hDC, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);

    HBRUSH dotBrush = CreateSolidBrush(c.accentBlue);
    HGDIOBJ oldDotBrush = SelectObject(dis->hDC, dotBrush);
    HPEN dotPen = CreatePen(PS_SOLID, 1, c.accentBlue);
    HGDIOBJ oldDotPen = SelectObject(dis->hDC, dotPen);
    const int dotX = rcCard.left + 16;
    const int dotY = (rcCard.top + rcCard.bottom) / 2 - 4;
    Ellipse(dis->hDC, dotX, dotY, dotX + 8, dotY + 8);
    SelectObject(dis->hDC, oldDotPen);
    SelectObject(dis->hDC, oldDotBrush);
    DeleteObject(dotPen);
    DeleteObject(dotBrush);

    std::wstring title = item.contentType == ContentType::Image ? L"[图片]" : item.contentText;
    if (title.size() > 54) {
        title.resize(54);
        title += L"...";
    }
    const std::wstring typeText = item.contentType == ContentType::Image ? L"图片" : L"文本";
    const std::wstring subtitle = typeText + L" · " + std::to_wstring(item.textLength) + L"字";
    const std::wstring timeText = FormatTime(item.createdAt);

    SetBkMode(dis->hDC, TRANSPARENT);

    RECT rcTitle = rcCard;
    rcTitle.left += 34;
    rcTitle.top += 12;
    rcTitle.right -= 120;
    rcTitle.bottom = rcTitle.top + 22;
    SetTextColor(dis->hDC, c.primaryText);
    DrawTextW(dis->hDC, title.c_str(), -1, &rcTitle, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT rcSub = rcCard;
    rcSub.left += 34;
    rcSub.top += 40;
    rcSub.right -= 120;
    rcSub.bottom = rcSub.top + 20;
    SetTextColor(dis->hDC, c.secondaryText);
    DrawTextW(dis->hDC, subtitle.c_str(), -1, &rcSub, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT rcTime = rcCard;
    rcTime.left = rcCard.right - 106;
    rcTime.right -= 14;
    rcTime.top += 20;
    rcTime.bottom = rcTime.top + 20;
    SetTextColor(dis->hDC, c.secondaryText);
    DrawTextW(dis->hDC, timeText.c_str(), -1, &rcTime, DT_RIGHT | DT_SINGLELINE);
}

bool HistoryPanel::WriteTextToClipboard(const std::wstring& text) const {
    for (int i = 0; i < 3; ++i) {
        if (OpenClipboard(hWnd_) == TRUE) {
            EmptyClipboard();

            const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
            HGLOBAL globalMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
            if (globalMem == nullptr) {
                CloseClipboard();
                return false;
            }

            void* ptr = GlobalLock(globalMem);
            if (ptr == nullptr) {
                GlobalFree(globalMem);
                CloseClipboard();
                return false;
            }
            memcpy(ptr, text.c_str(), bytes);
            GlobalUnlock(globalMem);

            if (SetClipboardData(CF_UNICODETEXT, globalMem) == nullptr) {
                GlobalFree(globalMem);
                CloseClipboard();
                return false;
            }

            CloseClipboard();
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

bool HistoryPanel::WriteImageToClipboard(const std::wstring& dibPath) const {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(dibPath, &bytes) || bytes.empty()) {
        return false;
    }

    for (int i = 0; i < 3; ++i) {
        if (OpenClipboard(hWnd_) == TRUE) {
            EmptyClipboard();

            HGLOBAL globalMem = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
            if (globalMem == nullptr) {
                CloseClipboard();
                return false;
            }

            void* ptr = GlobalLock(globalMem);
            if (ptr == nullptr) {
                GlobalFree(globalMem);
                CloseClipboard();
                return false;
            }
            memcpy(ptr, bytes.data(), bytes.size());
            GlobalUnlock(globalMem);

            if (SetClipboardData(CF_DIB, globalMem) == nullptr) {
                GlobalFree(globalMem);
                CloseClipboard();
                return false;
            }

            CloseClipboard();
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

bool HistoryPanel::ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* outBytes) {
    if (outBytes == nullptr || path.empty()) {
        return false;
    }

    std::ifstream input(path, std::ios::binary | std::ios::in);
    if (!input.is_open()) {
        return false;
    }

    outBytes->assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    return !outBytes->empty();
}

std::wstring HistoryPanel::FormatItemText(const ClipItem& item) const {
    std::wstring title;
    if (item.contentType == ContentType::Image) {
        title = L"[图片]";
    } else {
        title = item.contentText;
        if (title.size() > 48) {
            title.resize(48);
            title += L"...";
        }
    }

    const std::wstring typeText = item.contentType == ContentType::Image ? L"图片" : L"文本";
    const std::wstring meta = typeText + L" · " + std::to_wstring(item.textLength) + L"字";
    return title + L"    " + meta + L"    " + FormatTime(item.createdAt);
}

std::wstring HistoryPanel::FormatTime(uint64_t epochMs) const {
    if (epochMs == 0) {
        return L"--:--:--";
    }

    const std::time_t seconds = static_cast<std::time_t>(epochMs / 1000);
    std::tm localTm{};
    localtime_s(&localTm, &seconds);

    wchar_t buffer[32]{};
    wcsftime(buffer, 32, L"%H:%M:%S", &localTm);
    return buffer;
}
