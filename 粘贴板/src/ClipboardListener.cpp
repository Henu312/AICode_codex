#include "ClipboardListener.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <utility>

namespace {
uint64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}
}

bool ClipboardListener::Start(HWND hWnd) {
    hWnd_ = hWnd;
    return AddClipboardFormatListener(hWnd_) == TRUE;
}

void ClipboardListener::Stop() {
    if (hWnd_ != nullptr) {
        RemoveClipboardFormatListener(hWnd_);
    }
}

void ClipboardListener::OnClipboardUpdate() {
    if (ignoreNext_) {
        ignoreNext_ = false;
        return;
    }

    std::optional<ClipItem> item;
    if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        item = ReadText();
    } else if (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_BITMAP)) {
        item = ReadImage();
    }

    if (item.has_value() && item->hash != 0) {
        if (item->hash == lastCapturedHash_) {
            return;
        }
    }

    if (item.has_value() && onItemCaptured_) {
        onItemCaptured_(*item);
        lastCapturedHash_ = item->hash;
    }
}

void ClipboardListener::SetIgnoreNextChange(bool ignore) {
    ignoreNext_ = ignore;
}

void ClipboardListener::SetOnItemCaptured(std::function<void(const ClipItem&)> callback) {
    onItemCaptured_ = std::move(callback);
}

void ClipboardListener::SetImageCacheDirectory(std::wstring cacheDir) {
    imageCacheDir_ = std::move(cacheDir);
}

std::optional<ClipItem> ClipboardListener::ReadText() {
    if (!OpenClipboardWithRetry(hWnd_)) {
        return std::nullopt;
    }

    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (data == nullptr) {
        CloseClipboard();
        return std::nullopt;
    }

    const wchar_t* text = static_cast<const wchar_t*>(GlobalLock(data));
    if (text == nullptr) {
        CloseClipboard();
        return std::nullopt;
    }

    std::wstring content(text);
    GlobalUnlock(data);
    CloseClipboard();

    ClipItem item;
    item.contentType = ContentType::Text;
    item.contentText = content;
    item.textLength = static_cast<uint32_t>(content.size());
    item.createdAt = NowMs();
    item.hash = HashBytes(
        reinterpret_cast<const uint8_t*>(content.data()),
        content.size() * sizeof(wchar_t));
    return item;
}

std::optional<ClipItem> ClipboardListener::ReadImage() {
    if (!OpenClipboardWithRetry(hWnd_)) {
        return std::nullopt;
    }

    HANDLE dib = GetClipboardData(CF_DIB);
    HBITMAP bitmap = nullptr;
    if (dib == nullptr && IsClipboardFormatAvailable(CF_BITMAP)) {
        bitmap = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
    }
    if (dib == nullptr && bitmap == nullptr) {
        CloseClipboard();
        return std::nullopt;
    }

    std::vector<uint8_t> dibBytes;
    if (dib != nullptr) {
        void* ptr = GlobalLock(dib);
        const SIZE_T bytes = ptr == nullptr ? 0 : GlobalSize(dib);
        if (ptr != nullptr && bytes > 0) {
            const auto* begin = static_cast<const uint8_t*>(ptr);
            dibBytes.assign(begin, begin + static_cast<size_t>(bytes));
            GlobalUnlock(dib);
        }
    } else if (bitmap != nullptr) {
        ConvertBitmapToDib(bitmap, &dibBytes);
    }

    ClipItem item;
    item.contentType = ContentType::Image;
    item.contentText = L"[图片]";
    item.textLength = 0;
    item.createdAt = NowMs();
    if (!dibBytes.empty()) {
        item.hash = HashBytes(dibBytes.data(), dibBytes.size());
        if (item.hash == lastCapturedHash_) {
            CloseClipboard();
            return std::nullopt;
        }
        std::wstring savedPath;
        if (SaveImageCacheFile(dibBytes, item.createdAt, item.hash, &savedPath)) {
            item.imagePath = savedPath;
        }
    }
    CloseClipboard();

    if (item.hash == 0 || item.imagePath.empty()) {
        return std::nullopt;
    }
    return item;
}

bool ClipboardListener::OpenClipboardWithRetry(HWND hWnd, int maxRetries, int intervalMs) {
    for (int i = 0; i < maxRetries; ++i) {
        if (OpenClipboard(hWnd) == TRUE) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
    }
    return false;
}

bool ClipboardListener::SaveImageCacheFile(
    const std::vector<uint8_t>& dibBytes,
    uint64_t createdAt,
    uint32_t hash,
    std::wstring* outPath) {
    if (dibBytes.empty() || outPath == nullptr) {
        return false;
    }

    std::filesystem::path cacheDir =
        imageCacheDir_.empty() ? std::filesystem::path(L".\\data\\images")
                               : std::filesystem::path(imageCacheDir_);
    std::error_code ec;
    std::filesystem::create_directories(cacheDir, ec);

    std::wstringstream name;
    name << L"img_" << createdAt << L"_" << hash << L".dib";
    const std::filesystem::path filePath = cacheDir / name.str();

    std::ofstream output(filePath, std::ios::binary | std::ios::out);
    if (!output.is_open()) {
        return false;
    }

    output.write(reinterpret_cast<const char*>(dibBytes.data()), static_cast<std::streamsize>(dibBytes.size()));
    output.close();
    if (!output.good()) {
        return false;
    }

    *outPath = filePath.wstring();
    return true;
}

bool ClipboardListener::ConvertBitmapToDib(HBITMAP bitmap, std::vector<uint8_t>* dibBytes) {
    if (bitmap == nullptr || dibBytes == nullptr) {
        return false;
    }

    BITMAP bm{};
    if (GetObjectW(bitmap, sizeof(bm), &bm) == 0 || bm.bmWidth <= 0 || bm.bmHeight == 0) {
        return false;
    }

    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = bm.bmWidth;
    bi.biHeight = bm.bmHeight;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;

    const int bytesPerLine = ((bi.biWidth * bi.biBitCount + 31) / 32) * 4;
    const int imageBytes = bytesPerLine * std::abs(bi.biHeight);
    if (imageBytes <= 0) {
        return false;
    }
    bi.biSizeImage = static_cast<DWORD>(imageBytes);

    dibBytes->assign(sizeof(BITMAPINFOHEADER) + imageBytes, 0);
    memcpy(dibBytes->data(), &bi, sizeof(BITMAPINFOHEADER));

    auto* bits = dibBytes->data() + sizeof(BITMAPINFOHEADER);
    HDC screenDc = GetDC(nullptr);
    if (screenDc == nullptr) {
        return false;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader = bi;
    const int scanLines = GetDIBits(
        screenDc,
        bitmap,
        0,
        static_cast<UINT>(std::abs(bi.biHeight)),
        bits,
        &bmi,
        DIB_RGB_COLORS);
    ReleaseDC(nullptr, screenDc);

    if (scanLines == 0) {
        dibBytes->clear();
        return false;
    }
    return true;
}

uint32_t ClipboardListener::HashBytes(const uint8_t* data, size_t size) {
    constexpr uint32_t kFnvOffset = 2166136261u;
    constexpr uint32_t kFnvPrime = 16777619u;

    uint32_t hash = kFnvOffset;
    for (size_t i = 0; i < size; ++i) {
        hash ^= data[i];
        hash *= kFnvPrime;
    }
    return hash;
}
