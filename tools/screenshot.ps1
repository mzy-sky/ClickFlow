param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$Out,
    [int]$WaitMs = 1500,
    [string]$FileArg = ""
)

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win32Cap {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
}
"@

[Win32Cap]::SetProcessDPIAware() | Out-Null
if ($FileArg) {
    $p = Start-Process -FilePath $Exe -ArgumentList @("`"$FileArg`"") -PassThru
} else {
    $p = Start-Process -FilePath $Exe -PassThru
}
Start-Sleep -Milliseconds $WaitMs
$p.Refresh()
if ($p.HasExited) {
    Write-Output "EXITED code=$($p.ExitCode)"
    exit 1
}
$hwnd = $p.MainWindowHandle
if ($hwnd -eq [IntPtr]::Zero) {
    Write-Output "NO_WINDOW pid=$($p.Id)"
    exit 1
}
[Win32Cap]::ShowWindow($hwnd, 9) | Out-Null
[Win32Cap]::SetForegroundWindow($hwnd) | Out-Null
Start-Sleep -Milliseconds 500

$r = New-Object Win32Cap+RECT
[Win32Cap]::GetWindowRect($hwnd, [ref]$r) | Out-Null
$w = $r.Right - $r.Left
$h = $r.Bottom - $r.Top
$bmp = New-Object System.Drawing.Bitmap($w, $h)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($r.Left, $r.Top, 0, 0, $bmp.Size)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose()
$bmp.Dispose()
Write-Output "CAPTURED pid=$($p.Id) hwnd=$hwnd size=${w}x${h} rect=$($r.Left),$($r.Top),$($r.Right),$($r.Bottom) -> $Out"
