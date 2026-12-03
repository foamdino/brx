#!/bin/sh
# SPDX-License-Identifier: 0BSD
# brx bootstrap — run once before first build
# Fetches vendored nob.h, then compiles the nob build tool.
# After this: ./nob

set -e

if ! command -v cc >/dev/null 2>&1; then
    echo "brx: cc not found"
    echo "  macOS: xcode-select --install"
    echo "  Linux: sudo apt-get install build-essential"
    exit 1
fi

echo "brx: fetching nob.h..."
mkdir -p vendor
curl -fsSL https://raw.githubusercontent.com/tsoding/nob.h/main/nob.h \
     -o vendor/nob.h

echo "brx: building nob..."
cc -o nob nob.c

echo ""
echo "Bootstrap complete. Run ./nob to build brx."
echo "Binary will be at build/brx"
