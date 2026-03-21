#include "ConfigModule.h"

#include <windows.h>

#include <string>

namespace {
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunName[] = L"ClipboardHistoryTool";
}

bool ConfigModule::Load(const std::wstring& iniPath) {
    iniPath_ = iniPath;

    hotKeyModifiers = std::stoul(ReadIniValue(iniPath_, L"HotKey", L"Modifiers", L"6"));
    hotKeyVk = std::stoul(ReadIniValue(iniPath_, L"HotKey", L"VirtualKey", L"86"));
    maxHistoryCount = std::stoi(ReadIniValue(iniPath_, L"General", L"MaxHistoryCount", L"500"));
    autoStart = ReadIniValue(iniPath_, L"General", L"AutoStart", L"0") == L"1";
    deduplication = ReadIniValue(iniPath_, L"General", L"Deduplication", L"1") == L"1";
    autoClosePanel = ReadIniValue(iniPath_, L"General", L"AutoClosePanel", L"0") == L"1";

    const std::wstring themeStr = ReadIniValue(iniPath_, L"General", L"Theme", L"Light");
    theme = (themeStr == L"Dark") ? ThemeType::Dark : ThemeType::Light;

    if (maxHistoryCount < 1) {
        maxHistoryCount = 500;
    }
    return true;
}

bool ConfigModule::Save() const {
    if (iniPath_.empty()) {
        return false;
    }

    const bool okGeneral =
        WriteIniValue(iniPath_, L"General", L"MaxHistoryCount", std::to_wstring(maxHistoryCount)) &&
        WriteIniValue(iniPath_, L"General", L"AutoStart", autoStart ? L"1" : L"0") &&
        WriteIniValue(iniPath_, L"General", L"Theme", theme == ThemeType::Dark ? L"Dark" : L"Light") &&
        WriteIniValue(iniPath_, L"General", L"Deduplication", deduplication ? L"1" : L"0") &&
        WriteIniValue(iniPath_, L"General", L"AutoClosePanel", autoClosePanel ? L"1" : L"0");

    const bool okHotKey =
        WriteIniValue(iniPath_, L"HotKey", L"Modifiers", std::to_wstring(hotKeyModifiers)) &&
        WriteIniValue(iniPath_, L"HotKey", L"VirtualKey", std::to_wstring(hotKeyVk));

    return okGeneral && okHotKey;
}

bool ConfigModule::SetAutoStart(bool enable) const {
    HKEY key = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &key);
    if (rc != ERROR_SUCCESS) {
        return false;
    }

    bool success = false;
    if (enable) {
        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        const DWORD bytes = static_cast<DWORD>((wcslen(exePath) + 1) * sizeof(wchar_t));
        rc = RegSetValueExW(
            key, kRunName, 0, REG_SZ, reinterpret_cast<const BYTE*>(exePath), bytes);
        success = (rc == ERROR_SUCCESS);
    } else {
        rc = RegDeleteValueW(key, kRunName);
        success = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND);
    }

    RegCloseKey(key);
    return success;
}

std::wstring ConfigModule::ReadIniValue(
    const std::wstring& iniPath,
    const std::wstring& section,
    const std::wstring& key,
    const std::wstring& defaultValue) {
    wchar_t buffer[256]{};
    GetPrivateProfileStringW(
        section.c_str(), key.c_str(), defaultValue.c_str(), buffer, 256, iniPath.c_str());
    return buffer;
}

bool ConfigModule::WriteIniValue(
    const std::wstring& iniPath,
    const std::wstring& section,
    const std::wstring& key,
    const std::wstring& value) {
    return WritePrivateProfileStringW(section.c_str(), key.c_str(), value.c_str(), iniPath.c_str()) ==
           TRUE;
}
