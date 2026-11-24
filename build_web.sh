#!/usr/bin/env bash
# Emscripten (WebAssembly) build for main.cpp -> web/index.html   (VERBOSE version)
# Always runs inside the MSYS2 UCRT64 environment so Emscripten sees one
# consistent set of paths (mixing Windows cmd and MSYS2 makes it wipe its cache).
set -e
cd "$(dirname "$0")"

OUT=docs
STAGE=_web_assets
SDL_PREFIX="${SDL_PREFIX:-}"          # optional: your own emcmake build of SDL3
OPT="${OPT:--O0}"                     # -O0 skips wasm-opt (it hangs on this setup); try -O1/-O2 later

export PATH="$PATH:/ucrt64/lib/emscripten"
export EM_CACHE="C:/emcache"          # short path, outside AppData
export PYTHONUNBUFFERED=1             # show Python output immediately
export EMCC_DEBUG=1                   # Emscripten prints every step it runs
CACHE_U="$(cygpath -u "$EM_CACHE")"

stamp() { echo; echo "=== [$(date +%T)] $* ==="; }

if ! command -v em++ >/dev/null 2>&1; then
    echo "[ERROR] em++ not found. Run: pacman -S mingw-w64-ucrt-x86_64-emscripten"
    exit 1
fi

stamp "Environment"
echo "EM_CACHE     = $EM_CACHE   (unix: $CACHE_U)"
echo "em++         = $(command -v em++)"
echo "Working dir  = $(pwd)"
echo "Optimisation = $OPT"
echo "Images       = $(ls img 2>/dev/null | wc -l) file(s) in img/, $(ls *.png 2>/dev/null | wc -l) loose png(s)"

# Heartbeat: every 15s show whether anything is actually happening.
monitor() {
    while true; do
        sleep 15
        n=$(find "$CACHE_U" -type f 2>/dev/null | wc -l)
        p=$(tasklist 2>/dev/null | grep -ciE 'clang|wasm-ld|wasm-opt|node|python' || true)
        echo "[monitor $(date +%T)] cache files: $n | toolchain processes running: $p"
    done
}
monitor &
MON=$!
trap 'kill $MON 2>/dev/null || true' EXIT

stamp "1/4  Emscripten startup check (may reset the cache once)"
em++ --version

# Workaround: the sdl3 port writes sdl3.pc into sysroot/lib/pkgconfig without
# creating the folder.
mkdir -p "$CACHE_U/sysroot/lib/pkgconfig"

if [ -n "$SDL_PREFIX" ]; then
    SDL_FLAGS=("-I$SDL_PREFIX/include" "-L$SDL_PREFIX/lib" -lSDL3)
else
    stamp "2/4  Building the SDL3 port (downloads from GitHub the first time)"
    embuilder build sdl3 --verbose
    SDL_FLAGS=(--use-port=sdl3)
fi

# Use our own minimal HTML page (no Emscripten banner/log/checkboxes) if present
SHELL_FLAGS=()
if [ -f shell.html ]; then
    SHELL_FLAGS=(--shell-file shell.html)
else
    echo "[note] shell.html not found - using Emscripten's default page"
fi

stamp "3/4  Staging images"
rm -rf "$STAGE"
mkdir -p "$STAGE/img" "$OUT"
if [ -d img ]; then
    cp -r img/. "$STAGE/img/"
else
    for ext in png jpg jpeg bmp gif webp; do
        cp *."$ext" "$STAGE/img/" 2>/dev/null || true
    done
fi
ls "$STAGE/img"

stamp "4/4  Compiling main.cpp to WebAssembly (system libraries build on first run)"
# Only protect the --preload-file "dir@/img" argument from MSYS2 path translation;
# disabling it for everything breaks the em++ wrapper itself.
MSYS2_ARG_CONV_EXCL="$STAGE" em++ -v -std=c++17 $OPT main.cpp -o "$OUT/index.html" \
    "${SDL_FLAGS[@]}" \
    "${SHELL_FLAGS[@]}" \
    -sALLOW_MEMORY_GROWTH=1 \
    --preload-file "$STAGE/img@/img" \
    || { echo "[ERROR] Compilation failed."; rm -rf "$STAGE"; exit 1; }

rm -rf "$STAGE"
kill $MON 2>/dev/null || true

stamp "SUCCESS"
echo "Built $OUT/index.html. Serving on http://localhost:8080 (Ctrl+C to stop)"
cmd.exe //c start "" "http://localhost:8080/index.html" >/dev/null 2>&1 || true
python -m http.server 8080 --directory "$OUT"
