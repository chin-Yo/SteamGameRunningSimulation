@echo off
setlocal
cd /d "%~dp0"
set "config=%~1"
if not defined config set "config=release"
if /i "%config%"=="release" set "config=release"
if /i "%config%"=="debug" set "config=debug"
where cmake.exe >nul 2>nul && goto configure
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%vswhere%" for /f "delims=" %%i in ('"%vswhere%" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe') do set "PATH=%%~dpi;%PATH%"
where cmake.exe >nul 2>nul || (
    echo CMake not found. Install C++ CMake tools for Windows in Visual Studio Installer.
    exit /b 1
)
:configure
cmake --preset vs2022 || exit /b 1
if /i "%config%"=="sln" exit /b 0
cmake --build --preset "%config%" --parallel || exit /b 1
ctest --preset "%config%" || exit /b 1
if "%config%"=="release" cmake --install build\vs2022 --config Release --prefix build\portable || exit /b 1
