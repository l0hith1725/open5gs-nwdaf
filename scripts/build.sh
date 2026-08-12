#!/bin/bash
# ─── open5gs-nwdaf build script ───────────────────────────────────────────
set -e

echo "==> Checking dependencies..."
if ! dpkg -l | grep -q libcurl4-openssl-dev; then
    echo "    Installing libcurl4-openssl-dev..."
    sudo apt-get install -y libcurl4-openssl-dev cmake build-essential
fi

echo "==> Building open5gs-nwdafd..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel $(nproc)

echo ""
echo "✓ Build complete: ./build/open5gs-nwdafd"
echo ""
echo "Run with:"
echo "  ./build/open5gs-nwdafd config/nwdaf.conf"
echo ""
echo "Or install as systemd service:"
echo "  sudo cmake --install build"
echo "  sudo systemctl daemon-reload"
echo "  sudo systemctl enable --now open5gs-nwdaf"
