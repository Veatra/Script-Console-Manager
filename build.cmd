@echo off
rem build.cmd 1.0.0 | Run in a Visual Studio 2022 x64 Native Tools prompt.
setlocal
cd /d "%~dp0"
if not exist build mkdir build
set "flags=/nologo /EHsc /utf-8 /std:c++17 /MT /O2 /DNOMINMAX /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0603 /Fobuild\"
set "libs=user32.lib gdi32.lib comdlg32.lib shell32.lib psapi.lib comctl32.lib"
cl %flags% src\main.cpp /Febuild\ScriptViewManager.exe %libs% /link /SUBSYSTEM:WINDOWS,6.03 || exit /b 1
copy /y bridge.py build\bridge.py >nul || exit /b 1
if /I not "%1"=="test" exit /b 0
cl %flags% tests\screen.cpp /Febuild\screen.exe || exit /b 1
build\screen.exe || exit /b 1
cl %flags% tests\windows.cpp /Febuild\windows.exe %libs% || exit /b 1
for /f "delims=" %%i in ('python -c "import sys; print(sys.executable)"') do set "interpreter=%%i"
build\windows.exe "%CD%\tests\probe.py" "%interpreter%" || exit /b 1
