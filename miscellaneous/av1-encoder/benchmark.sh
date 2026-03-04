#!/bin/bash -e

WORKSPACE_PATH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BINARY_PATH="${WORKSPACE_PATH}/build/av1_encoder"

INPUT_FILE="${WORKSPACE_PATH}/data/FourPeople_1280x720_60.y4m"
QUANT_STEP="8"
QUICK_FRAMES="60"
PROFILES=(fast balanced)

BENCHMARK_PATH="${WORKSPACE_PATH}/benchmark"
REPORT_FILE="${WORKSPACE_PATH}/benchmark/benchmark_report.md"
QUICK_INPUT_FILE="${BENCHMARK_PATH}/quick_input_${QUICK_FRAMES}f.y4m"

mkdir -p "${BENCHMARK_PATH}"

if command -v nproc >/dev/null 2>&1; then
  JOBS="$(nproc)"
else
  JOBS="$(sysctl -n hw.ncpu)"
fi

cmake -S "${WORKSPACE_PATH}" -B "${WORKSPACE_PATH}/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "${WORKSPACE_PATH}/build" -j"${JOBS}" >/dev/null

########################################
# Prepare short input clip
########################################
ffmpeg -y -loglevel error \
  -i "${INPUT_FILE}" \
  -frames:v "${QUICK_FRAMES}" \
  "${QUICK_INPUT_FILE}"

USE_GTIME=false
if command -v gtime >/dev/null 2>&1; then
  USE_GTIME=true
fi

{
  echo "# AV1 Encoder Benchmark Report"
  echo
  echo "- Date: $(date '+%Y-%m-%d %H:%M:%S')"
  echo "- Input: ${QUICK_INPUT_FILE}"
  echo "- Quant step: ${QUANT_STEP}"
  echo "- Profiles: ${PROFILES[*]}"
  echo
  echo "## Summary"
  echo
  echo "| Profile  | Time (s) |    FPS | Size (MB) | Codec | Resolution |"
  echo "| -------- | -------: | -----: | --------: | ----- | ---------- |"
} > "${REPORT_FILE}"

########################################
# Benchmark loop
########################################
for profile in "${PROFILES[@]}"; do
  output_file="${BENCHMARK_PATH}/output_${profile}.webm"
  tmp_time_file="$(mktemp)"

  if [ "${USE_GTIME}" = true ]; then
    gtime -f "%e" -o "${tmp_time_file}" \
      "${BINARY_PATH}" "${QUICK_INPUT_FILE}" "${output_file}" "${QUANT_STEP}" "${profile}"
  else
    # BSD time fallback (macOS default)
    /usr/bin/time -p -o "${tmp_time_file}" \
      "${BINARY_PATH}" "${QUICK_INPUT_FILE}" "${output_file}" "${QUANT_STEP}" "${profile}"

    # Extract just the "real" time value
    elapsed="$(awk '/^real/ {print $2}' "${tmp_time_file}")"
    echo "${elapsed}" > "${tmp_time_file}"
  fi

  elapsed="$(cat "${tmp_time_file}")"
  rm -f "${tmp_time_file}"

  frames="$(ffprobe -v error -count_frames \
    -select_streams v:0 \
    -show_entries stream=nb_read_frames \
    -of default=noprint_wrappers=1:nokey=1 \
    "${output_file}" | tr -d '\r')"

  [[ -z "${frames}" || "${frames}" == "N/A" ]] && frames="0"

  fps="0"
  if [[ "${frames}" != "0" ]]; then
    fps="$(awk -v f="${frames}" -v t="${elapsed}" \
      'BEGIN { if (t>0) printf "%.2f", f/t; else print "0" }')"
  fi

  size_mb="$(du -m "${output_file}" | awk '{print $1}')"

  codec="$(ffprobe -v error -select_streams v:0 \
    -show_entries stream=codec_name \
    -of default=noprint_wrappers=1:nokey=1 \
    "${output_file}" | tr -d '\r')"

  resolution="$(ffprobe -v error -select_streams v:0 \
    -show_entries stream=width,height \
    -of csv=s=x:p=0 \
    "${output_file}" | tr -d '\r')"

  echo "| ${profile} | ${elapsed} | ${fps} | ${size_mb} | ${codec} | ${resolution} |" >> "${REPORT_FILE}"
  echo "[benchmark] ${profile}: ${elapsed}s"
done

echo >> "${REPORT_FILE}"
echo "Report: ${REPORT_FILE}" >> "${REPORT_FILE}"
echo "[benchmark] Report generated: ${REPORT_FILE}"
