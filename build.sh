#!/bin/bash

# Build script for Link Audio Client

set -e

echo "=== Link Audio Client Build Script ==="
echo ""

# Check if Link SDK exists
if [ ! -d "link" ]; then
    echo "Link SDK not found. Cloning from GitHub..."
    git clone https://github.com/Ableton/link.git
    echo ""
fi

# Check for PortAudio
if ! pkg-config --exists portaudio-2.0 2>/dev/null; then
    echo "Warning: PortAudio not found via pkg-config"
    echo "Please install PortAudio:"
    echo "  macOS:   brew install portaudio"
    echo "  Linux:   sudo apt-get install portaudio19-dev"
    echo ""
fi

# Create build directory
echo "Creating build directory..."
mkdir -p build
cd build

# Configure
echo "Configuring with CMake..."
cmake .. -DLINK_SDK_PATH=../link

# Build
echo "Building..."
cmake --build . -- -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)

echo ""
echo "=== Build Complete ==="
echo "Executable: build/bin/link_audio_client"
echo ""
echo "Run with: ./build/bin/link_audio_client"
