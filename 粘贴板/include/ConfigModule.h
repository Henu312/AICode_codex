#pragma once

#include "Models.h"

#include <windows.h>

#include <string>

class ConfigModule {
public:
    bool Load(const std::wstring& iniPath);
    bool Save() const;

    bool SetAutoStart(bool enable) const;

    UINT hotKeyModifiers = MOD_CONTROL | MOD_SHIFT;
    UINT hotKeyVk = 'V';
    int maxHistoryCount = 500;
    bool autoStart = false;
    ThemeType theme = ThemeType::Light;
    bool deduplication = true;
    bool autoClosePanel = false;

private:
    std::wstring iniPath_;

    static std::wstring ReadIniValue(
        const std::wstring& iniPath,
        const std::wstring& section,
        const std::wstring& key,
        const std::wstring& defaultValue);
    static bool WriteIniValue(
        const std::wstring& iniPath,
        const std::wstring& section,
        const std::wstring& key,
        const std::wstring& value);
};
