#!/bin/sh
# Builds the single self-contained blackhole.html. Tested with Emscripten 4.0.9.
set -e
cd "$(dirname "$0")"
emcc src/blackhole.c -O3 -o blackhole.html --shell-file src/shell.html \
  --embed-file src/shaders/trace.frag@/trace.frag --embed-file src/shaders/accum.frag@/accum.frag \
  --embed-file src/shaders/blur.frag@/blur.frag --embed-file src/shaders/show.frag@/show.frag \
  -sSINGLE_FILE=1 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH=1 \
  -sEXPORTED_FUNCTIONS=_main,_malloc,_free
