param([Parameter(Mandatory)][int]$ProcessId)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PanelCheck {
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string name,string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr handle,out uint pid);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr handle,IntPtr target,uint flags);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr handle, out Rect rect);
    [StructLayout(LayoutKind.Sequential)] public struct Rect {public int x,y,w,h;}
}
'@
$process = Get-Process -Id $ProcessId

$panel = [PanelCheck]::FindWindow("SideStage.Panel","窗翎 · PanePlume")
[uint32]$ownerPid = 0
[void][PanelCheck]::GetWindowThreadProcessId($panel,[ref]$ownerPid)
if ($process.Name -ne "PanePlume" -or !$panel -or $ownerPid -ne $ProcessId) {
    throw 'PanePlume settings must be open'
}
$old = [PanelCheck]::SetThreadDpiAwarenessContext([IntPtr](-4))
try {
    $rect = New-Object PanelCheck+Rect
    if (![PanelCheck]::GetClientRect($panel,[ref]$rect)) {throw 'Missing panel'}
    $bitmap = [Drawing.Bitmap]::new($rect.w,$rect.h,[Drawing.Imaging.PixelFormat]::Format32bppRgb)
    $g = [Drawing.Graphics]::FromImage($bitmap)
    $dc = $g.GetHdc()
    $ok = [PanelCheck]::PrintWindow($panel,$dc,3)
    $g.ReleaseHdc($dc)
    $g.Dispose()
    if (!$ok) {throw 'Cannot render settings'}
    $bitmap.Save((Join-Path $PSScriptRoot '..\build\settings.png'),[Drawing.Imaging.ImageFormat]::Png)
    $bitmap.Dispose()
} finally {
    [void][PanelCheck]::SetThreadDpiAwarenessContext($old)
}
