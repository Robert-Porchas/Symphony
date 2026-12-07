#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

namespace symphony::board {

inline constexpr int kWidth = 1024;
inline constexpr int kHeight = 600;

struct TouchSample {
    int x = 0;
    int y = 0;
    bool pressed = false;
    bool multiple = false;
};

const char* profile_name();

// Display acquisition and presentation are confined to the render task.
esp_err_t init_display();
esp_err_t begin_frame(uint16_t*& pixels);
esp_err_t present();
esp_err_t enable_backlight();

esp_err_t init_touch();
esp_err_t read_touch(TouchSample& sample);

int microphone_sample_rate();
esp_err_t init_microphone();
esp_err_t read_microphone(int16_t* pcm, std::size_t count);
uint32_t microphone_overruns();

} // namespace symphony::board
