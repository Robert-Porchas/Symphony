#include <algorithm>
#include <array>
#include <atomic>
#include <cinttypes>
#include <type_traits>

#include "audio.hpp"
#include "board.hpp"
#include "renderer.hpp"
#include "settings.hpp"
#include "synthetic.hpp"
#include "visualizer.hpp"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

namespace symphony {
namespace {

constexpr char kTag[] = "symphony";
constexpr int64_t kFramePeriodUs = 1'000'000 / CONFIG_SYMPHONY_FRAME_RATE;
constexpr int64_t kAudioStaleUs = 200'000;

static_assert(std::is_trivially_copyable_v<AudioFeatures>);
Analyzer analyzer;
#ifdef CONFIG_SYMPHONY_REDUCED_GRAPHICS
VisualizerEngine visualizers(VisualQuality::Reduced);
#else
VisualizerEngine visualizers;
#endif
StaticQueue_t audio_queue_control;
alignas(AudioFeatures) uint8_t audio_queue_storage[sizeof(AudioFeatures)];
QueueHandle_t audio_queue;
static_assert(std::is_trivially_copyable_v<Settings>);
StaticQueue_t settings_control;
alignas(Settings) uint8_t settings_storage[sizeof(Settings)];
QueueHandle_t settings_queue;
std::atomic<int> pending_swipes{0};

#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
struct AudioStats {
    std::atomic<uint32_t> count{0};
    std::atomic<uint32_t> work_us{0};
} audio_stats;
TaskHandle_t audio_handle;
TaskHandle_t touch_handle;
#endif

void warn_periodically(int64_t& last_log, const char* message, esp_err_t error)
{
    const int64_t now = esp_timer_get_time();
    if (last_log == 0 || now - last_log >= 2'000'000) {
        ESP_LOGW(kTag, "%s: %s", message, esp_err_to_name(error));
        last_log = now;
    }
}

void audio_task(void*)
{
    std::array<int16_t, kAudioHop> pcm{};
    AudioFeatures features;
#ifdef CONFIG_SYMPHONY_SYNTHETIC_AUDIO
    SyntheticSource synthetic;
    TickType_t hop_start = xTaskGetTickCount();
    constexpr auto hop_ticks = pdMS_TO_TICKS(kAudioHop * 1000 / kSampleRate);
#else
    int64_t last_warning = 0;
    uint32_t previous_overruns = 0;
#endif
    while (true) {
#ifdef CONFIG_SYMPHONY_SYNTHETIC_AUDIO
        if (xTaskDelayUntil(&hop_start, hop_ticks) == pdFALSE) {
            hop_start = xTaskGetTickCount();
        }
        synthetic.fill(pcm.data(), pcm.size());
#else
        const esp_err_t result = board::read_microphone(pcm.data(), pcm.size());
        const uint32_t overruns = board::microphone_overruns();
        if (result != ESP_OK || overruns != previous_overruns) {
            analyzer.discard_overlap();
            previous_overruns = overruns;
            warn_periodically(last_warning, "Microphone discontinuity",
                              result == ESP_OK ? ESP_ERR_INVALID_STATE : result);
            if (result != ESP_OK) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            continue;
        }
#endif
        const int64_t start = esp_timer_get_time();
        const bool published = analyzer.process(pcm.data(), start, features);
        if (published) {
            xQueueOverwrite(audio_queue, &features);
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
            audio_stats.work_us.fetch_add(esp_timer_get_time() - start, std::memory_order_relaxed);
            audio_stats.count.fetch_add(1, std::memory_order_relaxed);
#endif
        }
    }
}

void touch_task(void*)
{
    Controls controls;
    bool blocked = false;
    int empty_polls = 0;
    int64_t last_warning = 0;
    TickType_t last_poll = xTaskGetTickCount();
    while (true) {
        board::TouchSample sample;
        const esp_err_t result = board::read_touch(sample);
        if (result != ESP_OK || sample.multiple) {
            blocked = true;
            empty_polls = 0;
            controls.cancel();
            if (result != ESP_OK) {
                warn_periodically(last_warning, "Touch read failed", result);
            }
        } else if (sample.pressed) {
            empty_polls = 0;
            if (!blocked) {
                controls.update(true, sample.x, sample.y);
                xQueueOverwrite(settings_queue, &controls.settings());
            }
        } else if (empty_polls < 2 && ++empty_polls == 2) {
            blocked = false;
            pending_swipes.fetch_add(controls.update(false), std::memory_order_relaxed);
            xQueueOverwrite(settings_queue, &controls.settings());
        }
        if (xTaskDelayUntil(&last_poll, pdMS_TO_TICKS(16)) == pdFALSE) {
            last_poll = xTaskGetTickCount();
        }
    }
}

#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
struct RenderStats {
    int64_t interval_start = esp_timer_get_time();
    int64_t mode_start = interval_start;
    uint32_t mode_frames = 0;
    uint32_t interval_frames = 0;
    uint32_t delayed_frames = 0;
    uint64_t draw_us = 0;
    uint64_t present_us = 0;
    uint32_t audio_count = audio_stats.count.load(std::memory_order_relaxed);
    uint32_t audio_work = audio_stats.work_us.load(std::memory_order_relaxed);

    void report(int64_t now, int mode)
    {
        const double seconds = (now - interval_start) / 1'000'000.0;
        if (seconds < 2.0) {
            return;
        }
        const uint32_t count = audio_stats.count.load(std::memory_order_relaxed);
        const uint32_t work = audio_stats.work_us.load(std::memory_order_relaxed);
        const uint32_t analyzed = count - audio_count;
        const uint32_t frame_divisor = std::max<uint32_t>(1, interval_frames);
        constexpr uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        ESP_LOGI(kTag, "mode=%s fps=%.1f mode_avg_fps=%.1f draw_us=%" PRIu64
                       " present_us=%" PRIu64 " delayed_or_dropped=%" PRIu32,
                 VisualizerEngine::mode_name(mode), interval_frames / seconds,
                 mode_frames * 1'000'000.0 / (now - mode_start),
                 draw_us / frame_divisor, present_us / frame_divisor, delayed_frames);
        ESP_LOGI(kTag, "audio_hz=%.1f dsp_us=%" PRIu32 " dma_overruns=%" PRIu32
                       " internal_free=%zu internal_min=%zu psram_free=%zu"
                       " stack_free_audio=%u stack_free_render=%u stack_free_touch=%u",
                 analyzed / seconds, (work - audio_work) / std::max<uint32_t>(1, analyzed),
                 board::microphone_overruns(), heap_caps_get_free_size(internal),
                 heap_caps_get_minimum_free_size(internal),
                 heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(audio_handle)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(touch_handle)));
        interval_start = now;
        interval_frames = delayed_frames = 0;
        draw_us = present_us = 0;
        audio_count = count;
        audio_work = work;
    }
};
#endif

void render_task(void*)
{
    AudioFeatures features;
    bool backlight_attempted = false;
    int64_t last_warning = 0;
    int64_t previous_frame = esp_timer_get_time() - kFramePeriodUs;
    int64_t deadline = previous_frame + kFramePeriodUs;
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
    RenderStats stats;
#endif
    while (true) {
        const int direction = pending_swipes.exchange(0, std::memory_order_relaxed);
        if (direction != 0) {
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
            const int previous_mode = visualizers.active_mode();
#endif
            visualizers.navigate(direction);
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
            if (visualizers.active_mode() != previous_mode) {
                stats = RenderStats{};
            }
#endif
        }
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
        const int64_t acquire_start = esp_timer_get_time();
#endif
        uint16_t* pixels = nullptr;
        esp_err_t result = board::begin_frame(pixels);
        if (result == ESP_OK) {
            const int64_t frame_start = esp_timer_get_time();
            xQueuePeek(audio_queue, &features, 0);
            AudioFeatures idle;
            idle.beat_sequence = features.beat_sequence;
            const AudioFeatures& input = frame_start - static_cast<int64_t>(features.timestamp_us)
                                             <= kAudioStaleUs ? features : idle;
            const float dt = (frame_start - previous_frame) / 1'000'000.0f;
            previous_frame = frame_start;
            Canvas canvas(pixels, board::kWidth, board::kHeight);
            Settings settings;
            xQueuePeek(settings_queue, &settings, 0);
            visualizers.render(canvas, input, dt, settings.sensitivity());
            settings.draw(canvas);
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
            const int64_t draw_end = esp_timer_get_time();
#endif
            result = board::present();
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
            if (result == ESP_OK) {
                stats.draw_us += draw_end - frame_start;
                stats.present_us += frame_start - acquire_start + esp_timer_get_time() - draw_end;
                ++stats.interval_frames;
                ++stats.mode_frames;
            }
#endif
            if (result == ESP_OK && !backlight_attempted) {
                backlight_attempted = true;
                // The board logs a failure once. Keep rendering and collecting audio.
                if (board::enable_backlight() != ESP_OK) {
                    ESP_LOGW(kTag, "Backlight startup failed; rendering continues");
                }
            }
        }
        if (result != ESP_OK) {
            warn_periodically(last_warning, "Display frame unavailable", result);
        }

        const int64_t now = esp_timer_get_time();
        deadline += kFramePeriodUs;
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
        if (result != ESP_OK || now > deadline) {
            ++stats.delayed_frames;
        }
        stats.report(now, visualizers.active_mode());
#endif
        // Reschedule after overruns instead of drawing a backlog.
        if (now >= deadline) {
            deadline = now;
        }
        const int64_t remaining = deadline - esp_timer_get_time();
        vTaskDelay(remaining > 1000 ? pdMS_TO_TICKS(remaining / 1000) : 1);
    }
}

} // namespace
} // namespace symphony

extern "C" void app_main()
{
    using namespace symphony;
    ESP_LOGI(kTag, "Starting %s profile", board::profile_name());
    ESP_ERROR_CHECK(board::init_display());
    ESP_ERROR_CHECK(board::init_touch());
#ifdef CONFIG_SYMPHONY_SYNTHETIC_AUDIO
    ESP_LOGI(kTag, "Synthetic audio at %d Hz", kSampleRate);
    const int sample_rate = kSampleRate;
#else
    const int sample_rate = board::microphone_sample_rate();
    ESP_LOGI(kTag, "Onboard microphone at %d Hz", sample_rate);
#endif
    ESP_ERROR_CHECK(analyzer.init(sample_rate) ? ESP_OK : ESP_FAIL);
    audio_queue = xQueueCreateStatic(1, sizeof(AudioFeatures), audio_queue_storage,
                                     &audio_queue_control);
    settings_queue = xQueueCreateStatic(1, sizeof(Settings), settings_storage, &settings_control);
    ESP_ERROR_CHECK(audio_queue && settings_queue ? ESP_OK : ESP_ERR_NO_MEM);
#ifndef CONFIG_SYMPHONY_SYNTHETIC_AUDIO
    ESP_ERROR_CHECK(board::init_microphone());
#endif
    TaskHandle_t audio = nullptr;
    TaskHandle_t touch = nullptr;
    ESP_ERROR_CHECK(xTaskCreate(audio_task, "symphony_audio", 6144, nullptr, 6, &audio)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(touch_task, "symphony_touch", 4096, nullptr, 4, &touch)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
#ifdef CONFIG_SYMPHONY_DIAGNOSTICS
    audio_handle = audio;
    touch_handle = touch;
#endif
    ESP_ERROR_CHECK(xTaskCreate(render_task, "symphony_render", 8192, nullptr, 3, nullptr)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
