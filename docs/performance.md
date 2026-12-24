# Performance

## Preliminary Hardware Limitations — Unverified Until Tested

| Evidence | Value or implication |
| --- | --- |
| Manufacturer-documented board setup | V1.1 uses a 1024 × 600 panel and a bundled 32 MiB PSRAM chip per the schematic. The vendor lesson configures 360 MHz CPU and 200 MHz PSRAM. [Hardware references](hardware.md) |
| Theoretical framebuffer size | 614,400 pixels × 2 bytes = 1,228,800 bytes per RGB565 frame (1.17 MiB). Two buffers total 2.34 MiB. Symphony's three scanout buffers total 3.52 MiB before allocator overhead. |
| Theoretical framebuffer bandwidth | At 30 FPS, one full-frame write per render is 36.9 MB/s. The vendor 51 MHz timing yields a nominal 55.9 Hz scanout, averaging roughly 68.7 MB/s of RGB565 reads for active pixels. Extra geometry writes and cache traffic add to that load. |
| Engineering goals | 30 FPS for standard modes, at least 24 FPS for complex modes where feasible, and approximately 50–100 ms for an acoustic event to reach the artwork. The 60 FPS rendering setting is a stretch experiment. The configured panel timing determines visible refreshes. |
| Verified cross-build and host tests | See [testing.md](testing.md). |
| Physical measurements | Pending a board. |

PSRAM latency and contention may dominate during scanout. The display driver allocates DMA-capable scanout buffers in PSRAM and performs the required cache writeback. Internal RAM remains important for DMA descriptors, stacks, and the time-sensitive audio path. Direct drawing eliminates a framebuffer copy. Most geometry uses bounded opaque spans, lines, and triangles. Full-screen alpha blending would add destination reads, extra writes, and cache pressure. The PPA offers specialized fill, blend, scaling, rotation, and mirroring operations. It provides no programmable shader stage. [Espressif PPA reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/peripherals/ppa.html)

Scanout can contend with CPU rendering and audio processing. The conservative buffer retirement delay should be checked for tearing and bridge underruns on the installed panel. A missed refresh deadline or DMA underrun is observable over serial. Keep audio above drawing priority and check for hop gaps under the worst visual workload.

The PDM mic's sensitivity, room noise pickup, and clipping point will determine the practical gain and gate settings. V2.0 codec gain and slot selection require their own acoustic characterization. Touch polling and the release filter add tens of milliseconds in addition to the frame wait. Verify actual swipe feel with the installed GT911 panel.

Spectrum, Kaleidoscope, and Radial mostly use short strokes and bounded fills. Aurora fills overlapping ribbon strips. Morphing reuses the current outline across nested layers. Reduced quality lowers selected layer or segment counts. Profile each against the same source before adjusting CPU affinity, display timing, or the number of effects. Power and enclosure temperature need a sustained run at typical brightness and worst observed graphics and audio load.

## Visual tuning

Each mode uses its own palette, with additional traveling highlights in the three redesigned modes. The cycles keep running through silence. Rendering uses elapsed time, and there is one full-screen background pass per frame.

| Mode | Tuning location | Starting values |
| --- | --- | --- |
| Spectrum Bars | `core/spectrum.cpp` | 60 s palette cycle. Adjust the normalized band floor and gain curve to balance weak tones against room noise. The local draw envelope uses 14 ms attack and 62 ms release, after the analyzer's 35 ms and 180 ms envelope. |
| Geometric Kaleidoscope | `core/kaleidoscope.cpp` | 54 s palette cycle. Bass and beats pull shared valleys inward while tips open outward. Midrange twists the hinges and treble accents the edges. Eight sectors in normal quality and six in reduced quality. |
| Radial Spectrum | `core/radial.cpp` | 66 s palette cycle. Start with a 182 px base and 77 px maximum bar length at 1024 × 600. The renderer reserves a margin and tip clearance from the nearest actual edge. Adjust heart radius and the bass and mid envelopes together. |
| Flowing Aurora | `core/aurora.cpp` | Palette travel follows drift. A pulse takes 950 ms to cross the screen. Normal uses three 54-segment ribbons and reduced uses two 32-segment ribbons. Clipped horizontal spans fill the bands. |
| Morphing Shapes | `core/morphing.cpp` and `core/morph_contour.hpp` | 63 s palette cycle. Each target holds for 3.4 s and then blends for 5 s. The target order is star, circle, heart, and star again. Normal uses 80 rays and reduced uses 40. A gold wave sweeps 13 or 9 shells in 800 ms. Each three-pixel stroke draws its two colored edges in the same traversal as its core. |

The shared beat drive in `core/visual_detail.hpp` uses 55 ms rise and 245 ms decay constants. Check the spectral floor, maximum radial bar extension, aurora crest motion, and morph silhouette at low and high music levels on the physical display before retuning.

## Host render benchmark

These measurements cover drawing 1024 × 600 RGB565 frames on one Ryzen 5 4600H host core with GCC 15.2 and `-O3`. Each profile used identical synthetic PCM at a 30 Hz simulation step. Each value is the median of seven run means with the two builds alternated on the same pinned logical CPU. The first four modes ran for 300 frames each and Morphing for 810 frames. Units are microseconds per frame. Drawing excludes audio processing, texture upload, and display scanout.

| Mode | Normal f694cca | Normal updated | Reduced f694cca | Reduced updated |
| --- | ---: | ---: | ---: | ---: |
| Spectrum Bars | 47.7 | 48.7 | 47.0 | 46.2 |
| Geometric Kaleidoscope | 84.8 | 82.1 | 71.6 | 71.4 |
| Radial Spectrum | 83.0 | 83.4 | 58.8 | 58.8 |
| Flowing Aurora | 185.9 | 171.4 | 85.9 | 79.7 |
| Morphing Shapes | 63.6 | 61.8 | 43.5 | 42.3 |

The new renderer samples one wave in place of eight slots. Aurora remains the slowest host mode. Treat small differences as timing noise. In a separate 32 kHz host test, median analysis time across 11 alternating runs of the 67-second track was 10.37 µs per published window before and 10.17 µs after. Both reported 268 beats. No additional FFT or framebuffer is needed.

Host object sizes in bytes changed from 424 to 416 for the visualizer and 240 to 248 for the feature snapshot. The analyzer remained at 21,392. These include host ABI padding and the portable FFT implementation. They do not predict measured device heap or stack use.

Board draw time, scanout contention, and worst-case frame pacing remain to be measured.

## Serial benchmarks

Enable **Log periodic performance diagnostics over serial** under **Symphony visualizer**. Use the synthetic source for repeatable scene load, then repeat with the microphone. Hold each mode long enough for several two-second reports. `fps` is the recent submission rate and `mode_avg_fps` is the average since the last switch. Draw time covers canvas work. Presentation time includes waiting for buffer retirement and the buffer submission call. Physical scanout happens asynchronously. `audio_hz` counts feature publications and `dsp_us` estimates mean analysis time per publication. Expected publication rates follow from the hop size, about 31.25 Hz at 16 kHz or 62.5 Hz at 32 kHz before any losses. Check delayed/dropped frames, I2S queue overruns, stack headroom, internal heap minimum, and available PSRAM.

Collect back-to-back intervals for each mode with the same frame cap and brightness. Use the host preview's draw timings for desktop comparisons and regressions. Compare board FPS, latency, and resource usage only with physical measurements.
