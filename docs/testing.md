# Testing

## Host build and test

```sh
cmake -S tests -B build-host -DCMAKE_BUILD_TYPE=Release
cmake --build build-host
ctest --test-dir build-host --output-on-failure
./build-host/render_preview build-host/previews
```

- The audio test drives the same feature processing at 16 and 32 kHz and checks deterministic PCM, silence and adaptive gating, frequency mapping, smoothing, changing amplitude, onset behavior, and stream discontinuities. The host FFT supplies the same natural-order bins through a C++ implementation.
- The swipe test exercises release-only triggering, tap and short movement rejection, left and right direction, vertical excursion, and cancellation.
- The visualizer test checks mode wrapping, idle movement, frequency response, palette interpolation, beat timing, framebuffer guard regions, and both quality profiles. It checks the radial margin under saturated input, kaleidoscope symmetry, aurora crest motion at 30 and 60 FPS, and morph contour winding and transition endpoints.
- The render tool feeds deterministic synthetic audio through analysis and renders all five modes at 1024 × 600. It writes the final frame after 150 frames per mode and reports elapsed host draw time.

For a GCC or Clang sanitizer run, configure a separate host build.

```sh
cmake -S tests -B build-host-sanitized -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build-host-sanitized
ctest --test-dir build-host-sanitized --output-on-failure
```

## Build results

| Validation | Result |
| --- | --- |
| ESP-IDF v5.5.4, RISC-V GCC 14.2.0, ESP32-P4 production defaults | Cross-build passed. Application image approximately 362 KiB, within the 1 MiB app partition. |
| ESP-IDF v5.5.4 with synthetic audio, diagnostics, and reduced quality | Cross-build passed. Application image approximately 334 KiB. |
| Release host tests, GCC 15.2.0 | All three passed. |
| Host AddressSanitizer and UndefinedBehaviorSanitizer, Clang 21.1.8 in C++17 mode | All three passed with strict compiler warnings. |
| Full-size host render preview | Wrote one deterministic RGB565-derived image for each of the five modes. |
| SDL3 desktop | Rebuilt the live visualizer with the refined modes. |
| Physical-board validation | Pending. No CrowPanel serial device was available. |

## Demo 3 host validation

The visualizer test also checks overlapping wave fronts, decay beyond the last shell, and one center-to-rim gold pulse across a morph transition with a repeated beat sequence. At 1024 × 600, the first 300 Spectrum frames and all 300 Radial frames of the demonstration matched the raw RGB565 output of `508286b` byte for byte in each quality profile.

A separate accelerated host run simulated 30 minutes per quality profile, switching modes every 60 seconds. Each profile rendered 54,000 full-size frames and processed 56,249 complete 16 kHz analysis windows with 1,589 detected beats. Frame guards and finite energy checks passed. The input rotated through silence, background noise, attenuated demo music, bass, percussion, a synthesized vocal-like harmonic signal, a 5.8 kHz tone, an amplitude step, sustained loud audio, and a sweep. Recorded vocals, real microphone conditions, and extended physical operation still need testing.

Demo 3 uses the same synthetic PCM and copied AAC track as Demo 2. The 67-second capture switches at 10, 20, 30 and 40 seconds. All 2,010 video frames and the audio decoded successfully.

## Desktop microphone check

Build the [live desktop target](../README.md#live-desktop-visualizer) and play music near the default microphone. Check that the artwork responds, the arrow keys wrap through the modes, F11 toggles full screen, and Esc closes the app. The SDL 3.4.2 build opened its window and received microphone samples through PulseAudio on Ubuntu 26.04 under WSLg.

## Board bring-up

1. Confirm the PCB revision and read the silicon revision over USB. Use the provisional firmware only on a compatible V1.2 or V1.3 board with v1.x silicon. Check that PSRAM and flash match the profile. [Flash and serial instructions](../README.md)
2. Observe a cold boot and several resets. The display should come up in Spectrum Bars and fill the full panel. Check panel colors, alignment, backlight, and serial diagnostics.
3. Swipe both ways through all modes, including a wrap in each direction. Check taps, small drags, diagonal drags, vertical drags, and fingers held on the panel. Repeat while music plays.
4. Play bass, midrange, and high-frequency material through a nearby speaker. Check for distinct responses, sensitivity at typical room distances, idle behavior in a quiet room, and clipping at louder levels. Verify the capture diagnostics with the real mic selected.
5. Run each mode for at least a minute with diagnostics. Record frame timing and audio publication rates. Check for visible tearing, display underruns, and capture overruns. Test touch while rendering the most expensive mode.
6. Record acoustic-to-screen latency with repeated sound transients and a high-frame-rate recording of the source cue and panel. Subtract any measured cue or speaker latency, if applicable.
7. Run an extended test with repeated mode changes and changes in sound level. Record heap minimum, remaining stack, frame timing, resets, power stability, and enclosure temperature.

Boot appearance, touch, microphone responsiveness, visual performance, and long-running stability remain open hardware acceptance checks.
