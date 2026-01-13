#!/bin/bash
# ==============================================================================
# Pico SNES Mouse Build Script for Linux/macOS
# ==============================================================================
#
# Prerequisites:
#   Linux:
#     sudo apt install cmake gcc-arm-none-eabi libnewlib-arm-none-eabi
#     git clone https://github.com/raspberrypi/pico-sdk.git
#     export PICO_SDK_PATH=$HOME/pico-sdk
#
#   macOS:
#     brew install cmake arm-none-eabi-gcc
#     git clone https://github.com/raspberrypi/pico-sdk.git
#     export PICO_SDK_PATH=$HOME/pico-sdk
#
# ==============================================================================

set -e

echo "======================================"
echo "Pico SNES Mouse Build Script"
echo "======================================"

# Check for ARM GCC
if ! command -v arm-none-eabi-gcc &> /dev/null; then
    echo "ERROR: arm-none-eabi-gcc not found!"
    echo "Install with:"
    echo "  Linux: sudo apt install gcc-arm-none-eabi"
    echo "  macOS: brew install arm-none-eabi-gcc"
    exit 1
fi

# Check for CMake
if ! command -v cmake &> /dev/null; then
    echo "ERROR: cmake not found!"
    exit 1
fi

# Create build directory
mkdir -p build
cd build

# Configure
echo ""
echo "Configuring..."
if [ -n "$PICO_SDK_PATH" ]; then
    echo "Using PICO_SDK_PATH: $PICO_SDK_PATH"
    cmake ..
else
    echo "PICO_SDK_PATH not set, fetching from Git..."
    cmake -DPICO_SDK_FETCH_FROM_GIT=ON ..
fi

# Build
echo ""
echo "Building..."
make -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

echo ""
echo "======================================"
echo "Build successful!"
echo "======================================"
echo ""
echo "Output files:"
echo "  build/pico_snes_mouse_adapter.uf2  - Main firmware (USB Host)"
echo "  build/pico_snes_mouse_test.uf2     - Test firmware"
echo ""
echo "To flash:"
echo "  1. Hold BOOTSEL on Pico"
echo "  2. Connect to PC via USB"
echo "  3. Copy .uf2 file to RPI-RP2 drive"
echo ""

cd ..
