#include "board.hpp"

#include <array>
#include <atomic>

#include "driver/i2c_master.h"
#include "driver/i2s_pdm.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

#ifndef CONFIG_SYMPHONY_BOARD_CROWPANEL_V12
#error Select the CrowPanel V1.2/V1.3 profile for this board source.
#endif

namespace symphony::board {
namespace {

constexpr char kTag[] = "crowpanel_v12";
constexpr int kMicSampleRate = 16000;
constexpr int kFrameCount = 3;
constexpr int kRefreshesToRetire = 2;
constexpr int kRefreshTimeoutMs = 100;

esp_lcd_panel_handle_t panel;
esp_lcd_touch_handle_t touch;
esp_lcd_touch_io_gt911_config_t touch_address;
i2s_chan_handle_t microphone;
esp_ldo_channel_handle_t lcd_io_ldo;
esp_ldo_channel_handle_t lcd_analog_ldo;

std::array<void*, kFrameCount> frames{};
std::array<uint32_t, kFrameCount> retired_at{};
std::array<bool, kFrameCount> awaiting_retirement{};
int next_frame = 1;
int front_frame = 0;

static_assert(std::atomic<uint32_t>::is_always_lock_free);
std::atomic<uint32_t> refresh_count{0};
std::atomic<uint32_t> rx_overruns{0};
StaticSemaphore_t refresh_storage;
SemaphoreHandle_t refresh_signal;

bool IRAM_ATTR on_refresh(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*)
{
    refresh_count.fetch_add(1, std::memory_order_relaxed);
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(refresh_signal, &woken);
    return woken == pdTRUE;
}

bool IRAM_ATTR on_rx_overflow(i2s_chan_handle_t, i2s_event_data_t*, void*)
{
    rx_overruns.fetch_add(1, std::memory_order_relaxed);
    return false;
}

esp_err_t wait_for_retirement(uint32_t baseline)
{
    constexpr TickType_t timeout = pdMS_TO_TICKS(kRefreshTimeoutMs);
    const TickType_t start = xTaskGetTickCount();
    while (refresh_count.load(std::memory_order_relaxed) - baseline < kRefreshesToRetire) {
        const TickType_t elapsed = xTaskGetTickCount() - start;
        if (elapsed >= timeout) {
            return ESP_ERR_TIMEOUT;
        }
        xSemaphoreTake(refresh_signal, timeout - elapsed);
    }
    return ESP_OK;
}

esp_err_t setup_backlight()
{
    ledc_timer_config_t timer{};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_11_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = 30000;
    timer.clk_cfg = LEDC_USE_PLL_DIV_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), kTag, "backlight timer");

    ledc_channel_config_t pwm{};
    pwm.gpio_num = 31;
    pwm.speed_mode = LEDC_LOW_SPEED_MODE;
    pwm.channel = LEDC_CHANNEL_0;
    pwm.timer_sel = timer.timer_num;
    return ledc_channel_config(&pwm);
}

} // namespace

const char* profile_name()
{
    return "CrowPanel Advanced 7-inch V1.2/V1.3";
}

esp_err_t init_display()
{
    ESP_RETURN_ON_FALSE(esp_psram_is_initialized(), ESP_ERR_INVALID_STATE, kTag, "PSRAM unavailable");
    ESP_RETURN_ON_ERROR(setup_backlight(), kTag, "backlight");
    esp_ldo_channel_config_t ldo{};
    ldo.chan_id = 3;
    ldo.voltage_mv = 2500;
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo, &lcd_io_ldo), kTag, "DSI rail");
    ldo.chan_id = 4;
    ldo.voltage_mv = 3300;
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&ldo, &lcd_analog_ldo), kTag, "panel rail");

    esp_lcd_dsi_bus_handle_t dsi;
    esp_lcd_dsi_bus_config_t bus{};
    bus.bus_id = 0;
    bus.num_data_lanes = 2;
    bus.phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT;
    bus.lane_bit_rate_mbps = 900;
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus, &dsi), kTag, "MIPI DSI");

    esp_lcd_panel_io_handle_t io;
    esp_lcd_dbi_io_config_t dbi{};
    dbi.virtual_channel = 0;
    dbi.lcd_cmd_bits = 8;
    dbi.lcd_param_bits = 8;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi, &dbi, &io), kTag, "panel command bus");

    esp_lcd_dpi_panel_config_t dpi{};
    dpi.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT;
    dpi.dpi_clock_freq_mhz = 51;
    dpi.in_color_format = LCD_COLOR_FMT_RGB565;
    dpi.num_fbs = kFrameCount;
    dpi.video_timing.h_size = kWidth;
    dpi.video_timing.v_size = kHeight;
    dpi.video_timing.hsync_back_porch = 160;
    dpi.video_timing.hsync_pulse_width = 70;
    dpi.video_timing.hsync_front_porch = 160;
    dpi.video_timing.vsync_back_porch = 23;
    dpi.video_timing.vsync_pulse_width = 10;
    dpi.video_timing.vsync_front_porch = 12;

    ek79007_vendor_config_t vendor{};
    vendor.mipi_config.dsi_bus = dsi;
    vendor.mipi_config.dpi_config = &dpi;
    esp_lcd_panel_dev_config_t config{};
    config.reset_gpio_num = -1;
    config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    config.bits_per_pixel = 16;
    config.vendor_config = &vendor;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ek79007(io, &config, &panel), kTag, "EK79007");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), kTag, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), kTag, "panel init");
    ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_get_frame_buffer(
                            panel, frames.size(), &frames[0], &frames[1], &frames[2]),
                        kTag, "scanout buffers");

    refresh_signal = xSemaphoreCreateBinaryStatic(&refresh_storage);
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    callbacks.on_refresh_done = on_refresh;
    return esp_lcd_dpi_panel_register_event_callbacks(panel, &callbacks, nullptr);
}

esp_err_t begin_frame(uint16_t*& pixels)
{
    if (awaiting_retirement[next_frame]) {
        const esp_err_t result = wait_for_retirement(retired_at[next_frame]);
        if (result != ESP_OK) {
            return result;
        }
        awaiting_retirement[next_frame] = false;
    }
    pixels = static_cast<uint16_t*>(frames[next_frame]);
    return ESP_OK;
}

esp_err_t present()
{
    // IDF recognizes its framebuffer, flushes the CPU cache and switches the
    // selected DMA source. An already-started scanout can finish first.
    const auto result = esp_lcd_panel_draw_bitmap(panel, 0, 0, kWidth, kHeight,
                                                  frames[next_frame]);
    if (result == ESP_OK) {
        retired_at[front_frame] = refresh_count.load(std::memory_order_relaxed);
        awaiting_retirement[front_frame] = true;
        front_frame = next_frame;
        next_frame = (next_frame + 1) % kFrameCount;
    }
    return result;
}

esp_err_t enable_backlight()
{
    ESP_RETURN_ON_ERROR(wait_for_retirement(refresh_count.load(std::memory_order_relaxed)),
                        kTag, "first frame refresh");
    return ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 1460, 0);
}

esp_err_t init_touch()
{
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t config{};
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = GPIO_NUM_45;
    config.scl_io_num = GPIO_NUM_46;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.flags.enable_internal_pullup = true;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&config, &bus), kTag, "touch I2C");

    esp_lcd_touch_config_t controller{};
    controller.x_max = kWidth;
    controller.y_max = kHeight;
    controller.rst_gpio_num = GPIO_NUM_40;
    controller.int_gpio_num = GPIO_NUM_42;

    esp_lcd_panel_io_i2c_config_t io_config{};
    io_config.control_phase_bytes = 1;
    io_config.lcd_cmd_bits = 16;
    io_config.flags.disable_control_phase = true;
    io_config.scl_speed_hz = 400000;
    controller.driver_data = &touch_address;

    for (const uint16_t address : {ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS,
                                   ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP}) {
        esp_lcd_panel_io_handle_t io;
        io_config.dev_addr = address;
        touch_address.dev_addr = address;
        ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_config, &io), kTag, "touch panel IO");
        if (esp_lcd_touch_new_i2c_gt911(io, &controller, &touch) == ESP_OK) {
            return ESP_OK;
        }
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_del(io), kTag, "release failed touch IO");
    }
    return ESP_ERR_NOT_FOUND;
}

esp_err_t read_touch(TouchSample& sample)
{
    if (const auto read = esp_lcd_touch_read_data(touch); read != ESP_OK) {
        return read;
    }
    esp_lcd_touch_point_data_t points[2]{};
    uint8_t count = 0;
    if (const auto read = esp_lcd_touch_get_data(touch, points, &count, 2); read != ESP_OK) {
        return read;
    }
    sample = {points[0].x, points[0].y, count > 0, count > 1};
    return ESP_OK;
}

int microphone_sample_rate()
{
    return kMicSampleRate;
}

esp_err_t init_microphone()
{
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = 6;
    channel.dma_frame_num = 256;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&channel, nullptr, &microphone), kTag, "PDM channel");

    i2s_pdm_rx_config_t pdm{};
    pdm.clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(kMicSampleRate);
    pdm.clk_cfg.dn_sample_mode = I2S_PDM_DSR_8S;
    pdm.clk_cfg.bclk_div = 8;
    pdm.slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    pdm.slot_cfg.slot_mask = I2S_PDM_SLOT_LEFT;
    pdm.slot_cfg.hp_en = true;
    pdm.slot_cfg.hp_cut_off_freq_hz = 35.5f;
    pdm.slot_cfg.amplify_num = 1;
    pdm.gpio_cfg.clk = GPIO_NUM_24;
    pdm.gpio_cfg.din = GPIO_NUM_26;
    ESP_RETURN_ON_ERROR(i2s_channel_init_pdm_rx_mode(microphone, &pdm), kTag, "PDM format");

    i2s_event_callbacks_t callbacks{};
    callbacks.on_recv_q_ovf = on_rx_overflow;
    ESP_RETURN_ON_ERROR(i2s_channel_register_event_callback(microphone, &callbacks, nullptr),
                        kTag, "PDM overflow callback");
    return i2s_channel_enable(microphone);
}

esp_err_t read_microphone(int16_t* pcm, std::size_t count)
{
    std::size_t bytes = 0;
    const auto result = i2s_channel_read(microphone, pcm, count * sizeof(*pcm), &bytes, 100);
    if (result != ESP_OK) {
        return result;
    }
    return bytes == count * sizeof(*pcm) ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

uint32_t microphone_overruns()
{
    return rx_overruns.load(std::memory_order_relaxed);
}

} // namespace symphony::board
