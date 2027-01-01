#!/usr/bin/env bash
# Build IOViewPro on Linux (Qt 6.5+, GCC/Clang). Mirrors tools/build-windows.ps1.
set -euo pipefail

CONFIG="Release"
QT_PREFIX=""
BUILD_DIR=""

while [ "$#" -gt 0 ]; do
  case "$1" in
    --config)
      if [ "$#" -lt 2 ]; then echo "--config needs a value" >&2; exit 2; fi
      CONFIG="$2"; shift 2 ;;
    --qt)
      if [ "$#" -lt 2 ]; then echo "--qt needs a value" >&2; exit 2; fi
      QT_PREFIX="$2"; shift 2 ;;
    --build-dir)
      if [ "$#" -lt 2 ]; then echo "--build-dir needs a value" >&2; exit 2; fi
      BUILD_DIR="$2"; shift 2 ;;
    -h|--help)
      echo "usage: tools/build-linux.sh [--config Release|Debug|RelWithDebInfo] [--qt <prefix>] [--build-dir <dir>] [Config]"
      exit 0 ;;
    -*)
      echo "unknown option: $1" >&2; exit 2 ;;
    *)
      CONFIG="$1"; shift ;;
  esac
done

case "$CONFIG" in
  Release|Debug|RelWithDebInfo) ;;
  *) echo "invalid config '$CONFIG' (expected Release, Debug or RelWithDebInfo)" >&2; exit 2 ;;
esac

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -z "$BUILD_DIR" ]; then
  BUILD_DIR="$REPO_ROOT/build/linux-$(echo "$CONFIG" | tr '[:upper:]' '[:lower:]')"
fi
DEPLOY_DIR="$BUILD_DIR/deploy"

echo "-- Configuring ($CONFIG) ..."
CMAKE_ARGS=(-S "$REPO_ROOT" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE="$CONFIG")
if [ -n "$QT_PREFIX" ]; then
  CMAKE_ARGS+=(-DCMAKE_PREFIX_PATH="$QT_PREFIX")
fi
cmake "${CMAKE_ARGS[@]}"

echo "-- Building ..."
cmake --build "$BUILD_DIR" --parallel "$(nproc)"

echo "-- Testing ..."
ctest --test-dir "$BUILD_DIR" --output-on-failure

echo "-- Installing to $DEPLOY_DIR ..."
cmake --install "$BUILD_DIR" --prefix "$DEPLOY_DIR"

echo ""
echo "OK  runnable app: $DEPLOY_DIR/bin/IOViewPro"
