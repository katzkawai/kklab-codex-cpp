#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
command -v ffmpeg >/dev/null || { echo 'ffmpeg is required.' >&2; exit 1; }
output="${1:-output/french_bulldog.mp4}"
if [[ -e "$output" ]]; then
    echo "Output already exists: $output. Choose another filename or remove it first." >&2
    exit 1
fi
mkdir -p -- "$(dirname -- "$output")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target bulldog_render -j 4
frames=$(mktemp -d "${TMPDIR:-/tmp}/bulldog-frames.XXXXXXXX")
trap 'rm -rf -- "$frames"' EXIT
./build/bulldog_render --width 960 --height 540 --fps 24 --seconds 8 --samples 24 --output "$frames"
ffmpeg -hide_banner -loglevel warning -n -framerate 24 -i "$frames/frame_%05d.ppm" \
    -c:v libx264 -preset slow -crf 18 -pix_fmt yuv420p -movflags +faststart \
    -metadata title='French Bulldog — C++ procedural animation' "$output"
printf 'Created %s\n' "$output"
