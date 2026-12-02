# Capture the running game (optionally launch it first) and print a compact local analysis.
#   .\tools\shoot.ps1 -Out shot.png                 # capture the running window
#   .\tools\shoot.ps1 -Launch -Rural -Seed 5        # launch, wait until it renders, capture
# Also writes <Out>_small.png (640 px wide) for a cheap visual check.
param([string]$Out = "$env:TEMP\moto_shot.png", [switch]$Launch, [switch]$Rural, [switch]$SideCam, [switch]$Showroom, [int]$Seed = 5,
      [double]$CrashProb = 0.3, [int]$Frames = 4, [int]$GapMs = 5000, [int]$TimeoutS = 400)
$ErrorActionPreference = "SilentlyContinue"
function GameWindow { Get-Process UnrealEditor -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -like "*PCD3D*" } | Select-Object -First 1 }
if ($Launch) {
    Get-Process UnrealEditor -ErrorAction SilentlyContinue | Stop-Process -Force
    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "$PSScriptRoot\..\watch.ps1", '-Seed', $Seed, '-CrashProb', $CrashProb)
    if ($Rural) { $a += '-Rural' }
    if ($SideCam) { $a += '-SideCam' }
    if ($Showroom) { $a += '-Showroom' }
    Start-Process powershell -ArgumentList $a -WindowStyle Minimized
}
$probe = "$env:TEMP\moto_probe.png"; $t0 = Get-Date; $ok = $false
while (((Get-Date) - $t0).TotalSeconds -lt $TimeoutS) {
    if (GameWindow) {
        & "$PSScriptRoot\snap.ps1" -Out $probe -Frames 1 -GapMs 0 2>$null | Out-Null
        $b = python -I -c "from PIL import Image; import numpy as n; print(int(n.asarray(Image.open(r'$probe').convert('L')).mean()))" 2>$null
        if ([int]$b -gt 60) { $ok = $true; break }
    }
    Start-Sleep -Seconds 3
}
if (-not $ok) { "no rendered game window after $TimeoutS s"; exit 1 }
& "$PSScriptRoot\snap.ps1" -Out $Out -Frames $Frames -GapMs $GapMs 2>$null | Out-Null
python -I "$PSScriptRoot\check_frame.py" $Out 2
python -I -c "from PIL import Image; im = Image.open(r'$Out'); im.thumbnail((640, 640)); im.save(r'$($Out -replace '\.png$', '_small.png')')"
