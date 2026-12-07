#!/usr/bin/env bash
# Builds the simulator and regenerates docs/images. Needs CMake, a C++17 compiler
# and, optionally, ImageMagick (`magick`) to shrink the GIF and the PNG.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SIM="$ROOT/tools/simulator"
OUT="$ROOT/docs/images"

cmake -S "$SIM" -B "$SIM/build" > /dev/null
cmake --build "$SIM/build" --config Release > /dev/null

EXE="$SIM/build/sauron_sim"
[ -f "$SIM/build/Release/sauron_sim.exe" ] && EXE="$SIM/build/Release/sauron_sim.exe"
mkdir -p "$OUT"
"$EXE" "$OUT"

if command -v magick > /dev/null; then
  # Fire changes almost every pixel, so the GIF only gains from skipping tiny changes: ~2.8 MB -> ~1.8 MB
  magick "$OUT/demo.gif" -coalesce -fuzz 4% -layers Optimize "$OUT/demo.gif"
  # The simulator writes PNGs uncompressed
  magick "$OUT/palettes.png" -define png:compression-level=9 "$OUT/palettes.png"
fi
ls -la "$OUT"
