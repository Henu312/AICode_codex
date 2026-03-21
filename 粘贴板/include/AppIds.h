#pragma once

#include <windows.h>

constexpr wchar_t kAppMutexName[] = L"ClipboardHistoryTool.Singleton.Mutex";
constexpr wchar_t kMessageWindowClassName[] = L"ClipboardHistoryTool.MessageWindow";

constexpr UINT kWMTrayIcon = WM_APP + 1;
constexpr UINT kHotKeyIdShowPanel = 1001;

constexpr UINT kCmdOpenHistory = 40001;
constexpr UINT kCmdPauseListener = 40002;
constexpr UINT kCmdClearHistory = 40003;
constexpr UINT kCmdOpenSettings = 40004;
constexpr UINT kCmdExitApp = 40005;
