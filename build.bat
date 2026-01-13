@echo off
REM ==============================================================================
REM Pico SNES Mouse Build Script for Windows
REM ==============================================================================
REM
REM Prerequisites:
REM   1. ARM GCC Toolchain: arm-none-eabi-gcc
REM      Download from: https://developer.arm.com/downloads/-/gnu-rm
REM   2. CMake 3.13+: https://cmake.org/download/
REM   3. Ninja or Make build system
REM   4. Pico SDK: Set PICO_SDK_PATH environment variable
REM      Or use -DPICO_SDK_FETCH_FROM_GIT=ON to auto-download
REM
REM ==============================================================================

echo ======================================
echo Pico SNES Mouse Build Script
echo ======================================

REM Check for ARM GCC
where arm-none-eabi-gcc >nul 2>&1
if %ERRORLEVEL% neq 0 (
    echo ERROR: arm-none-eabi-gcc not found in PATH!
    echo Please install ARM GCC toolchain and add to PATH.
    echo Download: https://developer.arm.com/downloads/-/gnu-rm
    exit /b 1
)

REM Check for CMake
where cmake >nul 2>&1
if %ERRORLEVEL% neq 0 (
    echo ERROR: cmake not found in PATH!
    echo Please install CMake 3.13+
    exit /b 1
)

REM Check for Ninja (preferred) or Make
set GENERATOR=
where ninja >nul 2>&1
if %ERRORLEVEL% equ 0 (
    set GENERATOR=-G "Ninja"
    echo Using Ninja build system
) else (
    where mingw32-make >nul 2>&1
    if %ERRORLEVEL% equ 0 (
        set GENERATOR=-G "MinGW Makefiles"
        echo Using MinGW Make build system
    ) else (
        echo WARNING: Neither Ninja nor MinGW Make found.
        echo Trying default generator...
    )
)

REM Create build directory
if not exist build mkdir build
cd build

REM Configure
echo.
echo Configuring...
if defined PICO_SDK_PATH (
    echo Using PICO_SDK_PATH: %PICO_SDK_PATH%
    cmake %GENERATOR% ..
) else (
    echo PICO_SDK_PATH not set, fetching from Git...
    cmake %GENERATOR% -DPICO_SDK_FETCH_FROM_GIT=ON ..
)

if %ERRORLEVEL% neq 0 (
    echo.
    echo CMake configuration failed!
    cd ..
    exit /b 1
)

REM Build
echo.
echo Building...
cmake --build . --parallel

if %ERRORLEVEL% neq 0 (
    echo.
    echo Build failed!
    cd ..
    exit /b 1
)

echo.
echo ======================================
echo Build successful!
echo ======================================
echo.
echo Output files:
echo   build\pico_snes_mouse_adapter.uf2  - Main firmware (USB Host)
echo   build\pico_snes_mouse_test.uf2     - Test firmware
echo.
echo To flash:
echo   1. Hold BOOTSEL on Pico
echo   2. Connect to PC via USB
echo   3. Copy .uf2 file to RPI-RP2 drive
echo.

cd ..
