# Watch the simulation in a game window, in real time. Cambodian roads by default.
#   .\watch.ps1                      rides with crashes 60% of the time
#   .\watch.ps1 -CrashProb 0 -Record  normal riding only, save each ride's IMU CSV to data\watch
#   .\watch.ps1 -Rural                start rides outside the city (national and laterite roads)
#   .\watch.ps1 -Generic              the original generic world instead of Cambodia
param([int]$Seed = 1, [int]$World = 1234, [double]$CrashProb = 0.6, [switch]$Record, [switch]$Rural, [switch]$SideCam,
      [switch]$Showroom, [switch]$Generic)
$ue = "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe"
$args = @("$PSScriptRoot\MotoFallSim.uproject", "-game", "-windowed", "-ResX=1600", "-ResY=900",
          "-seed=$Seed", "-world=$World", "-crashprob=$CrashProb")
if (-not $Generic) { $args += "-cambodia" }
if ($Rural) { $args += "-rural" }
if ($SideCam) { $args += "-sidecam" }
if ($Showroom) { $args += "-showroom" }
if ($Record) { $args += "-record"; New-Item -ItemType Directory -Force "$PSScriptRoot\data\watch" | Out-Null }
& $ue @args
