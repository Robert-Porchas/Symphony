#include "visualizer.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

using namespace symphony;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 188;
constexpr int kStride = kWidth + 5;
constexpr uint16_t kGuard = 0x59a6;
constexpr std::size_t kGuardSpace = kStride;
constexpr float kFrameSeconds = 1.0f / 30.0f;

void verify_animation()
{
    using namespace symphony::visual;
    constexpr std::array<uint32_t, 4> colors{0xff0000, 0x00ff00, 0x0000ff, 0x000000};
    assert(palette(colors, 0.00F) == rgb(255, 0, 0));
    assert(palette(colors, 0.25F) == rgb(0, 255, 0));
    assert(palette(colors, 0.125F) == rgb(128, 128, 0));
    assert(palette(colors, -0.125F) == palette(colors, 0.875F));
    assert(palette(colors, 1.23F) == palette(colors, 0.23F));

    const float first = follow(0.0F, 1.0F, 0.04F, 0.025F, 0.24F);
    const float split = follow(follow(0.0F, 1.0F, 0.02F, 0.025F, 0.24F),
                               1.0F, 0.02F, 0.025F, 0.24F);
    assert(std::abs(first - split) < 0.00001F);
    assert(first > 0.75F && first < 1.0F);
    assert(follow(first, 0.0F, 0.04F, 0.025F, 0.24F) > 0.65F);

    BeatEnvelope pulse;
    pulse.trigger(1.0F);
    assert(pulse.advance(0.0F) == 0.0F);
    assert(pulse.advance(0.005F) < 0.10F);
    const float strength = pulse.advance(0.095F);
    assert(strength > 0.60F && strength < 0.70F);

    BeatEnvelope split_pulse;
    split_pulse.trigger(1.0F);
    for (int i = 0; i < 9; ++i) {
        split_pulse.advance(0.01F);
    }
    assert(std::abs(strength - split_pulse.advance(0.01F)) < 0.00001F);
    assert(pulse.advance(0.8F) < 0.04F);
}

void verify_modes(VisualQuality quality)
{
    std::vector<uint16_t> storage(kStride * kHeight + 2 * kGuardSpace, kGuard);
    auto* pixels = storage.data() + kGuardSpace;
    Canvas canvas(pixels, kWidth, kHeight, kStride);
    std::vector<std::vector<uint16_t>> distinct_frames;
    for (int mode = 0; mode < VisualizerEngine::mode_count(); ++mode) {
        const auto render = [&](const AudioFeatures& features, int frames) {
            VisualizerEngine engine(quality);
            assert(engine.activate(mode));
            assert(engine.active_mode() == mode);
            for (int frame = 0; frame < frames; ++frame) {
                engine.render(canvas, features, kFrameSeconds);
            }
        };
        AudioFeatures silence;
        render(silence, 1);
        const auto idle = storage;
        render(silence, 25);
        assert(idle != storage);
        distinct_frames.push_back(storage);

        AudioFeatures bass;
        bass.silence = false;
        bass.bass = 0.9f;
        bass.energy = 0.6f;
        bass.onset = 0.6f;
        bass.beat_sequence = 1;
        std::fill_n(bass.bands.begin(), 12, 0.8f);
        render(bass, 25);
        assert(storage != distinct_frames.back());

        AudioFeatures treble;
        treble.silence = false;
        treble.treble = 0.75f;
        treble.mid = 0.4f;
        treble.energy = 0.6f;
        std::fill(treble.bands.begin() + 24, treble.bands.end(), 0.8f);
        const auto bass_frame = storage;
        render(treble, 25);
        assert(storage != bass_frame);
        assert(std::all_of(storage.begin(), storage.begin() + kGuardSpace,
                           [](uint16_t value) { return value == kGuard; }));
        for (int row = 0; row < kHeight; ++row) {
            const auto* start = pixels + row * kStride;
            assert(std::all_of(start + kWidth, start + kStride,
                               [](uint16_t value) { return value == kGuard; }));
        }
        assert(std::all_of(storage.end() - kGuardSpace, storage.end(),
                           [](uint16_t value) { return value == kGuard; }));
    }
    for (std::size_t left = 0; left < distinct_frames.size(); ++left) {
        for (std::size_t right = left + 1; right < distinct_frames.size(); ++right) {
            assert(distinct_frames[left] != distinct_frames[right]);
        }
    }
}

} // namespace

int main()
{
    verify_animation();
    VisualizerEngine engine;
    assert(engine.active_mode() == 0);
    assert(engine.navigate(-1) == engine.mode_count() - 1);
    assert(engine.navigate(1) == 0);
    assert(!engine.activate(-1));
    assert(!engine.activate(engine.mode_count()));
    assert(engine.active_mode() == 0);
    assert(engine.navigate(2) == 2);
    assert(engine.navigate(-3) == engine.mode_count() - 1);
    assert(engine.navigate(engine.mode_count() + 1) == 0);
    const int shift = std::numeric_limits<int>::min() % engine.mode_count();
    assert(engine.navigate(std::numeric_limits<int>::min()) ==
           (engine.mode_count() + shift) % engine.mode_count());
    verify_modes(VisualQuality::Reduced);
    verify_modes(VisualQuality::Normal);
}
