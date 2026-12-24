#include "board.hpp"
#include "sdkconfig.h"

#ifdef CONFIG_SYMPHONY_BOARD_CROWPANEL_V20

#include <algorithm>
#include <array>
#include <atomic>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace symphony::board {

i2c_master_bus_handle_t control_bus();

namespace {

constexpr char kTag[] = "crowpanel_v2_mic";
constexpr int kSampleRate = 16000;
constexpr std::size_t kDmaFrames = 256;
constexpr std::size_t kChannels = 2;
constexpr std::size_t kWarmupFrames = 2 * kSampleRate;
constexpr int kTimeoutMs = 100;
constexpr uint8_t kCodecAddress = 0x41;
constexpr gpio_num_t kAmplifierMute = GPIO_NUM_30;

struct RegisterSetting {
    uint8_t address;
    uint8_t value;
    uint16_t settle_ms = 0;
};

// Electrical settings from ELECROW V2.0 ESP-IDF Lesson 11, revision 70180699.
constexpr RegisterSetting kCodecSetup[] = {
    {0x00, 0xff, 300}, {0x00, 0x32, 50},               // Reset and settle.
    {0x09, 0x30}, {0x0a, 0x30},                        // State and power-on timing.
    {0x23, 0x2a}, {0x22, 0x0a}, {0x21, 0x2a}, {0x20, 0x0a}, // High-pass filters.
    {0x11, 0x60}, {0x12, 0x00},                        // Philips I2S, 16-bit stereo.
    {0x40, 0x43}, {0x41, 0x70}, {0x42, 0x70},          // Analog power and bias.
    {0x43, 0x1a}, {0x44, 0x1a}, {0x45, 0x1a}, {0x46, 0x1a}, // PGA gain: 30 dB.
    {0x47, 0x00}, {0x48, 0x00}, {0x49, 0x00}, {0x4a, 0x00}, // Individual mic power.
    {0x07, 0x20}, {0x02, 0xc1}, {0x04, 0x01}, {0x05, 0x00}, // Clocking and oversampling.
    {0x06, 0x04}, {0x4b, 0x00}, {0x4c, 0x00},          // ADC and mic pair power.
    {0x1b, 0xbf}, {0x1c, 0xbf}, {0x1d, 0xbf}, {0x1e, 0xbf, 20}, // ADC volume.
    {0x00, 0x71}, {0x00, 0x41, 30},                    // Start conversion.
};

i2s_chan_handle_t microphone;
std::array<int16_t, kDmaFrames * kChannels> stereo{};
static_assert(std::atomic<uint32_t>::is_always_lock_free);
std::atomic<uint32_t> rx_overruns{0};

bool IRAM_ATTR on_rx_overflow(i2s_chan_handle_t, i2s_event_data_t*, void*)
{
    rx_overruns.fetch_add(1, std::memory_order_relaxed);
    return false;
}

esp_err_t configure_codec(i2c_master_bus_handle_t bus)
{
    i2c_device_config_t config{};
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = kCodecAddress;
    config.scl_speed_hz = 100000;
    i2c_master_dev_handle_t codec = nullptr;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &config, &codec), kTag, "Attach ES7210");

    esp_err_t result = ESP_OK;
    for (const auto& setting : kCodecSetup) {
        const uint8_t data[] = {setting.address, setting.value};
        for (int attempt = 0; attempt < 4; ++attempt) {
            result = i2c_master_transmit(codec, data, sizeof(data), kTimeoutMs);
            if (result == ESP_OK) {
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(20) + 1);
        }
        if (result != ESP_OK) {
            ESP_LOGE(kTag, "ES7210 register 0x%02x: %s", setting.address, esp_err_to_name(result));
            break;
        }
        if (setting.settle_ms != 0) {
            vTaskDelay(pdMS_TO_TICKS(setting.settle_ms) + 1);
        }
    }

    const auto remove = i2c_master_bus_rm_device(codec);
    return result == ESP_OK ? remove : result;
}

esp_err_t start_capture(i2s_chan_handle_t channel)
{
    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    config.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                       I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk = GPIO_NUM_24;
    config.gpio_cfg.bclk = GPIO_NUM_22;
    config.gpio_cfg.ws = GPIO_NUM_21;
    config.gpio_cfg.din = GPIO_NUM_25;
    config.gpio_cfg.dout = GPIO_NUM_NC;
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(channel, &config), kTag, "Stereo I2S format");

    i2s_event_callbacks_t callbacks{};
    callbacks.on_recv_q_ovf = on_rx_overflow;
    ESP_RETURN_ON_ERROR(i2s_channel_register_event_callback(channel, &callbacks, nullptr),
                        kTag, "I2S overflow callback");
    return i2s_channel_enable(channel);
}

esp_err_t read_stereo(i2s_chan_handle_t channel, std::size_t frames)
{
    const std::size_t requested = frames * kChannels * sizeof(stereo[0]);
    std::size_t received = 0;
    const auto result = i2s_channel_read(channel, stereo.data(), requested, &received, kTimeoutMs);
    if (result != ESP_OK) {
        return result;
    }
    return received == requested ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

esp_err_t settle_capture(i2c_master_bus_handle_t bus, i2s_chan_handle_t channel)
{
    // The codec needs running I2S clocks before reset and configuration.
    vTaskDelay(pdMS_TO_TICKS(100) + 1);
    ESP_RETURN_ON_ERROR(configure_codec(bus), kTag, "Initialize ES7210");
    for (std::size_t remaining = kWarmupFrames; remaining != 0;) {
        const auto frames = std::min(remaining, kDmaFrames);
        ESP_RETURN_ON_ERROR(read_stereo(channel, frames), kTag, "Drain ES7210 startup samples");
        remaining -= frames;
    }
    return ESP_OK;
}

} // namespace

int microphone_sample_rate()
{
    return kSampleRate;
}

esp_err_t init_microphone()
{
    if (microphone != nullptr) {
        return ESP_OK;
    }
    const auto bus = control_bus();
    if (bus == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_RETURN_ON_ERROR(gpio_set_level(kAmplifierMute, 1), kTag, "Set amplifier mute");
    ESP_RETURN_ON_ERROR(gpio_set_direction(kAmplifierMute, GPIO_MODE_OUTPUT), kTag, "Mute amplifier");

    i2s_chan_config_t config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    config.dma_desc_num = 6;
    config.dma_frame_num = kDmaFrames;
    i2s_chan_handle_t channel = nullptr;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&config, nullptr, &channel), kTag, "Create stereo RX");

    auto result = start_capture(channel);
    if (result == ESP_OK) {
        result = settle_capture(bus, channel);
        if (result != ESP_OK) {
            i2s_channel_disable(channel);
        }
    }
    if (result != ESP_OK) {
        i2s_del_channel(channel);
        return result;
    }

    rx_overruns.store(0, std::memory_order_relaxed);
    microphone = channel;
    return ESP_OK;
}

esp_err_t read_microphone(int16_t* pcm, std::size_t count)
{
    if (microphone == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (pcm == nullptr && count != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    while (count != 0) {
        const auto frames = std::min(count, kDmaFrames);
        const auto result = read_stereo(microphone, frames);
        if (result != ESP_OK) {
            return result;
        }
        for (std::size_t i = 0; i < frames; ++i) {
            const int32_t sum = static_cast<int32_t>(stereo[i * kChannels]) + stereo[i * kChannels + 1];
            pcm[i] = static_cast<int16_t>(sum / 2);
        }
        pcm += frames;
        count -= frames;
    }
    return ESP_OK;
}

uint32_t microphone_overruns()
{
    return rx_overruns.load(std::memory_order_relaxed);
}

} // namespace symphony::board

#endif // CONFIG_SYMPHONY_BOARD_CROWPANEL_V20
