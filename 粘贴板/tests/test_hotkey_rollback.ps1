$ErrorActionPreference = 'Stop'

$workspace = 'D:\data\codex\粘贴板'
$exe = Join-Path $workspace 'build\Debug\ClipboardHistoryTool.exe'
$cfg = Join-Path $workspace 'build\Debug\config.ini'
$seedCfg = Join-Path $workspace 'config.ini'

if (-not (Test-Path $exe)) {
    throw "EXE_NOT_FOUND: $exe"
}
if (-not (Test-Path $seedCfg)) {
    throw "SEED_CONFIG_NOT_FOUND: $seedCfg"
}

Copy-Item $seedCfg $cfg -Force

function Set-IniValue([string]$path, [string]$key, [string]$value) {
    $lines = Get-Content $path
    $updated = $false
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -like "$key=*") {
            $lines[$i] = "$key=$value"
            $updated = $true
            break
        }
    }
    if (-not $updated) {
        $lines += "$key=$value"
    }
    Set-Content -Path $path -Value $lines -Encoding UTF8
}

# 设定一个稳定的旧快捷键：Ctrl+Shift+F12
$oldModifiers = 6
$oldVk = 123  # VK_F12
Set-IniValue $cfg 'Modifiers' $oldModifiers
Set-IniValue $cfg 'VirtualKey' $oldVk

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class Native {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)]
  public static extern IntPtr FindWindow(string lpClassName, string lpWindowName);

  [DllImport("user32.dll", CharSet=CharSet.Unicode)]
  public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr childAfter, string className, string window);

  [DllImport("user32.dll")]
  public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

  [DllImport("user32.dll")]
  public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);

  [DllImport("user32.dll")]
  public static extern IntPtr GetDlgItem(IntPtr hDlg, int nIDDlgItem);

  [DllImport("user32.dll")]
  public static extern bool RegisterHotKey(IntPtr hWnd, int id, uint fsModifiers, uint vk);

  [DllImport("user32.dll")]
  public static extern bool UnregisterHotKey(IntPtr hWnd, int id);
}
'@

function Parse-IniValue([string]$path, [string]$key) {
    $line = (Get-Content $path | Where-Object { $_ -like "$key=*" } | Select-Object -First 1)
    if (-not $line) { return $null }
    return ($line -split '=', 2)[1]
}

$app = $null
$occupiedId = 9102
$probeOldId = 9101
$newModifiers = 1   # MOD_ALT
$newVk = 116        # VK_F5

try {
    $app = Start-Process -FilePath $exe -PassThru
    Start-Sleep -Seconds 2

    # 验证旧快捷键被应用占用（当前线程注册应失败）
    $oldProbe = [Native]::RegisterHotKey([IntPtr]::Zero, $probeOldId, [uint32]$oldModifiers, [uint32]$oldVk)
    if ($oldProbe) {
        [void][Native]::UnregisterHotKey([IntPtr]::Zero, $probeOldId)
        throw 'BASELINE_FAIL: old hotkey not owned by app (cannot validate rollback).'
    }

    # 预占用新快捷键，确保应用保存新键时注册失败
    $occupied = [Native]::RegisterHotKey([IntPtr]::Zero, $occupiedId, [uint32]$newModifiers, [uint32]$newVk)
    if (-not $occupied) {
        throw 'PREEMPT_FAIL: cannot occupy target new hotkey.'
    }

    $msgWnd = [Native]::FindWindow('ClipboardHistoryTool.MessageWindow', $null)
    if ($msgWnd -eq [IntPtr]::Zero) {
        throw 'MSG_WINDOW_NOT_FOUND'
    }

    # 打开设置窗口
    [void][Native]::SendMessage($msgWnd, 0x0111, [IntPtr]40004, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 400
    $settingsWnd = [Native]::FindWindow('ClipboardHistoryTool.SettingsWindow', $null)
    if ($settingsWnd -eq [IntPtr]::Zero) {
        throw 'SETTINGS_WINDOW_NOT_FOUND'
    }

    # 设置为 Alt + F5
    $cmbMod = [Native]::GetDlgItem($settingsWnd, 7004)
    $cmbKey = [Native]::GetDlgItem($settingsWnd, 7005)
    $btnSave = [Native]::GetDlgItem($settingsWnd, 7006)
    if ($cmbMod -eq [IntPtr]::Zero -or $cmbKey -eq [IntPtr]::Zero -or $btnSave -eq [IntPtr]::Zero) {
        throw 'SETTINGS_CONTROL_NOT_FOUND'
    }

    # CB_SETCURSEL
    [void][Native]::SendMessage($cmbMod, 0x014E, [IntPtr]1, [IntPtr]::Zero)   # Alt
    [void][Native]::SendMessage($cmbKey, 0x014E, [IntPtr]30, [IntPtr]::Zero)   # F5 (A-Z 26 + F5偏移4)

    # 点击保存（异步，避免被失败弹窗阻塞）
    [void][Native]::PostMessage($btnSave, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) # BM_CLICK

    # 关闭“保存失败”弹窗
    $dialogClosed = $false
    for ($i = 0; $i -lt 30; $i++) {
        $dlg = [Native]::FindWindow('#32770', '保存失败')
        if ($dlg -ne [IntPtr]::Zero) {
            $okBtn = [Native]::GetDlgItem($dlg, 1) # IDOK
            if ($okBtn -ne [IntPtr]::Zero) {
                [void][Native]::SendMessage($okBtn, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
            }
            $dialogClosed = $true
            break
        }
        Start-Sleep -Milliseconds 150
    }

    Start-Sleep -Milliseconds 500

    $savedMod = Parse-IniValue $cfg 'Modifiers'
    $savedVk = Parse-IniValue $cfg 'VirtualKey'

    # 再次探测旧快捷键：若仍无法注册，说明应用仍持有旧键（回退成功）
    $oldProbeAfter = [Native]::RegisterHotKey([IntPtr]::Zero, $probeOldId, [uint32]$oldModifiers, [uint32]$oldVk)
    if ($oldProbeAfter) {
        [void][Native]::UnregisterHotKey([IntPtr]::Zero, $probeOldId)
        throw "ROLLBACK_FAIL: old hotkey released unexpectedly. saved Modifiers=$savedMod VirtualKey=$savedVk"
    }

    if ($savedMod -ne "$oldModifiers" -or $savedVk -ne "$oldVk") {
        throw "ROLLBACK_FAIL: config changed unexpectedly. saved Modifiers=$savedMod VirtualKey=$savedVk"
    }

    if (-not $dialogClosed) {
        throw 'ROLLBACK_FAIL: expected failure dialog not observed.'
    }

    Write-Output 'PASS: hotkey rollback works when RegisterHotKey fails.'
    Write-Output "CONFIG: Modifiers=$savedMod VirtualKey=$savedVk"
}
finally {
    [void][Native]::UnregisterHotKey([IntPtr]::Zero, $occupiedId)
    [void][Native]::UnregisterHotKey([IntPtr]::Zero, $probeOldId)
    if ($app -and (Get-Process -Id $app.Id -ErrorAction SilentlyContinue)) {
        Stop-Process -Id $app.Id -Force
    }
}
