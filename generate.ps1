# Generate simulated MPU6050 training data with the physics core (no Unreal needed, uses all CPU cores).
#   .\generate.ps1 -Rides 2000 -Seed 21          -> data\seed21  (~1 minute)
#   .\generate.ps1 -Rides 4000 -Seed 93 -Cambodia -> Cambodian roads, traffic and loads
param(
    [int]$Rides = 2000,
    [int]$Seed = 1,
    [double]$CrashProb = 0.5,
    [switch]$Cambodia,
    [string]$Out = "$PSScriptRoot\data\seed$Seed"
)
if (-not (Test-Path "$PSScriptRoot\tools\simtest.exe")) { cmd /c "$PSScriptRoot\tools\build_simtest.cmd" }
New-Item -ItemType Directory -Force $Out | Out-Null
$threads = [Math]::Max(1, [Environment]::ProcessorCount - 2)
$extra = @(); if ($Cambodia) { $extra = @("$threads", "0.45", "--cambodia") }
& "$PSScriptRoot\tools\simtest.exe" gen $Out $Rides $Seed $CrashProb @extra | Select-Object -Last 1
