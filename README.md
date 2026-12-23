# Symphony

Symphony turns ambient music into full-screen generative art on an ELECROW CrowPanel Advanced 7-inch ESP32-P4. It listens through the onboard microphone and analyzes audio in memory. The artwork fills the display and continues moving during quiet passages. Swipe left to advance or right to go back. The modes wrap in both directions, and taps leave the active mode alone.

1. **Spectrum Bars** uses 48 logarithmic bands with evolving warm and cool gradients, fast attacks, and lingering peak accents.
2. **Geometric Kaleidoscope** folds a connected sheet of triangular facets around a counter-rotating crown.
3. **Radial Spectrum** places a wider circular spectrum around nested hearts that breathe with the bass.
4. **Flowing Aurora** uses bass to swell light ribbons, mids to bend them, and treble to add fine ripples. Strong transients send bright waves in opposite directions along the ribbons.
5. **Morphing Shapes** blends nested star, circle, and heart contours, reaching a new shape every 8.4 seconds. Strong transients send a gold pulse across the neon outlines in 800 ms.

Each mode has its own slow palette cycle and continues to animate in quiet passages. [Visual tuning and performance](docs/performance.md#visual-tuning)

## Hardware

The provisional target is the 1024 × 600 CrowPanel Advanced 7-inch ESP32-P4 **PCB V1.2 or V1.3**, with the pre-v3 ESP32-P4 v1.x silicon profile. The firmware uses the PDM mic on those boards. Check the PCB silkscreen before flashing. V2.0 uses an ES7210 audio ADC and needs a separate board profile. [Hardware details and vendor references](docs/hardware.md)

## Build and flash

Use **ESP-IDF v5.5.4** and its ESP32-P4 RISC-V GCC 14.2.0 toolchain (Espressif build `20260121`). Follow the SDK's host prerequisites for your OS. The component manager resolves the pinned ESP-DSP, EK79007, and GT911 versions on the first build. [ESP-IDF setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/index.html)

```sh
git clone --branch v5.5.4 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.5.4
~/esp/esp-idf-v5.5.4/install.sh esp32p4
. ~/esp/esp-idf-v5.5.4/export.sh
idf.py set-target esp32p4
idf.py build
```

For a confirmed V1.2/V1.3 board, replace `/dev/ttyACM0` with its serial port. Press Ctrl+] to leave the monitor.

```sh
idf.py -p /dev/ttyACM0 flash monitor
idf.py -p /dev/ttyACM0 monitor
```

`idf.py menuconfig` shows the active profile under **Symphony board**. V1.2/V1.3 is the only implemented profile. **Symphony visualizer** contains the frame-rate cap, reduced graphics quality, serial diagnostics, and the explicit **Use synthetic music (development)** option. Rebuild and flash after changing an option. Production defaults use the onboard microphone. Spectrum Bars is selected at each restart.

For a separate diagnostic build with synthetic music, use its own config file and build directory.

```sh
idf.py -B build-synthetic -DSDKCONFIG=build-synthetic/sdkconfig menuconfig
idf.py -B build-synthetic build
```

Enable synthetic music and performance diagnostics in that menu. Keep the profile appropriate to the physical board even when using the synthetic source.

## Host tests and previews

A C++17 compiler and CMake 3.16 or later build the portable code without the SDK.

```sh
cmake -S tests -B build-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-host
ctest --test-dir build-host --output-on-failure
./build-host/render_preview build-host/previews
```

The preview writes five RGB565-derived PPM images and reports host draw times using the same visualizers and synthetic audio pipeline as the firmware.

To add a mode, define its state in `core/visualizer.hpp` and its `draw` method in a mode source file. Add the mode to the ordered registry and include the source in both CMake targets. A mode receives the latest audio features, elapsed time, frame delta, and beat envelope. [Architecture](docs/architecture.md)

## Live desktop visualizer

Open Symphony in a resizable window and play music through speakers near your computer's default microphone. Left and Right cycle through the visualizers, F11 toggles full screen, and Esc exits. The app processes microphone samples locally in memory.

From the project root, run the launcher to build and start the desktop app.

```sh
./run-live.sh
```

The launcher needs CMake, a C++17 compiler and SDL 3.2 or later. It reuses local SDL3 and PulseAudio libraries under `build-live/deps` when available. Otherwise it uses the system installation. On Ubuntu 26.04, the SDL development package is `libsdl3-dev`. [SDL audio API](https://wiki.libsdl.org/SDL3/SDL_OpenAudioDeviceStream)

On WSLg, the Linux window appears on the Windows desktop and the microphone comes through PulseAudio. If the artwork stays in its quiet animation while music is playing, check the Windows default input and allow desktop apps to access the microphone. [WSLg audio forwarding](https://github.com/microsoft/wslg#pulseaudio) · [Windows microphone settings](https://support.microsoft.com/en-us/windows/privacy/turn-on-app-permissions-for-your-microphone-in-windows)

## Adjusting sensitivity

Tap or click the faint gear in the top-left corner. Drag **Sensitivity** between 0.0× and 4.0×, then tap the gear or anywhere outside the panel to close it. The default is 1.0×. Zero leaves the ambient animation running. Higher values lift quieter sounds and make color accents easier to trigger. The setting applies to all five modes until you restart Symphony. It does not change microphone gain.

## Tuning musical accents

Ordinary beats still drive the geometry. Aurora and Morphing each reserve one traveling color accent for a transient that clears both a minimum and a threshold relative to recent beats. Adjust the two compile-time presets in [visual_pulse.hpp](core/visual_pulse.hpp). The desktop launcher rebuilds after edits.

| Setting | Aurora | Morphing |
| --- | ---: | ---: |
| Sensitivity multiplier | 1.00 | 1.00 |
| Contrast relative to recent beats | 1.75× | 1.85× |
| Weight of each new beat in the moving average | 18% | 16% |
| Minimum transient score | 0.62 | 0.65 |
| Cooldown from launch | 600 ms | 675 ms |
| Attack / release at a point | 140 / 170 ms | 80 / 110 ms |
| Travel time | 950 ms | 800 ms |
| Maximum pulse intensity | 100% | 100% |
| Earliest next pulse including travel and fade | 1,120 ms | 910 ms |

Increase contrast if steady percussion triggers too often. Increase sensitivity if quiet passages miss clear accents. Leave the noise gate and ordinary beat response alone when adjusting color effects. On the reference host track, major waves fell from 40 to 5 in Aurora and from 108 to 14 in Morphing. [Measurements and limitations](docs/performance.md#host-render-benchmark)

## Status

Check the microphone at several distances and playback levels on the physical board. Compare color timing against isolated hits, sustained vocals, and dense percussion while monitoring frame pacing, audio overruns and stack headroom. [Testing and board bring-up](docs/testing.md)
