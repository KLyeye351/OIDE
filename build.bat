@echo off
cd /d "%~dp0"
echo Building pure native Win32 C++ OIDE.exe with custom icon...
windres src\resource.rc -O coff -o src\resource.res
if %ERRORLEVEL% NEQ 0 (
    echo Resource compilation FAILED!
    exit /b %ERRORLEVEL%
)
g++ -O2 -std=c++17 -mwindows -municode -static -static-libgcc -static-libstdc++ -s src\main.cpp src\resource.res -o OIDE.exe -lgdiplus -ldwmapi -lcomctl32 -lcomdlg32 -lshell32 -lole32 -lwinhttp
if %ERRORLEVEL% NEQ 0 (
    echo Build FAILED!
    exit /b %ERRORLEVEL%
)
echo Build SUCCEEDED: OIDE.exe
