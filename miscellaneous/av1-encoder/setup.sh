#!/bin/bash -e

WORKSPACE_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

BUILD_PATH="${WORKSPACE_PATH}/build"
BINARY_PATH="${BUILD_PATH}/av1_encoder"

INPUT_FILE="${WORKSPACE_PATH}/data/FourPeople_1280x720_60.y4m"
OUTPUT_FILE="${WORKSPACE_PATH}/data/FourPeople_1280x720_60.webm"

QUANT_STEP="${1:-8}"
PROFILE="${2:-balanced}"

echo "[1/3] Configure + Build"
cmake -S "${WORKSPACE_PATH}" -B "${BUILD_PATH}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_PATH}" -j"$(nproc)"

echo "[2/3] Encode Y4M -> WEBM"
"${BINARY_PATH}" "${INPUT_FILE}" "${OUTPUT_FILE}" "${QUANT_STEP}" "${PROFILE}"

echo "[3/3] Done"
echo "Output WEBM: ${OUTPUT_FILE}"
echo "Profile: ${PROFILE}"
