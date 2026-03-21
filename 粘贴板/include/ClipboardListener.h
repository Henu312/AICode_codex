#pragma once

#include "Models.h"

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

class ClipboardListener {
public:
    bool Start(HWND hWnd);
    void Stop();
    void OnClipboardUpdate();

    void SetIgnoreNextChange(bool ignore);
    void SetOnItemCaptured(std::function<void(const ClipItem&)> callback);
    void SetImageCacheDirectory(std::wstring cacheDir);

private:
    HWND hWnd_ = nullptr;
    bool ignoreNext_ = false;
    std::function<void(const ClipItem&)> onItemCaptured_;
    std::wstring imageCacheDir_;
    uint32_t lastCapturedHash_ = 0;

    std::optional<ClipItem> ReadText();
    std::optional<ClipItem> ReadImage();
    bool OpenClipboardWithRetry(HWND hWnd, int maxRetries = 3, int intervalMs = 100);
    static uint32_t HashBytes(const uint8_t* data, size_t size);
    bool SaveImageCacheFile(const std::vector<uint8_t>& dibBytes, uint64_t createdAt, uint32_t hash, std::wstring* outPath);
    static bool ConvertBitmapToDib(HBITMAP bitmap, std::vector<uint8_t>* dibBytes);
};
