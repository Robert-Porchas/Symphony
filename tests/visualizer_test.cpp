#include "visualizer.hpp"

#include <algorithm>
#include <cassert>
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
