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
python3 tests/xf16cam/test_image_budget.py
PYTHONPATH=tools/xf16cam python3 -B tests/xf16cam/test_mjpeg.py
