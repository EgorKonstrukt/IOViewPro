#!/usr/bin/env bash
# Build IOViewPro on Linux (Qt 6.5+, GCC/Clang). Mirrors tools/build-windows.ps1.
set -euo pipefail

CONFIG="${1:---config}"
if [ "$CONFIG" = "--config" ]; then CONFIG="${2:-Release}"; fi
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$REPO_ROOT/build/linux-$(echo "$CONFIG" | tr '[:upper:]' '[:lower:]')"
DEPLOY_DIR="$BUILD_DIR/deploy"

echo "-- Configuring ($CONFIG) ..."
cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG"

echo "-- Building ..."
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

echo "-- Testing ..."
ctest --test-dir "$BUILD_DIR" --output-on-failure

echo "-- Installing to $DEPLOY_DIR ..."
cmake --install "$BUILD_DIR" --prefix "$DEPLOY_DIR"

echo ""
echo "OK  runnable app: $DEPLOY_DIR/bin/IOViewPro"
