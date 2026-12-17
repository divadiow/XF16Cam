#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
app=project/example/xf16cam
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Iinclude -I"$app" tests/xf16cam/test_rtsp_parser.c \
    "$app/xf16cam_rtsp_parser.c" -o "$out/test_rtsp"
"$out/test_rtsp"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$app" tests/xf16cam/test_audio_ring.c -o "$out/test_audio"
"$out/test_audio"
python3 tests/xf16cam/test_image_budget.py
PYTHONPATH=tools/xf16cam python3 -B tests/xf16cam/test_mjpeg.py
PYTHONPATH=tools/xf16cam python3 -B tests/xf16cam/test_soak_report.py
