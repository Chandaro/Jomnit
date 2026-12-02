# Captures the MotoFallSim game window into a contact sheet: .\snap.ps1 -Out shot.png -Frames 4 -GapMs 2500
param([string]$Out = "$PSScriptRoot\..\shot.png", [int]$Frames = 4, [int]$GapMs = 2500)
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class SnapW { [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int c); }
"@
$p = Get-Process UnrealEditor | Where-Object { $_.MainWindowTitle -like "*PCD3D*" } | Select-Object -First 1
$h = $p.MainWindowHandle; [SnapW]::ShowWindow($h, 9) | Out-Null; [SnapW]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 500
$r = New-Object SnapW+R; [SnapW]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.Rt - $r.L; $hh = $r.B - $r.T
$cols = [Math]::Min(2, $Frames); $rows = [Math]::Ceiling($Frames / $cols)
$tw = [int]($w / $cols); $th = [int]($hh / $cols)
$sheet = New-Object Drawing.Bitmap ($tw * $cols), ($th * $rows)
$gs = [Drawing.Graphics]::FromImage($sheet)
for ($i = 0; $i -lt $Frames; $i++) {
    if ($i -gt 0) { Start-Sleep -Milliseconds $GapMs }
    $b = New-Object Drawing.Bitmap $w, $hh
    [Drawing.Graphics]::FromImage($b).CopyFromScreen($r.L, $r.T, 0, 0, $b.Size)
    $gs.DrawImage($b, ($i % $cols) * $tw, [Math]::Floor($i / $cols) * $th, $tw, $th)
}
$sheet.Save($Out)
