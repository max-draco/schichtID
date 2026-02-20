#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
OUT_DIR="${BUILD_DIR}/out/bin"

echo "[schichtid] build dir: ${BUILD_DIR}"
mkdir -p "${OUT_DIR}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j "$(nproc)"

echo "[schichtid] collecting binaries -> ${OUT_DIR}"
# If you have known binary names, prefer copying those. Otherwise copy all executables.
find "${BUILD_DIR}" -type f -executable \
  ! -path "*/CMakeFiles/*" \
  -exec cp -f {} "${OUT_DIR}/" \; || true

echo "[schichtid] done."
ls -lh "${OUT_DIR}" || true
