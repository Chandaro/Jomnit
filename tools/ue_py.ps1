# Run an Unreal Python script in the full editor and print only the script's own output/errors.
#   .\tools\ue_py.ps1 tools\diag_tree.py
param([Parameter(Mandatory)][string]$Script)
$full = (Resolve-Path $Script).Path -replace '\\', '/'
Get-Process UnrealEditor -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
$p = Start-Process "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" `
    -ArgumentList "`"$PSScriptRoot\..\MotoFallSim.uproject`"", "-ExecutePythonScript=`"$full`"", "-nosplash" -PassThru
$p.WaitForExit(1200000) | Out-Null
$log = Get-ChildItem "$PSScriptRoot\..\Saved\Logs\MotoFallSim*.log" | Sort-Object LastWriteTime -Descending | Select-Object -First 1
Select-String -Path $log.FullName -Pattern "LogPython" |
    Where-Object { $_.Line -notmatch "start-up script|pip-enabled|init_unreal" } |
    ForEach-Object { ($_.Line -replace '^.*?LogPython: (Error: |Warning: |Display: )?', '').Substring(0) } |
    Select-Object -First 60
