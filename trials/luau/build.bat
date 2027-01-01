@echo off
rem LuauTrial build (MealKit engine project). The engine folder is the "engine" line in mealkit.project.
rem   build.bat Editor     game code DLL for the editor (hot reload; the editor's Ctrl+R does the same)
rem   build.bat            Release: shipping game build\windows\Release\bin\LuauTrial.exe
rem   build.bat Debug      Debug (D3D12 debug layer on)
rem   build.bat Profile    Release + Tracy profiling
rem   build.bat Export     release game in export\windows\LuauTrial (same as the editor's Ctrl+B)
setlocal
set MEALKIT_ROOT=
for /f "usebackq eol=# tokens=1,* delims== " %%a in ("%~dp0mealkit.project") do if /I "%%a"=="engine" set "MEALKIT_ROOT=%%b"
rem A relative engine line is relative to this folder
if defined MEALKIT_ROOT if not "%MEALKIT_ROOT:~1,1%"==":" if not "%MEALKIT_ROOT:~0,1%"=="\" if not "%MEALKIT_ROOT:~0,1%"=="/" for %%i in ("%~dp0%MEALKIT_ROOT%") do set "MEALKIT_ROOT=%%~fi"
if not exist "%MEALKIT_ROOT%\tools\build_project.bat" (
    echo [MealKit] Engine not found at "%MEALKIT_ROOT%" - set the engine line in mealkit.project
    exit /b 1
)
call "%MEALKIT_ROOT%\tools\build_project.bat" "%~dp0." %*
exit /b %errorlevel%
