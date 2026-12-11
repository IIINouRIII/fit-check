@echo off
rem Build the native command line tool and the tests with the toolchain that
rem ships with Visual Studio, using the Clang compiler in the same install.
setlocal
cd /d "%~dp0"

set CLANG=
where clang++ >nul 2>&1 && set CLANG=clang++
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VSPATH=%%i
if not defined VSPATH (
  echo Cannot find Visual Studio. Install the C++ workload.
  exit /b 1
)
if "%CLANG%"=="" set CLANG=%VSPATH%\VC\Tools\Llvm\x64\bin\clang++.exe

if not exist "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" (
  echo vcvars64.bat not found in %VSPATH%.
  exit /b 1
)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul

if not exist build mkdir build
"%CLANG%" -std=c++17 -O2 -o build\fitcheck.exe cli\main.cpp core\fitcheck.cpp
if errorlevel 1 exit /b 1
"%CLANG%" -std=c++17 -O2 -o build\test_core.exe tests\test_core.cpp core\fitcheck.cpp
if errorlevel 1 exit /b 1
echo Built build\fitcheck.exe and build\test_core.exe
