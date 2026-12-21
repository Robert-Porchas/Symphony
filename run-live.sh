#!/bin/sh
# Build and run the desktop visualizer with the default microphone.
set -eu

root=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
build="$root/build-live"

if ! command -v cmake >/dev/null 2>&1; then
    echo "Install CMake and a C++17 compiler to run Symphony." >&2
    exit 1
fi

# Prefer locally extracted SDL3 and PulseAudio libraries when present.
# Otherwise CMake and the runtime loader use the system installation.
for libs in "$build"/deps/usr/lib/*; do
    if [ -f "$libs/cmake/SDL3/SDL3Config.cmake" ]; then
        export SDL3_DIR="$libs/cmake/SDL3"
        export LD_LIBRARY_PATH="$libs:$libs/pulseaudio${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        break
    fi
done

# CMake's build step also detects changes to the project configuration.
if [ ! -x "$build/symphony_live" ] || ! grep -q '^SYMPHONY_LIVE:BOOL=ON$' "$build/CMakeCache.txt"; then
    cmake -S "$root/tests" -B "$build" -DCMAKE_BUILD_TYPE=Release -DSYMPHONY_LIVE=ON
fi
cmake --build "$build" --target symphony_live --parallel
exec "$build/symphony_live"
