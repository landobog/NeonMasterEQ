@echo off
setlocal
cd /d "%~dp0"
title Neon Master EQ - build

where cmake >nul 2>nul
if errorlevel 1 (
  echo CMake was not found. Install CMake and Visual Studio 2022 ^(workload: Desktop development with C++^), then run this again.
  pause
  exit /b 1
)

echo === Configuring ===
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
  echo Visual Studio 2022 not found, trying Visual Studio 2019...
  rmdir /s /q build 2>nul
  cmake -S . -B build -G "Visual Studio 16 2019" -A x64
  if errorlevel 1 goto :fail
)

echo === Building (first build takes a few minutes) ===
cmake --build build --config Release --parallel
if errorlevel 1 goto :fail

set "OUT=%~dp0release"
if not exist "%OUT%" mkdir "%OUT%"
xcopy /E /I /Y "build\NeonMasterEQ_artefacts\Release\VST3\Neon Master EQ.vst3" "%OUT%\Neon Master EQ.vst3" >nul
copy /Y "build\NeonMasterEQ_artefacts\Release\Standalone\Neon Master EQ.exe" "%OUT%\" >nul

echo.
echo Done. Your files are in the "release" folder:
echo    Neon Master EQ.exe          (standalone app)
echo    Neon Master EQ.vst3         (plugin)
echo.
choice /M "Install the VST3 into C:\Program Files\Common Files\VST3 now (needs Administrator)"
if errorlevel 2 goto :end
xcopy /E /I /Y "%OUT%\Neon Master EQ.vst3" "C:\Program Files\Common Files\VST3\Neon Master EQ.vst3" >nul
if errorlevel 1 (echo Copy failed - right-click this file and choose "Run as administrator", or copy the .vst3 by hand.) else (echo Installed. Rescan plugins in your DAW.)
goto :end

:fail
echo.
echo Build failed - see the messages above.
:end
pause
