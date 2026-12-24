# Hardware profiles

The purchased listing identifies the ELECROW CrowPanel Advanced 7-inch ESP32-P4 family. Match the unit's PCB revision silkscreen and the chip revision from its boot log or an esptool probe before flashing. A UART0 probe reported silicon v1.3 and 16 MiB flash. The factory firmware identified its profile as V1.2 and logged 32 MiB HEX PSRAM at 200 MHz, a 360 MHz CPU, QIO 80 MHz flash, EK79007 and GT911. These are observations of the vendor application. The USB bridge cannot identify the PCB or microphone. Symphony has not yet run on the board. [Purchased listing](https://www.amazon.com/dp/B0H5K6W1C3), [ELECROW product wiki](https://www.elecrow.com/wiki/CrowPanel_Advanced_7inch_ESP32-P4_HMI_AI_Display_1024x600_IPS_Touch_Screen_with_WiFi6_Compatible_with_ArduinoLVGL.html)

| PCB identification | Audio path | Firmware status |
| --- | --- | --- |
| V1.2 / V1.3 | Single PDM microphone, I2S0 | Provisional profile. ELECROW directs V1.3 owners to V1.2 examples. |
| V1.1 | Single PDM microphone, I2S0 | Default `v11` profile, cross-built. Physical validation pending. |
| V1.0 | See the matching vendor lesson and schematic | Pending separate review and bring-up. |
| V2.0 | Dual microphones through ES7210 ADC. ES8311 handles the output path. | Provisional ES7210 capture with v1.x silicon. No v3.x image. |

[Vendor repository at b259a049](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a)

## V1.1 reference unit

The owner confirmed the marking `ESP32 P4-Advance HMI Display 7.0V1.1`. Use the [V1.1 schematic and PCB](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/7018069957b434fd0ecdd7746207b1dd1f8a960b/Eagle_SCH%26PCB/1.1), [display](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V1.1/idf-code/Lesson07-Turn_on_the_screen), [touch](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V1.1/idf-code/Lesson09-LVGL_Lighting_Control) and [recording](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V1.1/idf-code/Lesson11-Playback_After_Recording) examples. The display, touch and microphone rows below apply to V1.1 as well. The board routes LCD reset to GPIO41, which the vendor driver leaves unused. R184 bypasses the optional GPIO29 backlight switch. Use GPIO31 for PWM. The PDM receiver uses BCLK divider 8. No ES7210 initialization is needed.

U7 is an ESP32-P4NRW32 and IC10 is a W25Q128JVSIQ. Use 32 MiB HEX PSRAM at 200 MHz and 16 MiB QIO flash at 80 MHz, consistent with the factory boot log. The [ESP-IDF v5.5.4 revision choices](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_hw_support/port/esp32p4/Kconfig.hw_support) offer v1.0 as the highest minimum compatible with v1.3 on the pre-v3 path. Both images exclude 0.x and 3.x silicon.

One SDK difference needs a physical check. ELECROW's v5.4.2 lesson selects 1.9 V for PSRAM LDO2. Symphony follows the [v5.5.4 LDO configuration](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_hw_support/port/esp32p4/Kconfig.ldo) at 1.8 V. Check the boot memory test and sustained scanout under microphone load. Stop on memory errors and capture the serial log. Do not override the regulator settings.

## V1.2 / V1.3 defaults

| Function | Provisional values |
| --- | --- |
| ESP32-P4 SoC | Pre-v3 SDK branch, allowable chip revision v1.0 through v1.99. CPU configured at 360 MHz. |
| Flash and PSRAM | Schematic V1.2 has a 16 MiB W25Q128 and ESP32-P4NRW32 with 32 MiB in-package PSRAM. Firmware uses DIO flash at 80 MHz and 80 MHz PSRAM. ESP-IDF selects the P4 HEX PSRAM mode. |
| LCD | EK79007 1024 × 600 RGB565, MIPI-DSI bus 0 with 2 lanes at 900 Mbps, DBI VC 0 with 8-bit commands and data. Pixel clock 51 MHz. H back porch / pulse / front porch 160 / 70 / 160. V 23 / 10 / 12. LCD reset GPIO unset per vendor. |
| Power and backlight | LDO3 at 2.5 V supplies DSI PHY. LDO4 at 3.3 V supplies the touch IO domain. GPIO31 drives an active-high 30 kHz LEDC signal. |
| Touch | GT911 on I2C0, SDA GPIO45, SCL GPIO46, 400 kHz. Active-low reset GPIO40 and INT GPIO42. Tries 0x5D then 0x14. Landscape coordinates use the vendor's identity transform. |
| Microphone | I2S0 PDM RX, clock GPIO24, data GPIO26, 16 kHz mono 16-bit PCM, left slot, 8S downsampling, 35.5 Hz high-pass. Six DMA buffers, 256 frames each. |

The display uses the vendor power-up and timing values with Espressif's EK79007 initialization sequence. The V1.2 schematic shows the GPIO29 backlight supply switch bypass populated, and the vendor examples leave that pin alone. Symphony likewise drives GPIO31 for brightness. The firmware exposes three driver-managed scanout buffers, replacing the vendor lesson's LVGL buffer and transfer path.

[Display lesson](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a/example/V1.2/idf-code/Lesson07-Turn_on_the_screen), [touch and LVGL lesson](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a/example/V1.2/idf-code/Lesson09-LVGL_Lighting_Control), [microphone lesson](https://www.elecrow.com/wiki/P4_IDF_11_Playback_After_Recording.html), [V1.2 schematic](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a/Eagle_SCH%26PCB/1.2)

## V2.0 deployment profile

ELECROW's [integrated display and touch example](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V2.0/idf-code/Lesson09-LVGL_Lighting_Control) uses the same EK79007 timings, rails, backlight and GT911 connections as above. The [recording lesson](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/blob/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V2.0/idf-code/Lesson11-Playback_After_Recording/peripheral/bsp_audio/bsp_audio.c) supplies ES7210 register settings. The ADC shares I2C0 with touch at a per-device 100 kHz. GPIO30 holds the amplifier muted. I2S0 supplies 256× MCLK and reads two 16-bit Philips slots at 16 kHz. After settling, average the channels with a 32-bit sum. Confirm the 30 dB gain, slot mapping, phase and absence of clipping on the actual board.

The [vendor V2 example configuration](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/blob/7018069957b434fd0ecdd7746207b1dd1f8a960b/example/V2.0/idf-code/Lesson07-Turn_on_the_screen/sdkconfig) selects the v3.x silicon family and faster PSRAM. This release deliberately retains the probed v1.x family, 360 MHz CPU, internal RC slow clock, HEX 80 MHz PSRAM and DIO 80 MHz flash. Confirm PSRAM initialization and the memory test again when Symphony first boots. No package supports silicon v3.2.

## Adding a board profile

Keep pin assignments, peripheral configuration, and SoC settings specific to the PCB. Add the profile under `components/board`, keeping the `board.hpp` contract of mono PCM, landscape touch samples, and owned scanout buffers. Check the bundled silicon range before changing the SDK settings. The current pre-v3 and v3.x SDK images cover mutually exclusive silicon families. [Espressif chip revision configuration](https://github.com/espressif/esp-idf/blob/v5.5.4/components/esp_hw_support/port/esp32p4/Kconfig.hw_support)

For V2.0, the schematic shows ES7210 at I2C address 0x41 with microphones on channels 1 and 2. MCLK is GPIO24, BCLK GPIO22, LRCLK GPIO21, and the primary ADC data input is GPIO25. GPIO26 is the second codec data line. Verify the stereo mix against individual channel levels. Bring up the panel and touch independently on that revision. Verify the physical silicon and slow-clock source before choosing the SDK. Espressif specifies SDK 5.5.5 or later when using an external 32 kHz crystal on the v3.2 chip. [V2.0 schematic](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a/Eagle_SCH%26PCB/2.0), [Espressif v3.2 advisory](https://documentation.espressif.com/AR2026-004_Compatibility_Advisory_for_ESP32-P4_Chip_Revision_v3.2_EN.html)

## Source and dependency provenance

- ESP-IDF v5.5.4 commit `735507283d5b2f9fb363a1901172dbd9e847945d`, Apache-2.0 with individual bundled component notices. [SDK source and license](https://github.com/espressif/esp-idf/tree/v5.5.4)
- ESP-DSP 1.6.4, Apache-2.0. [Registry entry](https://components.espressif.com/components/espressif/esp-dsp/versions/1.6.4)
- `esp_lcd_ek79007` 1.0.2, `esp_lcd_touch_gt911` 1.1.3, and `esp_lcd_touch` 1.2.1, Apache-2.0. Preserve the components' upstream notices with source distributions, including the resolved transitive dependencies in `dependencies.lock`. [Panel component](https://components.espressif.com/components/espressif/esp_lcd_ek79007/versions/1.0.2), [touch controller](https://components.espressif.com/components/espressif/esp_lcd_touch_gt911/versions/1.1.3), [touch framework](https://components.espressif.com/components/espressif/esp_lcd_touch/versions/1.2.1)
- ELECROW examples and schematics at `b259a0491197e50a0ca9648f4df19422ec471e1a` supply the electrical configuration. The repository has no root license declaration. Symphony uses its own board glue and installs Espressif's peripheral drivers through the component manager. [Vendor source revision](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/tree/b259a0491197e50a0ca9648f4df19422ec471e1a)
- The vendor example locks LVGL 9.1.0 and `esp_lvgl_port` 2.6.0. Symphony renders directly into the DPI framebuffers and polls GT911 directly. [Vendor dependency lock](https://github.com/Elecrow-RD/CrowPanel-Advanced-7inch-ESP32-P4-HMI-AI-Display-1024x600-IPS-Touch-Screen/blob/b259a0491197e50a0ca9648f4df19422ec471e1a/example/V1.2/idf-code/Lesson09-LVGL_Lighting_Control/dependencies.lock), [LVGL source](https://github.com/lvgl/lvgl/tree/v9.1.0), [Espressif PPA reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/api-reference/peripherals/ppa.html)
