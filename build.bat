@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" (
  echo Visual Studio 2022 Build Tools were not found.
  echo Install the Desktop development with C++ workload, then run this script again.
  exit /b 1
)

call "%VCVARS%" || exit /b 1

if not exist build mkdir build

set "TOMATO_CXXFLAGS=/nologo /EHsc /std:c++17 /W4 /O1 /utf-8 /Fo:build\"
cl %TOMATO_CXXFLAGS% /Fe:build\pomodoro_test.exe tests\pomodoro_test.cpp src\pomodoro.cpp || exit /b 1
build\pomodoro_test.exe || exit /b 1

rc /nologo /fo build\app.res app.rc || exit /b 1
cl %TOMATO_CXXFLAGS% /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /DNOMINMAX /DWIN32_LEAN_AND_MEAN ^
  /Fe:build\TomatoClock.exe src\main.cpp src\view.cpp src\tray.cpp /link build\app.res /SUBSYSTEM:WINDOWS ^
  /OPT:REF /OPT:ICF /MANIFEST:EMBED /MANIFESTINPUT:app.manifest noarg.obj noenv.obj OneCore_apiset.lib user32.lib gdi32.lib imm32.lib || exit /b 1

echo Built build\TomatoClock.exe
exit /b 0
