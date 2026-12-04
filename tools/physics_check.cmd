@echo off
rem Compares the simulator with textbook physics (builds and runs physics_check.cpp).
set PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
if not exist obj mkdir obj
cl /nologo /O2 /std:c++17 /EHsc /W4 /wd4100 /Foobj\ physics_check.cpp ..\Source\MotoFallSim\Core\World.cpp ..\Source\MotoFallSim\Core\Moto.cpp ..\Source\MotoFallSim\Core\Sim.cpp /Fe:physics_check.exe
.\physics_check.exe
