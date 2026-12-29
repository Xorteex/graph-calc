@echo off
cd /d "%~dp0"

cmake -B build || goto :fail
cmake --build build --config Release || goto :fail

echo.
echo Build OK: build\Release\graphcalc.exe
pause
exit /b 0

:fail
echo.
echo BUILD FAILED
pause
exit /b 1