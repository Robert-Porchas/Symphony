# Symphony

Symphony turns ambient music into full-screen generative art on an ELECROW CrowPanel Advanced 7-inch ESP32-P4. It listens through the onboard microphone and analyzes audio in memory. The artwork fills the display and continues moving during quiet passages. Swipe left to advance or right to go back. The modes wrap in both directions, and taps leave the active mode alone.

1. **Spectrum Bars** uses 48 logarithmic bands with evolving warm and cool gradients, fast attacks, and lingering peak accents.
2. **Geometric Kaleidoscope** folds a connected sheet of triangular facets around a counter-rotating crown.
3. **Radial Spectrum** places a wider circular spectrum around nested hearts that breathe with the bass.
4. **Flowing Aurora** uses bass to swell light ribbons, mids to bend them, and treble to add fine ripples. Strong transients send bright waves in opposite directions along the ribbons.
5. **Morphing Shapes** blends nested star, circle, and heart contours, reaching a new shape every 8.4 seconds. Strong transients send a gold pulse across the neon outlines in 800 ms.

Each mode has its own slow palette cycle and continues to animate in quiet passages. [Visual tuning and performance](docs/performance.md#visual-tuning)

## Hardware deployment

**Before writing anything, check the PCB silkscreen and probe the processor separately.** The label USB 2.0 identifies a USB interface. It does not specify the PCB revision. The 7-inch product name alone is insufficient. All profiles below target **ESP32-P4 silicon v1.0–v1.99 and 16 MiB flash**. Stop on any other chip family, revision, flash size, enabled Secure Boot or flash encryption. Do not override esptool's compatibility checks.

| Printed PCB | Package profile | Audio input |
| --- | --- | --- |
| **ESP32 P4-Advance HMI Display 7.0V1.1** | **`v11` (default)** | PDM clock GPIO24, data GPIO26 |
| Advanced 7-inch V1.2 or V1.3 | `v12` | PDM microphone, GPIO24/26 |
| Advanced 7-inch V2.0 with confirmed v1.x silicon | `v20` | ES7210 stereo ADC, GPIO24/22/21/25, averaged to mono |
| Unknown board, earlier PCBs or P4 v3.x | No package | Identify hardware and build a matching configuration first |

**Use `v11` for the connected board.** The rear silkscreen reads `ESP32 P4-Advance HMI Display 7.0V1.1`. UART0 on COM3 reported ESP32-P4 silicon **v1.3** and 16 MiB flash. The factory application's `Hardware=V1.2` string identifies its software profile. The printed PCB revision determines our wiring selection.

ESP-IDF v5.5.4 uses `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` and `CONFIG_ESP32P4_REV_MIN_100=y`. The packager checks both images for the v1.0–v1.99 range. The V1.1 build uses 32 MiB HEX PSRAM at 200 MHz and QIO flash at 80 MHz. Keep the generated DIO flash argument intact. The ROM loads the bootloader in DIO and the bootloader enables QIO. The original V1.1 build reached the render loop on a physical unit, but its backlight stayed off with LEDC fade service errors. The corrected build still needs a hardware check.

ELECROW's [V2 course](https://www.elecrow.com/wiki/7inch_P4_V2_IDF_17_Lesson_Course_Guide.html) describes newer silicon. The optional v20 build pairs the V2 codec with older silicon and is untested. It is **not** a universal V2 image. See [hardware sources and wiring](docs/hardware.md).

### 1. Connect the serial port

Use a data-capable cable from the computer to **UART0**. Keep stable power throughout backup, flashing and verification. The separate USB 2.0 lead is not the UART0 serial connection. Follow ELECROW's power instructions for your exact board and avoid connecting independent supplies unless supported. Close Arduino, terminal programs and other monitors using the port. Use 115200 baud, 8 data bits, no parity, 1 stop bit, no flow control for logs. The examples use 460800 baud for transfers.

On Windows, check Device Manager → Ports (COM & LPT) or run `usbipd list`. The example CH340K appeared as COM3, VID:PID 1a86:7522, bus 2-1. Recheck after moving cables. If missing, check the cable and [WCH serial driver](https://www.wch-ic.com/downloads/CH341SER_EXE.html). Use Windows directly **or** attach the bridge to WSL. Only one can own the port.

Automatic download mode normally works. If stuck at Connecting, hold BOOT, press and release RESET/EN, then release BOOT once the ROM connects. Retry the command if needed. Release BOOT and tap RESET after programming. [ELECROW UART0 guide](https://www.elecrow.com/wiki/P4_V2_Arduino_01_Print_Hello_World.html)

### 2. Prepare Windows or WSL2

**Windows PowerShell.** For a source build use the [ESP-IDF Tools Installer](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/windows-setup.html) with ESP-IDF v5.5.4 and esp32p4 tools. Open its ESP-IDF PowerShell shortcut. Use a short native checkout path without spaces. For an extracted ZIP alone, Python 3.11 with the pinned esptool also works in a fresh environment, without installing the compiler.

```powershell
# ZIP-only alternative in ordinary PowerShell with the Python launcher
py -3.11 -m venv "$HOME\symphony-env"
& "$HOME\symphony-env\Scripts\Activate.ps1"
python -m pip install esptool==4.14.0
```

**WSL2 Ubuntu.** Keep Ubuntu open. In an elevated Windows PowerShell, install usbipd-win if absent, check the current bus ID and bind the serial bridge once. Do not bind the power port.

```powershell
# Only if missing
winget install --interactive --exact dorssel.usbipd-win
usbipd list
usbipd bind --busid 2-1
```

In ordinary Windows PowerShell run `usbipd attach --wsl --busid 2-1`. Repeat attachment after physical reconnection. To return COM3 to Windows run `usbipd detach --busid 2-1`. [Microsoft USB instructions](https://learn.microsoft.com/en-us/windows/wsl/connect-usb)

In Ubuntu, use the Linux filesystem for the checkout. Install the [SDK prerequisites](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/linux-macos-setup.html). For a ZIP only, use a Python virtual environment and install esptool as above instead of installing IDF.

```bash
sudo apt update
sudo apt install git wget flex bison gperf python3 python3-pip python3-venv cmake ninja-build ccache libffi-dev libssl-dev dfu-util libusb-1.0-0 usbutils unzip
lsusb
ls -l /dev/ttyUSB* /dev/ttyACM*
sudo usermod -aG dialout "$USER"
# Start a fresh login or use newgrp dialout before accessing the port.
git clone --branch v5.5.4 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.5.4
~/esp/esp-idf-v5.5.4/install.sh esp32p4
. ~/esp/esp-idf-v5.5.4/export.sh
```

Source the export script in each new shell. Substitute the actual device path below. If lsusb sees the bridge but no tty appears, try `sudo modprobe ch341`, check `dmesg | tail`, and update WSL with `wsl --update` from Windows. If the kernel lacks support for that VID:PID, detach and use native COM3.

### 3. Clean source build or use a release ZIP

Skip the build when using a prebuilt ZIP. From the repository root in the activated SDK shell on either OS, run the V1.1 build below. The script uses Git, Python, CMake, Ninja, ESP-IDF v5.5.4 and the Espressif RISC-V GCC 14.2.0 toolchain (esp-14.2.0_20260121). No Arduino, SDL, or host audio dependencies are required. A clean build needs network access or a populated component cache. The component manager uses `dependencies.lock` for ESP-DSP 1.6.4, EK79007 1.0.2, touch 1.2.1, GT911 1.1.3 and cmake_utilities 0.5.3.

```sh
idf.py --version
riscv32-esp-elf-gcc --version
python tools/firmware.py v11
```

The helper runs `idf.py -DIDF_TARGET=esp32p4 build` in a fresh staging directory with profile-specific defaults. It leaves your local sdkconfig alone. It prints the build directory and ZIP path under `build-deploy`. Keep the matching ELF for decoded crashes. Fresh defaults select `v11`. An existing local `sdkconfig` can retain a previous board or memory configuration, so use the staging helper when switching profiles. All releases use the physical microphone, normal graphics and a 30 FPS cap.

The ZIP contains three binaries, IDF flash arguments and JSON, sdkconfig, lockfile, installer, guide and SHA-256 manifest. Extract the whole ZIP. Keep the directories intact. From inside the extracted folder run `python flash.py check`. Checksums detect corruption, not the identity of the publisher. Use trusted packages only.

### 4. Probe and save the original factory firmware

Run the commands for your OS from the extracted folder. Stop if the probe conflicts with the hardware table. The helper reads the full 16 MiB starting at zero, checks its length, verifies it against flash and creates a SHA-256 sidecar. Allow several minutes. Save both files privately outside the repository with the board identity. Never distribute the backup. It can contain credentials and device-specific settings. It does not capture eFuses or external storage.

```powershell
# Windows
python flash.py probe --port COM3
python flash.py backup --port COM3 --file "$HOME\crowpanel-factory.bin"
Get-FileHash "$HOME\crowpanel-factory.bin" -Algorithm SHA256
```

```bash
# Ubuntu
python flash.py probe --port /dev/ttyUSB0
python flash.py backup --port /dev/ttyUSB0 --file "$HOME/crowpanel-factory.bin"
(cd "$HOME" && sha256sum -c crowpanel-factory.bin.sha256)
```

### 5. Install and monitor

Only proceed after verifying the backup. Use the extracted `v11` package for this PCB. The installer checks the selected profile, device revision, flash size and security status before invoking esptool. It cannot read the PCB marking. It writes the bootloader at 0x2000, partition table at 0x8000 and application at 0x10000 using IDF's generated `flash_args`. Do not erase the whole chip first. The single-app table reserves 24 KiB NVS at 0x9000, 4 KiB PHY data at 0xf000 and 1 MiB for the app. An installation replaces the previous partition mapping.

```powershell
# Windows
python flash.py install --port COM3 --pcb v11
python -m serial.tools.miniterm COM3 115200
```

```bash
# Ubuntu
python flash.py install --port /dev/ttyUSB0 --pcb v11
python -m serial.tools.miniterm /dev/ttyUSB0 115200
```

Exit miniterm with Ctrl+]. For symbol decoding, run `idf.py -p COM3 monitor` or `idf.py -p /dev/ttyUSB0 monitor` in the staging directory containing the matching build. Tap RESET to see startup. Expect the profile name and microphone rate, then Spectrum Bars. Allow a few seconds for V2 codec settling. Check all modes, swipes and the gear with music. See [board testing](docs/testing.md).

**Windows standalone fallback.** If you have Espressif's [Windows esptool v5 executable](https://github.com/espressif/esptool/releases) and no Python installation, check the ZIP hash and verify the board and backup manually. In PowerShell from the extracted package, with esptool.exe on PATH, the equivalent commands are below. These bypass the helper's automatic checks. Use one installation method only.

```powershell
esptool.exe --chip esp32p4 -p COM3 flash-id
esptool.exe --chip esp32p4 -p COM3 get-security-info
# Only for a new backup. Choose a filename that does not exist.
esptool.exe --chip esp32p4 -p COM3 -b 460800 read-flash 0 0x1000000 "$HOME\crowpanel-factory.bin"
esptool.exe --chip esp32p4 -p COM3 -b 460800 verify-flash 0 "$HOME\crowpanel-factory.bin"
# Only after the backup and compatibility checks succeed
esptool.exe --chip esp32p4 -p COM3 -b 460800 write-flash --flash-mode dio --flash-freq 80m --flash-size 16MB 0x2000 bootloader/bootloader.bin 0x8000 partition_table/partition-table.bin 0x10000 symphony.bin
```

Use a serial terminal at COM3, 115200 8N1 and no flow control for monitoring. To restore with this executable, use the restore commands below with `esptool.exe` in place of `python -m esptool` and the v5 spellings `write-flash`, `--flash-size` and `verify-flash`.

### 6. Updates, rollback and troubleshooting

- Archive the known-good ZIP and matching ELF. For an existing Symphony installation with the same partition layout and compatible bootloader, run `python flash.py update --port COM3 --pcb v11` from the new ZIP. This writes only the application. Substitute the Linux port or matching profile as appropriate. For changed layouts, use the full install. For rollback, install the previous known-good package using the same procedure. There is no OTA fallback slot.
- To restore the original board, confirm the backup hash, size and board identity first. Close the monitor. The following commands overwrite **all** flash. Run only on the original unencrypted board, with unchanged security settings. Never use force or burn eFuses.

```powershell
python -m esptool --chip esp32p4 -p COM3 -b 460800 write_flash --flash_size keep 0 "$HOME\crowpanel-factory.bin"
python -m esptool --chip esp32p4 -p COM3 verify_flash 0 "$HOME\crowpanel-factory.bin"
```

```bash
python -m esptool --chip esp32p4 -p /dev/ttyUSB0 -b 460800 write_flash --flash_size keep 0 "$HOME/crowpanel-factory.bin"
python -m esptool --chip esp32p4 -p /dev/ttyUSB0 verify_flash 0 "$HOME/crowpanel-factory.bin"
```

- **Port busy or permission denied** — close other serial programs, check Windows versus WSL ownership and dialout membership. For transfer errors add `--baud 115200` to the helper command and check power and cable quality.
- **Blank screen with `Fade service not installed`** — update to the corrected V1.1 package. The backlight now uses direct PWM duty updates on GPIO31. After resetting, check for `PSRAM initialized`, `EK79007 ready`, `Scanout ready`, `First frame submitted` and `Backlight enabled` in the 115200-baud log. If the screen stays dark, save the full startup log and note whether the panel lights up at all. [Display validation steps](docs/testing.md#v11-backlight-regression)
- **Blank screen or reboot loop** — capture the first reset log, confirm silicon revision, PSRAM initialization and board profile. Do not increase clock rates to fix boot failures. If needed, re-enter download mode and restore a known-good image.
- **Touch or audio failure** — check GT911 on GPIO45/46, the profile name and microphone initialization logs. ES7210 address 0x41 is specific to the V2 path. A wrong profile can abort initialization before the backlight comes on. Check the PCB before retrying.
- **Dependency or SDK errors** — confirm the SDK version and recursive submodules, use the correct activated terminal and check registry access. On Ubuntu, missing OpenOCD libraries may require libftdi1-2, libhidapi-hidraw0 and libhidapi-libusb0. Use `idf.py menuconfig` in a separate staging directory for optional diagnostics, then rebuild there.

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
