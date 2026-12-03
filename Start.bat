@echo off
setlocal
cd /d "%~dp0bin"
if not exist PotteryGallery.exe (
  echo Executable missing. Run Build.bat first.
  pause
  exit /b 1
)
PotteryGallery.exe
if errorlevel 1 (
  echo Startup failed. Keep shaders beside the executable and use an OpenGL 3.3 capable graphics driver.
  pause
)
