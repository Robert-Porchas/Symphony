# Performance

## Preliminary Hardware Limitations — Unverified Until Tested

| Evidence | Value or implication |
| --- | --- |
| Manufacturer-documented board setup | V1.2 uses a 1024 × 600 panel and a bundled 32 MiB PSRAM chip per the schematic. The vendor lesson configures 360 MHz CPU and 80 MHz PSRAM. [Hardware references](hardware.md) |
| Theoretical framebuffer size | 614,400 pixels × 2 bytes = 1,228,800 bytes per RGB565 frame (1.17 MiB). Two buffers total 2.34 MiB. Symphony's three scanout buffers total 3.52 MiB before allocator overhead. |
| Theoretical framebuffer bandwidth | At 30 FPS, one full-frame write per render is 36.9 MB/s. The vendor 51 MHz timing yields a nominal 55.9 Hz scanout, averaging roughly 68.7 MB/s of RGB565 reads for active pixels. Extra geometry writes and cache traffic add to that load. |
| Engineering goals | 30 FPS for standard modes, at least 24 FPS for complex modes where feasible, and approximately 50–100 ms for an acoustic event to reach the artwork. The 60 FPS rendering setting is a stretch experiment. The configured panel timing determines visible refreshes. |
| Verified cross-build and host tests | See [testing.md](testing.md). |
| Physical measurements | Pending a board. |

PSRAM latency and contention may dominate during scanout. The display driver allocates DMA-capable scanout buffers in PSRAM and performs the required cache writeback. Internal RAM remains important for DMA descriptors, stacks, and the time-sensitive audio path. Direct drawing eliminates a framebuffer copy. Most geometry uses bounded opaque spans, lines, and triangles. Full-screen alpha blending would add destination reads, extra writes, and cache pressure. The PPA offers specialized fill, blend, scaling, rotation, and mirroring operations. It provides no programmable shader stage. [Espressif PPA reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/peripherals/ppa.html)

Scanout can contend with CPU rendering and audio processing. The conservative buffer retirement delay should be checked for tearing and bridge underruns on the installed panel. A missed refresh deadline or DMA underrun is observable over serial. Keep audio above drawing priority and check for hop gaps under the worst visual workload.

The PDM mic's sensitivity, room noise pickup, and clipping point will determine the practical gain and gate settings. V2.0 codec gain and slot selection require their own acoustic characterization. Touch polling and the release filter add tens of milliseconds in addition to the frame wait. Verify actual swipe feel with the installed GT911 panel.

Spectrum, Kaleidoscope, and Radial mostly use short geometric strokes and bounded fills. Aurora fills overlapping ribbon strips, and Morphing varies contour and fill density. Reduced quality lowers selected layer or segment counts. Profile each against the same source before adjusting CPU affinity, display timing, or the number of effects. Power and enclosure temperature need a sustained run at typical brightness and worst observed graphics and audio load.

## Serial benchmarks

Enable **Log periodic performance diagnostics over serial** under **Symphony visualizer**. Use the synthetic source for repeatable scene load, then repeat with the microphone. Hold each mode long enough for several two-second reports. `fps` is the recent submission rate and `mode_avg_fps` is the average since the last switch. Draw time covers canvas work. Presentation time includes waiting for buffer retirement and the buffer submission call. Physical scanout happens asynchronously. `audio_hz` counts feature publications and `dsp_us` estimates mean analysis time per publication. Expected publication rates follow from the hop size, about 31.25 Hz at 16 kHz or 62.5 Hz at 32 kHz before any losses. Check delayed/dropped frames, I2S queue overruns, stack headroom, internal heap minimum, and available PSRAM.

Collect back-to-back intervals for each mode with the same frame cap and brightness. Use the host preview's draw timings for desktop comparisons and regressions. Compare board FPS, latency, and resource usage only with physical measurements.
