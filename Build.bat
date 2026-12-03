@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>nul
if errorlevel 1 (
  echo CMake is missing. Install CMake and add it to PATH, then run again.
  pause
  exit /b 1
)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto failed
cmake --build build --config Release --parallel
if errorlevel 1 goto failed
cmake -E make_directory bin
cmake -E copy build/Release/PotteryGallery.exe bin/PotteryGallery.exe
if errorlevel 1 goto failed
cmake -E copy_directory shaders bin/shaders
if errorlevel 1 goto failed
cmake -E copy_directory assets bin/assets
if errorlevel 1 goto failed
echo Build complete. Double-click Start.bat to run.
pause
exit /b 0
:failed
echo Build failed. Check the error above. Install Visual Studio Desktop development with C++.
pause
exit /b 1
