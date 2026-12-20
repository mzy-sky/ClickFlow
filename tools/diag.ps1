Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class DpiDiag {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern uint GetDpiForSystem();
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hWnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT r);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("shcore.dll")] public static extern int GetProcessDpiAwareness(IntPtr hProcess, out int awareness);
}
"@
[DpiDiag]::SetProcessDPIAware() | Out-Null
Write-Output "Screen bounds: $([System.Windows.Forms.Screen]::PrimaryScreen.Bounds)"
Write-Output "WorkingArea: $([System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea)"
Write-Output "System DPI (after SetProcessDPIAware): $([DpiDiag]::GetDpiForSystem())"
$p = Get-Process -Name ClickFlow -ErrorAction SilentlyContinue
if ($p) {
    foreach ($proc in $p) {
        $h = $proc.MainWindowHandle
        $r = New-Object DpiDiag+RECT
        [DpiDiag]::GetWindowRect($h, [ref]$r) | Out-Null
        $aw = 99
        [DpiDiag]::GetProcessDpiAwareness($proc.Handle, [ref]$aw) | Out-Null
        Write-Output "pid=$($proc.Id) hwnd=$h dpiWindow=$([DpiDiag]::GetDpiForWindow($h)) aw=$aw rect=$($r.Left),$($r.Top),$($r.Right),$($r.Bottom)"
    }
} else {
    Write-Output "ClickFlow not running"
}
