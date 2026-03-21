$ErrorActionPreference = 'Stop'

$workspace = 'D:\data\codex\粘贴板'
$exe = Join-Path $workspace 'build\Debug\ClipboardHistoryTool.exe'
$cfg = Join-Path $workspace 'build\Debug\config.ini'
$seedCfg = Join-Path $workspace 'config.ini'
$db = Join-Path $workspace 'build\Debug\data\clipboard.db'
$imgDir = Join-Path $workspace 'build\Debug\data\images'
$sqlite = 'D:\devSoft\sqlite-tools-win-x64-3510100\sqlite3.exe'
$tmpDb = 'D:\data\codex\clipboard_tmp.db'
$runReg = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$runName = 'ClipboardHistoryTool'

if (-not (Test-Path $exe)) { throw "EXE_NOT_FOUND: $exe" }
if (-not (Test-Path $seedCfg)) { throw "SEED_CONFIG_NOT_FOUND: $seedCfg" }
if (-not (Test-Path $sqlite)) { throw "SQLITE_NOT_FOUND: $sqlite" }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class NativeFinal {
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls, string title);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr childAfter, string cls, string title);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr hDlg, int id);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr hWnd, uint msg, IntPtr wParam, string lParam);
  [DllImport("user32.dll")] [return: MarshalAs(UnmanagedType.Bool)] public static extern bool IsWindowVisible(IntPtr hWnd);
}
'@

function Get-IniValue([string]$path, [string]$key) {
    $line = Get-Content $path | Where-Object { $_ -like "$key=*" } | Select-Object -First 1
    if (-not $line) { return $null }
    return ($line -split '=',2)[1]
}

function Wait-Window([string]$className, [int]$timeoutMs = 4000) {
    $spent = 0
    while ($spent -lt $timeoutMs) {
        $h = [NativeFinal]::FindWindow($className, $null)
        if ($h -ne [IntPtr]::Zero) { return $h }
        Start-Sleep -Milliseconds 100
        $spent += 100
    }
    return [IntPtr]::Zero
}

function Assert([bool]$cond, [string]$msg) {
    if (-not $cond) { throw $msg }
}

$oldRunValue = $null
$oldRunExists = $false
$app = $null

try {
    Get-Process -Name ClipboardHistoryTool -ErrorAction SilentlyContinue | Stop-Process -Force

    # 备份注册表状态
    $regItem = Get-ItemProperty -Path $runReg -ErrorAction SilentlyContinue
    if ($regItem -and ($regItem.PSObject.Properties.Name -contains $runName)) {
        $oldRunExists = $true
        $oldRunValue = $regItem.$runName
    }

    Copy-Item $seedCfg $cfg -Force
    if (Test-Path $db) { Remove-Item $db -Force }
    if (Test-Path $imgDir) { Remove-Item $imgDir -Recurse -Force }

    $app = Start-Process -FilePath $exe -PassThru
    Start-Sleep -Seconds 2

    $msgWnd = Wait-Window 'ClipboardHistoryTool.MessageWindow' 3000
    Assert ($msgWnd -ne [IntPtr]::Zero) 'MSG_WINDOW_NOT_FOUND'

    # 监听链路：写入文本 + 图片
    Set-Clipboard -Value 'final-A'
    Start-Sleep -Milliseconds 300
    Set-Clipboard -Value 'final-B'
    Start-Sleep -Milliseconds 300
    Set-Clipboard -Value 'final-C'
    Start-Sleep -Milliseconds 300

    $imgSetOutput = & 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe' -STA -Command 'Add-Type -AssemblyName System.Drawing; Add-Type -AssemblyName System.Windows.Forms; $ok=$false; for($i=0;$i -lt 15 -and -not $ok;$i++){ try{ $bmp=New-Object System.Drawing.Bitmap 10,10; $g=[System.Drawing.Graphics]::FromImage($bmp); $g.Clear([System.Drawing.Color]::RoyalBlue); [System.Windows.Forms.Clipboard]::SetImage($bmp); $g.Dispose(); $bmp.Dispose(); $ok=$true } catch { Start-Sleep -Milliseconds 150 } }; if($ok){ "SET_IMAGE_OK" } else { "SET_IMAGE_FAIL" }'
    Assert ($imgSetOutput -match 'SET_IMAGE_OK') 'SET_IMAGE_FAILED'
    Start-Sleep -Milliseconds 600

    Assert (Test-Path $db) 'DB_NOT_CREATED'
    Assert (Test-Path $imgDir) 'IMAGE_CACHE_DIR_NOT_CREATED'
    $imgCount = (Get-ChildItem -Path $imgDir -File -ErrorAction SilentlyContinue).Count
    Assert ($imgCount -ge 1) 'IMAGE_CACHE_NOT_WRITTEN'

    # 打开历史面板，验证复制与删除
    [void][NativeFinal]::SendMessage($msgWnd, 0x0111, [IntPtr]40001, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 300
    $histWnd = Wait-Window 'ClipboardHistoryTool.HistoryPanel' 3000
    Assert ($histWnd -ne [IntPtr]::Zero) 'HISTORY_WINDOW_NOT_FOUND'
    Assert ([NativeFinal]::IsWindowVisible($histWnd)) 'HISTORY_WINDOW_NOT_VISIBLE'

    $list = [NativeFinal]::FindWindowEx($histWnd, [IntPtr]::Zero, 'ListBox', $null)
    Assert ($list -ne [IntPtr]::Zero) 'HISTORY_LIST_NOT_FOUND'

    Copy-Item $db $tmpDb -Force
    $countBefore = [int](& $sqlite $tmpDb "SELECT COUNT(*) FROM clip_history;")
    Assert ($countBefore -ge 3) "HISTORY_COUNT_TOO_SMALL:$countBefore"

    [void][NativeFinal]::SendMessage($list, 0x0186, [IntPtr]1, [IntPtr]::Zero) # LB_SETCURSEL
    [void][NativeFinal]::PostMessage($list, 0x0100, [IntPtr]13, [IntPtr]::Zero) # VK_RETURN
    Start-Sleep -Milliseconds 400
    $clipText = Get-Clipboard
    Assert (-not [string]::IsNullOrWhiteSpace($clipText)) 'COPY_BY_ENTER_FAILED'

    Copy-Item $db $tmpDb -Force
    $countAfterCopy = [int](& $sqlite $tmpDb "SELECT COUNT(*) FROM clip_history;")
    Assert ($countAfterCopy -eq $countBefore) "IGNORE_NEXT_NOT_EFFECTIVE:$countBefore->$countAfterCopy"

    [void][NativeFinal]::SendMessage($list, 0x0186, [IntPtr]0, [IntPtr]::Zero)
    [void][NativeFinal]::PostMessage($list, 0x0100, [IntPtr]46, [IntPtr]::Zero) # VK_DELETE
    Start-Sleep -Milliseconds 500
    Copy-Item $db $tmpDb -Force
    $countAfterDelete = [int](& $sqlite $tmpDb "SELECT COUNT(*) FROM clip_history;")
    Assert ($countAfterDelete -eq ($countBefore - 1)) "DELETE_NOT_EFFECTIVE:$countBefore->$countAfterDelete"

    # 打开设置窗口，验证与历史面板共存
    [void][NativeFinal]::SendMessage($msgWnd, 0x0111, [IntPtr]40004, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 350
    $settingsWnd = Wait-Window 'ClipboardHistoryTool.SettingsWindow' 3000
    Assert ($settingsWnd -ne [IntPtr]::Zero) 'SETTINGS_WINDOW_NOT_FOUND'
    Assert ([NativeFinal]::IsWindowVisible($settingsWnd)) 'SETTINGS_WINDOW_NOT_VISIBLE'
    Assert ([NativeFinal]::IsWindowVisible($histWnd)) 'HISTORY_SHOULD_KEEP_VISIBLE_WHILE_SETTINGS_OPEN'

    # 保存设置：开启开机启动、最大条数=1、主题Dark、快捷键 Alt+F5
    $chkAuto = [NativeFinal]::GetDlgItem($settingsWnd, 7001)
    $editMax = [NativeFinal]::GetDlgItem($settingsWnd, 7002)
    $cmbTheme = [NativeFinal]::GetDlgItem($settingsWnd, 7003)
    $cmbMod = [NativeFinal]::GetDlgItem($settingsWnd, 7004)
    $cmbKey = [NativeFinal]::GetDlgItem($settingsWnd, 7005)
    $btnSave = [NativeFinal]::GetDlgItem($settingsWnd, 7006)
    Assert ($chkAuto -ne [IntPtr]::Zero -and $editMax -ne [IntPtr]::Zero -and $cmbTheme -ne [IntPtr]::Zero -and $cmbMod -ne [IntPtr]::Zero -and $cmbKey -ne [IntPtr]::Zero -and $btnSave -ne [IntPtr]::Zero) 'SETTINGS_CONTROLS_NOT_FOUND'

    [void][NativeFinal]::SendMessage($chkAuto, 0x00F1, [IntPtr]1, [IntPtr]::Zero) # BM_SETCHECK=BST_CHECKED
    [void][NativeFinal]::SendMessage($editMax, 0x000C, [IntPtr]::Zero, '1')      # WM_SETTEXT
    [void][NativeFinal]::SendMessage($cmbTheme, 0x014E, [IntPtr]1, [IntPtr]::Zero) # Dark
    [void][NativeFinal]::SendMessage($cmbMod, 0x014E, [IntPtr]1, [IntPtr]::Zero)   # Alt
    [void][NativeFinal]::SendMessage($cmbKey, 0x014E, [IntPtr]30, [IntPtr]::Zero)  # F5
    [void][NativeFinal]::SendMessage($btnSave, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 900

    $maxSaved = Get-IniValue $cfg 'MaxHistoryCount'
    $themeSaved = Get-IniValue $cfg 'Theme'
    $modSaved = Get-IniValue $cfg 'Modifiers'
    $vkSaved = Get-IniValue $cfg 'VirtualKey'
    Assert ($maxSaved -eq '1') "MAX_HISTORY_NOT_SAVED:$maxSaved"
    Assert ($themeSaved -eq 'Dark') "THEME_NOT_SAVED:$themeSaved"
    Assert ($modSaved -eq '1' -and $vkSaved -eq '116') "HOTKEY_NOT_SAVED:$modSaved/$vkSaved"

    Copy-Item $db $tmpDb -Force
    $countAfterTrim = [int](& $sqlite $tmpDb "SELECT COUNT(*) FROM clip_history;")
    Assert ($countAfterTrim -eq 1) "TRIM_NOT_EFFECTIVE:$countAfterTrim"

    $runItem = Get-ItemProperty -Path $runReg -ErrorAction SilentlyContinue
    $autoStartWritten = $runItem -and ($runItem.PSObject.Properties.Name -contains $runName) -and (-not [string]::IsNullOrWhiteSpace($runItem.$runName))
    Assert ($autoStartWritten) 'AUTOSTART_REGISTRY_NOT_WRITTEN'

    # 再次打开设置，关闭开机启动并保存，避免副作用
    [void][NativeFinal]::SendMessage($msgWnd, 0x0111, [IntPtr]40004, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 350
    $settingsWnd2 = Wait-Window 'ClipboardHistoryTool.SettingsWindow' 3000
    Assert ($settingsWnd2 -ne [IntPtr]::Zero) 'SETTINGS_WINDOW_NOT_FOUND_ON_SECOND_OPEN'
    $chkAuto2 = [NativeFinal]::GetDlgItem($settingsWnd2, 7001)
    $btnSave2 = [NativeFinal]::GetDlgItem($settingsWnd2, 7006)
    [void][NativeFinal]::SendMessage($chkAuto2, 0x00F1, [IntPtr]0, [IntPtr]::Zero) # unchecked
    [void][NativeFinal]::SendMessage($btnSave2, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
    Start-Sleep -Milliseconds 700
    $runItem2 = Get-ItemProperty -Path $runReg -ErrorAction SilentlyContinue
    $autoStartStillExists = $runItem2 -and ($runItem2.PSObject.Properties.Name -contains $runName)
    Assert (-not $autoStartStillExists) 'AUTOSTART_REGISTRY_NOT_REMOVED'

    Write-Output 'PASS: final acceptance checks passed.'
    Write-Output "COUNTS: before=$countBefore afterCopy=$countAfterCopy afterDelete=$countAfterDelete afterTrim=$countAfterTrim"
    Write-Output "CONFIG: MaxHistory=$maxSaved Theme=$themeSaved HotKey=$modSaved/$vkSaved"
}
finally {
    if (Test-Path $tmpDb) { Remove-Item $tmpDb -Force }
    if ($app -and (Get-Process -Id $app.Id -ErrorAction SilentlyContinue)) {
        Stop-Process -Id $app.Id -Force
    }

    # 恢复注册表原状态
    if ($oldRunExists) {
        New-Item -Path $runReg -ErrorAction SilentlyContinue | Out-Null
        Set-ItemProperty -Path $runReg -Name $runName -Value $oldRunValue -Type String
    } else {
        Remove-ItemProperty -Path $runReg -Name $runName -ErrorAction SilentlyContinue
    }
}
