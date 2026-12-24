#include "board.hpp"

#include <atomic>

#include "driver/i2s_pdm.h"
#include "esp_check.h"
#include "sdkconfig.h"

#if defined(CONFIG_SYMPHONY_BOARD_CROWPANEL_V11) || defined(CONFIG_SYMPHONY_BOARD_CROWPANEL_V12)
namespace symphony::board {
namespace {
constexpr char kTag[] = "pdm";
constexpr int kMicSampleRate = 16000;
i2s_chan_handle_t microphone;
std::atomic<uint32_t> rx_overruns{0};

bool IRAM_ATTR on_rx_overflow(i2s_chan_handle_t, i2s_event_data_t*, void*)
{
    rx_overruns.fetch_add(1, std::memory_order_relaxed);
    return false;
}

} // namespace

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
#endif
