# Architecture

| Layer | Location | Responsibility |
| --- | --- | --- |
| Board | `components/board` | Display rails and timings, GT911 transport, I2S DMA acquisition, frame ownership and presentation |
| Portable application | `core` | DSP, synthetic samples, swipe recognition, drawing primitives, mode lifecycle and artwork |
| Firmware runtime | `main` | Startup, FreeRTOS task scheduling, feature exchange, display pacing, serial diagnostics |
| Host tools | `tests`, `tools` | Test portable code, render deterministic previews, and run the visualizer with a desktop microphone |

## Audio and task scheduling

I2S runs from DMA. A priority-6 task reads one 512-sample hop at a time into a fixed PCM buffer and processes it before reading the next. The analyzer reuses the last hop for a 1024-sample Hann window. It removes the mean, computes one FFT, aggregates 48 logarithmic bands, and computes bass, mids, treble, RMS, peak, and onset strength. Embedded FFT calls use ESP-DSP. Host tests use a portable radix-2 FFT with the same windowing and feature calculations.

Attack and release have separate time constants. An adaptive floor tracks quiet broadband input, with a bounded gain reference that limits sensitivity during room noise. Spectral flux and bass/energy changes produce a rate-limited onset event. The current preset is 16 kHz for PDM or ES7210 capture and 32 kHz for synthetic audio. At 16 kHz the window spans 64 ms and updates every 32 ms.

A single-element FreeRTOS queue replaces stale features in bounded time. A monotonically increasing beat sequence lets the renderer notice onsets that arrived between successive frames and use each new beat once. Several onsets during a long render stall coalesce into one reaction. On an audio dropout the capture task discards the saved half-window, and the renderer uses idle features when the snapshot is over 200 ms old. Synthetic generation is selected at build time. PCM samples stay in DMA, the audio task, and the analyzer.

DSP and acquisition share a task so there is no second PCM queue. A shared task is appropriate while DSP stays well within the 32 ms hop interval and the driver reports no overruns. If measurements show otherwise, give capture a dedicated higher-priority task with a bounded hop buffer and explicit discontinuity signaling. Core placement is left to the scheduler while gathering the first measurements.

## Display and navigation

The priority-3 render task alone acquires, draws, and presents the current framebuffer. The EK79007 DPI driver allocates DMA-capable RGB565 buffers in PSRAM. The renderer draws directly into an available buffer and passes its address to the driver, which writes back cache and selects the next DMA source. The retiring buffer is unavailable until two callbacks after submission. On pre-v3 silicon the callbacks follow DMA completion and rearm. Triple buffering lets the task draw while the previously displayed buffer retires. A timeout leaves ownership intact. [ESP-IDF DPI implementation](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_lcd/dsi/esp_lcd_panel_dpi.c)

Touch has a priority-4 task with a 16 ms poll interval and two empty polls to establish release. The recognizer commits a horizontal swipe on release after at least 72 pixels of net travel with sufficient separation from the maximum vertical movement. Multitouch or I2C failure cancels the gesture until release. The renderer applies pending swipes at frame boundaries, then updates and draws the active mode using elapsed time. Switching is immediate. Mode-local state is recreated on entry. Persistent mode selection is deferred until the board's timing and storage behavior can be measured.

Serial instrumentation, when enabled, reports per-mode draw and presentation time, frame pacing, publication rate, DMA overruns, heap free and minimum, and remaining task stack. The scanout and artwork are independent of diagnostics.

## Settings and input

The board and SDL desktop use the same 1024 × 600 logical coordinates. The gear is blended into the finished RGB565 frame at 35% opacity with a 56 × 56 touch target. A contact captured by the panel cannot trigger a swipe. The touch task publishes the latest settings through a one-element static queue. The render task reads without waiting. No changes are written to flash.

For another numeric modifier, add a row to `kSliders` in `core/settings.hpp`, expose a named getter, and wire it to the relevant effect. The panel draws a row and derives its hit region from the same index. Values use tenths and the readout supports 0.0 through 9.9. Sensitivity adjusts a private copy of normalized features, with a soft knee above 1×. It also multiplies the accent detector's sensitivity after the recent mean is measured.

## Visual animation

The renderer receives the same smoothed audio features on desktop and firmware. Each mode uses its own response curves. The animation layer allows the analyzer's band and energy tails to decay after the silence gate changes. It filters a sequenced beat into a bounded rise and release shared across modes. The analyzer also saves four times the positive difference between the current flux and its preceding moving average at the detected beat. Flux already combines positive spectral, bass and normalized energy changes. The score can exceed one. If RMS fell by more than 15% since the previous hop, the score is zero to suppress spectral leakage from abrupt cutoffs. The original beat sequence and envelopes are unchanged. Latching the score until the next beat lets a newer hop replace the queue entry without losing the attack. Only the first frame observing a new audible beat receives this score as `Frame::strike`.

Each affected mode compares the sensitivity-scaled score with the larger of the minimum and the previous mean times contrast. Positive candidates update that mean even during cooldown. A gap of two seconds clears the reference on the next candidate. Silence and timer expiry cannot start an accent. The initial strength scales from 60% of the configured maximum at threshold to full intensity at about 1.91 times threshold. A single crest travels with elapsed time. Each sample uses smoothstep for attack and release around its arrival time. The crest must finish its tail and clear the launch cooldown before another can start. Switching modes resets the local state.

Aurora follows its own motion targets and advances the wave phase continuously. This addresses abrupt jumps from applying newly published features directly to the vertices.

`core/visual_detail.hpp` holds the shared phase and envelope helpers, the periodic RGB palette interpolation, and the trigonometry table. The palette interpolates geometry colors before quantizing to RGB565. Each mode still paints one background per frame. The radial heart and morph target contours use fixed compile-time arrays. Morph contours share an origin and vertex rays so the interpolation preserves winding through a complete star, circle, and heart cycle.

## Desktop microphone and display

The optional SDL3 target uses the default system recording device. SDL converts its stream to 32 kHz mono signed 16-bit PCM. The capture callback accumulates one analysis hop at a time and publishes the latest complete feature snapshot. The window thread copies that snapshot, then renders into an RGB565 streaming texture at up to 60 FPS, preserving the firmware canvas aspect ratio. Only this host target links SDL. [SDL recording stream](https://wiki.libsdl.org/SDL3/SDL_OpenAudioDeviceStream)
