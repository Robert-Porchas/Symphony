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
- The settings test checks slider capture and limits, gear opacity, swipe recovery, and sensitivity across all five modes. Confirm gear placement and drag accuracy on the physical touchscreen.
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
| ESP-IDF v5.5.4, RISC-V GCC 14.2.0, ESP32-P4 production defaults | Cross-build passed. Application image 373,616 bytes, within the 1 MiB app partition. |
| ESP-IDF v5.5.4, V1.1 PDM profile, P4 v1.x | Clean cross-build passed. Application 373,632 bytes, bootloader 23,952 bytes, partition table 3,072 bytes. Both headers specify v1.0–v1.99. |
| ESP-IDF v5.5.4, V1.1 backlight fix | Clean cross-build passed. Application 374,576 bytes. Both image headers and checksums passed for P4 v1.0–v1.99. The linked application uses the direct duty APIs and has no combined duty or fade-service call. All four host tests and both flash-helper tests passed. |
| ESP-IDF v5.5.4, V2.0 ES7210 profile, P4 v1.x | Clean cross-build passed. Application 377,664 bytes, bootloader 22,912 bytes, partition table 3,072 bytes. |
| Previous ESP-IDF v5.5.4 with synthetic audio, diagnostics, and reduced quality | Cross-build passed. Application image 344,400 bytes. |
| Release host tests, GCC 15.2.0 | All four passed. |
| Host AddressSanitizer and UndefinedBehaviorSanitizer, Clang 21.1.8 in C++17 mode | All four passed with strict compiler warnings. |
| Full-size host render preview | Wrote one deterministic RGB565-derived image for each of the five modes. |
| SDL3 desktop | Rebuilt the live visualizer with the refined modes. |
| Physical-board validation | Windows COM3 ROM probe confirmed P4 v1.3, 16 MiB flash, encryption and Secure Boot disabled. Owner confirmed V1.1 PCB. Factory log reported software profile V1.2, 32 MiB PSRAM, EK79007 and GT911. Full flash backup matched the device digest. The owner flashed the original Symphony V1.1 build and reported a black screen with repeated LEDC fade-service errors. The corrected build awaits physical validation. |

## Demo 4 host validation

The audio tests verify that the transient score survives replacement snapshots and rejects falling edges. The visualizer tests check repeated attacks, inactive cooldowns, relative intensity, wave completion during a morph, and selectivity with synthetic music at 8% and 100% PCM amplitude at 16 and 32 kHz. The first 900 RGB565 frames (Spectrum, Kaleidoscope, Radial) matched `f694cca` byte for byte in each quality profile.

The 67-second, 1024 × 600 capture reused Demo 3's 32 kHz PCM and copied its AAC track. At 30 FPS, Aurora accepted 5 of 40 events in seconds 30–40, and Morphing accepted 14 of 108 from second 40 onward. The repeating fixture produced regular two-second spacing. A second fixture used a plucked melody and isolated percussion with a quiet break and drop. Each 12-second segment went from 23 launches to 3 at 2.03, 8.03, and 10.53 seconds. The quieter hit at 4.75 seconds did not launch a wave. These are simulated frame times, not acoustic latency. Both MP4s passed a full decode.

A separate accelerated host run simulated 30 minutes per quality profile, switching modes every 60 seconds. Each profile rendered 54,000 full-size frames and processed 56,249 complete 16 kHz analysis windows with 1,589 detected beats. Frame guards and finite energy checks passed. The input rotated through silence, background noise, attenuated demo music, bass, percussion, a synthesized vocal-like harmonic signal, a 5.8 kHz tone, an amplitude step, sustained loud audio, and a sweep. Recorded vocals, real microphone conditions, and extended physical operation still need testing.

## Desktop microphone check

Build the [live desktop target](../README.md#live-desktop-visualizer) and play music near the default microphone. Check that the artwork responds, the arrow keys wrap through the modes, F11 toggles full screen, and Esc closes the app. The SDL 3.4.2 build opened its window and received microphone samples through PulseAudio on Ubuntu 26.04 under WSLg.

## V1.1 backlight regression

The original image initialized PWM at duty zero and called `ledc_set_duty_and_update()` after submitting a frame and observing scanout callbacks. ESP-IDF v5.5.4 checks for fade-channel state inside that function. The missing fade service caused the update to fail before changing the duty, leaving the backlight off. The render task retried on each eligible frame. Reaching that call shows the old image got past PSRAM and panel init and received refresh callbacks. It does not establish that the glass showed valid pixels.

The fix uses the same `ledc_set_duty()` and `ledc_update_duty()` sequence as ELECROW's V1.1 example. A single task makes one startup attempt after the first submitted frame and two refresh callbacks. The board reports any failure at its source, and rendering can continue. GPIO31 stays active high with the PLL clock, 30 kHz PWM, low-speed timer 0, channel 0 and 11-bit duty. [ESP-IDF v5.5.4 LEDC guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/peripherals/ledc.html) · [ELECROW V1.1 display setup](hardware.md#v11-reference-unit)

The V1.1 EK79007 driver uses DCS software reset and the bundled initialization sequence. The LDO voltages, MIPI lane rate, pixel clock and porches match the V1.1 examples. ESP-IDF allocates the three RGB565 framebuffers in DMA-capable PSRAM and synchronizes the cache on frame submission. The build retains the boot-time PSRAM test.

1. Apply the corrected application from the matching V1.1 package, then capture serial output at 115200 baud from reset.
2. Look for `PSRAM initialized: 33554432 bytes`, `EK79007 ready` and `Scanout ready: 3 PSRAM buffers, 1228800 bytes each`.
3. Confirm that `First frame submitted` and `Backlight enabled: duty 1460` each appear once, the fade errors are gone, and Spectrum Bars appears. Swipe through the five modes with music playing.
4. If the backlight comes on and the panel stays blank, use a solid RGB565 frame in a diagnostic build to isolate scanout from visualization rendering. If the backlight stays off despite the success message, check the GPIO31 PWM signal and the backlight supply.

## Board bring-up

1. Confirm the PCB revision and read the silicon revision over USB. Use the provisional firmware only with a matching PCB profile and v1.x silicon. Check that PSRAM and flash match the profile. [Flash and serial instructions](../README.md)
2. Observe a cold boot and several resets. The display should come up in Spectrum Bars and fill the full panel. Check panel colors, alignment, backlight, and serial diagnostics.
3. Swipe both ways through all modes, including a wrap in each direction. Check taps, small drags, diagonal drags, vertical drags, and fingers held on the panel. Repeat while music plays.
4. Play bass, midrange, and high-frequency material through a nearby speaker. Check for distinct responses, sensitivity at typical room distances, idle behavior in a quiet room, and clipping at louder levels. Verify the capture diagnostics with the real mic selected.
5. Run each mode for at least a minute with diagnostics. Record frame timing and audio publication rates. Check for visible tearing, display underruns, and capture overruns. Test touch while rendering the most expensive mode.
6. Record acoustic-to-screen latency with repeated sound transients and a high-frame-rate recording of the source cue and panel. Subtract any measured cue or speaker latency, if applicable.
7. Run an extended test with repeated mode changes and changes in sound level. Record heap minimum, remaining stack, frame timing, resets, power stability, and enclosure temperature.

Boot appearance, touch, microphone responsiveness, visual performance, and long-running stability remain open hardware acceptance checks.
