#include "visualizer.hpp"

#include "visual_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace symphony {
namespace {

constexpr double kPaletteSeconds = 60.0;
constexpr float kVisualAttackSeconds = 0.014F;
constexpr float kVisualReleaseSeconds = 0.062F;
constexpr float kBandFloor = 0.022F;
constexpr float kBarHeight = 258.0F;
constexpr std::array<uint32_t, 5> kWarm{{0xff885e, 0xffbf66, 0xf95e8c, 0xcf7de9, 0xff625e}};
constexpr std::array<uint32_t, 5> kCool{{0x62eed1, 0x56aafa, 0xa49bff, 0x58e2a9, 0x68cfee}};

}  // namespace

void VisualizerEngine::Spectrum::draw(const Frame& frame) {
    using namespace visual;

    auto& canvas = frame.canvas;
    const View view(canvas);
    advance(phase, 0.15F, frame.dt);
    const float color_phase = static_cast<float>(std::fmod(frame.time, kPaletteSeconds) / kPaletteSeconds);

    constexpr Color sky = rgb(8, 5, 16);
    constexpr Color floor = rgb(7, 5, 14);
    constexpr Color dusk = rgb(22, 13, 37);
    constexpr Color highlight = rgb(251, 246, 236);
    const Color horizon = mix(dusk, palette(kWarm, color_phase + 0.42F), 0.042F);
    canvas.background(sky, horizon, floor);

    const int center = view.y(31.0F);
    const int start = view.x(-445.0F);
    const int end = view.x(445.0F);
    const Color ground_light = palette(kCool, color_phase + 0.18F);
    for (int row = 0; row < 4; ++row) {
        const int y = view.y(41.0F + row * (row + 4.0F) * 6.0F);
        const int inset = view.length(row * 24.0F);
        canvas.span(start + inset, end - inset, y, mix(horizon, ground_light, 0.11F - row * 0.025F));
    }

    // The analyzer already follows bands at 35/180 ms. A short draw envelope
    // bridges feature updates without hiding the start of a transient.
    const float attack = 1.0F - std::exp(-frame.dt / kVisualAttackSeconds);
    const float release = 1.0F - std::exp(-frame.dt / kVisualReleaseSeconds);
    const int bar_width = view.length(13.0F);
    const int tick = view.length(2.0F);
    const int gap = view.length(3.2F);
    const bool peaks_enabled = frame.quality == VisualQuality::Normal;
    constexpr int count = static_cast<int>(kAudioBands);
    for (int i = 0; i < count; ++i) {
        const float position = static_cast<float>(i) / (count - 1);
        const float input = level(frame.audio.bands[i]);
        const float audible = std::max(0.0F, input - kBandFloor) / (1.0F - kBandFloor);
        // Lift the lower half of the range while keeping a single dominant tone
        // distinguishable from quieter neighboring bands and leaving headroom.
        const float signal = audible * (1.75F - 0.84F * audible);
        const float idle = 0.016F + 0.020F * (0.5F + 0.5F * cos_turn(phase + position * 1.35F));
        const float target = signal + idle * (1.0F - signal);
        heights[i] += (target - heights[i]) * (target > heights[i] ? attack : release);
        peaks[i] = std::max(heights[i], peaks[i] - 0.66F * frame.dt);

        const int x = view.x(-432.0F + position * 850.0F);
        const int height = view.length(kBarHeight * heights[i]);
        const int peak = view.length(kBarHeight * peaks[i]);
        const int reflection = view.length(91.0F * heights[i]);
        const float gradient = position * position * (3.0F - 2.0F * position);
        const Color hue = mix(palette(kWarm, color_phase + 0.24F * position),
                              palette(kCool, color_phase + 0.16F + 0.26F * position), gradient);
        const Color stem = mix(horizon, hue, 0.47F + 0.31F * signal);
        const Color cap = mix(hue, highlight, 0.16F + (0.15F + 0.15F * frame.pulse) * signal);

        canvas.rect(x, center - height, bar_width, height, stem);
        canvas.rect(x + bar_width / 3, center - height, bar_width - bar_width / 3,
                    std::max(1, 2 * height / 3), mix(stem, hue, 0.57F));
        canvas.rect(x, center - height, bar_width, std::min(tick, height), cap);
        canvas.rect(x, center + 3 * gap, bar_width, reflection, mix(floor, hue, 0.14F + 0.18F * signal));
        if (peaks_enabled && peak > height + 2 * tick) {
            canvas.rect(x + gap, center - peak, std::max(1, bar_width - 2 * gap), tick,
                        mix(horizon, hue, 0.72F));
        }
    }
}

}  // namespace symphony
