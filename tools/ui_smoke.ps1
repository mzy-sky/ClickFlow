# UI smoke test: drives the real ClickFlow.exe (config load -> F6 hotkey ->
# countdown -> worker thread -> SendInput typing -> RichEdit text).
# Usage: powershell -ExecutionPolicy Bypass -File tools\ui_smoke.ps1 -Exe dist\ClickFlow.exe -HostExe <ClickFlowUiHost.exe>
param(
    [string]$Exe = "",
    [string]$HostExe = "",
    [int]$LifetimeMs = 18000
)

$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot "..\dist\ClickFlow.exe" }
if (-not $HostExe) { $HostExe = Join-Path $PSScriptRoot "..\dist\ClickFlowUiHost.exe" }
$Exe = (Resolve-Path $Exe).Path
$HostExe = (Resolve-Path $HostExe).Path

Add-Type -Namespace ClickFlowSmoke -Name Native -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, UIntPtr wParam, IntPtr lParam);
"@

$work = Join-Path $env:TEMP ("clickflow_ui_smoke_" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $work | Out-Null
$coordsFile = Join-Path $work "coords.txt"
$resultFile = Join-Path $work "result.txt"
$configPath = Join-Path $env:APPDATA "ClickFlow\config.ini"
$configBackup = Join-Path $work "config.backup.ini"
$hadConfig = Test-Path $configPath
if ($hadConfig) { Copy-Item -Path $configPath -Destination $configBackup -Force }

function Stop-ClickFlow {
    Get-Process -Name ClickFlow -ErrorAction SilentlyContinue | Stop-Process -Force
}

function To-HexString([string]$s) {
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($s)
    return "hex:" + (($bytes | ForEach-Object { $_.ToString("x2") }) -join "")
}

$expectedBuilder = New-Object System.Text.StringBuilder
foreach ($cp in 0x4F60, 0x597D, 0xFF0C) { [void]$expectedBuilder.Append([char]$cp) }
[void]$expectedBuilder.Append("ClickFlow UI ")
foreach ($cp in 0x6D4B, 0x8BD5) { [void]$expectedBuilder.Append([char]$cp) }
[void]$expectedBuilder.Append(" ")
[void]$expectedBuilder.Append([char]0xD83D)
[void]$expectedBuilder.Append([char]0xDE80)
$expected = $expectedBuilder.ToString()
$escaped = -join ($expected.ToCharArray() | ForEach-Object {
    if ([int]$_ -ge 0x20 -and [int]$_ -lt 0x7F) { [string]$_ } else { "\u{0:X4}" -f [int]$_ }
})
Write-Host "expected text: $escaped"

$passed = $false
$hostProc = $null
try {
    Stop-ClickFlow

    # 1. Start the helper window and wait for its edit coordinates.
    $hostProc = Start-Process -FilePath $HostExe -ArgumentList @("`"$coordsFile`"", "`"$resultFile`"", "$LifetimeMs") -PassThru
    $deadline = (Get-Date).AddSeconds(6)
    while (-not (Test-Path $coordsFile) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 50 }
    if (-not (Test-Path $coordsFile)) { throw "helper window did not write coordinates" }
    Start-Sleep -Milliseconds 100
    $parts = (Get-Content -Path $coordsFile -Raw).Trim() -split "\s+"
    $x = [int]$parts[0]
    $y = [int]$parts[1]
    Write-Host "edit center: ($x, $y)"

    # 2. Write a config: click the edit, then type Chinese + ASCII + emoji.
    $text = $expected
    $lines = @(
        "version=1",
        "loop_count=1",
        "loop_interval_ms=200",
        "start_delay_sec=1",
        "minimize_on_start=1",
        "step_count=2",
        "step.0.type=0",
        "step.0.x=$x",
        "step.0.y=$y",
        "step.0.duration=500",
        "step.0.wait=150",
        "step.0.enabled=1",
        "step.0.key=hex:",
        "step.0.text=hex:",
        "step.1.type=5",
        "step.1.x=0",
        "step.1.y=0",
        "step.1.duration=500",
        "step.1.wait=0",
        "step.1.enabled=1",
        "step.1.key=hex:",
        "step.1.text=$(To-HexString $text)"
    )
    $configDir = Split-Path -Path $configPath -Parent
    if (-not (Test-Path $configDir)) { New-Item -ItemType Directory -Path $configDir | Out-Null }
    [System.IO.File]::WriteAllLines($configPath, $lines, (New-Object System.Text.UTF8Encoding($true)))

    # 3. Launch ClickFlow and deliver the same WM_HOTKEY message that the
    #    registered F6 global hotkey produces (HOTKEY_F6 = 1, VK_F6 = 0x74).
    #    Synthetic keybd_event input does not reliably trigger RegisterHotKey
    #    hotkeys, so the message is posted directly to the app window.
    $appProc = Start-Process -FilePath $Exe -PassThru
    Start-Sleep -Milliseconds 1500
    $appProc.Refresh()
    if ($appProc.MainWindowHandle -eq [IntPtr]::Zero) { throw "ClickFlow main window not found" }
    Write-Host "posting WM_HOTKEY (F6 start)..."
    $hwnd = [IntPtr]$appProc.MainWindowHandle
    $posted = [ClickFlowSmoke.Native]::PostMessage($hwnd, 0x0312, [UIntPtr]::new(1), [IntPtr]((0x74 -shl 16) -bor 0x40))
    if (-not $posted) { throw "PostMessage WM_HOTKEY failed" }

    # 4. Wait for the helper to finish and report the edit text.
    if (-not $hostProc.WaitForExit(25000)) { throw "helper window did not exit in time" }
    $actual = [System.IO.File]::ReadAllText($resultFile, [System.Text.Encoding]::UTF8)
    $actualEscaped = -join ($actual.ToCharArray() | ForEach-Object {
        if ([int]$_ -ge 0x20 -and [int]$_ -lt 0x7F) { [string]$_ } else { "\u{0:X4}" -f [int]$_ }
    })
    Write-Host "actual text  : $actualEscaped"
    $passed = ($actual -ceq $expected)
    if ($passed) { Write-Host "UI SMOKE TEST PASSED" } else { Write-Host "UI SMOKE TEST FAILED" }
    if ($appProc -and -not $appProc.HasExited) {
        $appProc.Refresh()
        Write-Host ("ClickFlow window title: " + $appProc.MainWindowTitle)
    }
}
catch {
    Write-Host ("ERROR: " + $_.Exception.Message)
}
finally {
    Stop-ClickFlow
    if ($hostProc -and -not $hostProc.HasExited) {
        try { $hostProc.Kill() } catch { }
    }
    Start-Sleep -Milliseconds 300
    if ($hadConfig) {
        Copy-Item -Path $configBackup -Destination $configPath -Force
    } else {
        Remove-Item -Path $configPath -Force -ErrorAction SilentlyContinue
    }
    Remove-Item -Path $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($passed) { exit 0 } else { exit 1 }
