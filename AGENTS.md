# Symphony

Symphony is a standalone audio-reactive art display for the 1024 × 600 ELECROW CrowPanel Advanced 7-inch ESP32-P4. It starts in the visualizer and uses horizontal swipes for mode selection. Keep the artwork full screen and put diagnostic output on serial.

## Architecture and hardware

- The reference unit is marked `ESP32 P4-Advance HMI Display 7.0V1.1`. Use `python tools/firmware.py v11` for its GPIO24/26 PDM mic, 200 MHz HEX PSRAM and 80 MHz QIO flash. The factory software reports V1.2 despite the V1.1 PCB.
- UART0 on COM3 identified ESP32-P4 silicon v1.3. Keep ESP-IDF v5.5.4, `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` and `CONFIG_ESP32P4_REV_MIN_100=y`. Verify both image headers cover v1.0–v1.99. Never force a revision mismatch.
- Keep portable C++17 audio analysis, rendering, visualization state, and gesture recognition in `core/`. Keep ESP-IDF lifecycle and task scheduling in `main/` and revision-specific peripherals in `components/board/`.
- Check [docs/hardware.md](docs/hardware.md) against the board silkscreen before flashing. The V2 codec hardware and older PDM microphone hardware use different audio interfaces. Document the vendor source and measured results for each profile.
- Pass shared audio features to modes. Acquire and discard microphone data in memory. Keep the firmware usable without network access.

## Development

- Prefer readable fixed-size objects and allocate buffers during initialization. Honor the peripheral's DMA and cache synchronization requirements. Keep frame ownership explicit.
- Keep microphone processing ahead of optional rendering. Bound queues and waits. Keep interrupt work short, and preserve the audio producer's ability to run while the display waits for a frame boundary.
- Favor clipped, cache-friendly RGB565 primitives, reusable geometry, and elapsed-time animation. Measure bandwidth and frame pacing on hardware before adding effects that require another full-screen pass.
- Use the shared cyclic palette and elapsed-time helpers in `core/visual_detail.hpp`. Give each mode its own palette and response speeds. Feed beat pulses into bounded animation parameters and keep wave phases continuous across audio updates.
- Compare normal and reduced rendering against a deterministic host baseline. Exercise loud input and unusual canvas sizes, and use physical-board profiling to verify timing and display margins.
- Test the portable DSP, gestures, and mode rendering on the host. Build firmware with the pinned ESP-IDF and component versions. Mark testing as host, cross-build, or physical-board testing.
- Review changes before committing. Make focused commits, preserve existing edits and history, and keep build outputs and generated local SDK configuration out of Git. Push only when asked.
- Delegation is useful for independent research and disjoint implementation. Agree on interfaces and file ownership first, review the changes centrally, and integrate against the same build and tests.
- Update the hardware, architecture, testing, and performance notes when the relevant assumptions or results change. The attached board's microphone signal levels, panel and touch behavior, and sustained frame rate require physical verification.
