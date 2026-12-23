#include "morph_contour.hpp"
#include "visualizer.hpp"
#include "synthetic.hpp"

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

void verify_waves()
{
    using namespace visual;
    for (const auto& settings : {kAuroraPulse, kMorphPulse}) {
        AccentPulse wave;
        assert(!wave.advance(0, 0.4F, settings));
        assert(wave.advance(0, 1.5F, settings));
        assert(wave.sample(0, settings) == settings.maximum);
        assert(!wave.advance(settings.crossing / 2, 2.0F, settings));
        assert(wave.sample(0.5F, settings) == settings.maximum);
        assert(wave.sample(0, settings) == 0);
        assert(!wave.advance(settings.crossing / 2, 0, settings));
        assert(wave.sample(1, settings) == settings.maximum);
        // The shorter cooldown expires during travel. Protect the tail,
        // then accept a fresh attack immediately after it fades.
        assert(!wave.advance(settings.release / 2, 2.0F, settings));
        assert(std::abs(wave.sample(1, settings) - 0.5F) < 0.0001F);
        assert(wave.advance(settings.release / 2 + 0.01F, 3.0F, settings));
        assert(wave.sample(1, settings) == 0);
        assert(wave.sample(0, settings) > 0);

        auto short_wave = settings;
        short_wave.crossing = 0.20F;
        AccentPulse gated;
        assert(gated.advance(0, 1.5F, short_wave));
        assert(!gated.advance(settings.cooldown - 0.01F, 2.0F, short_wave));
        assert(gated.advance(0.02F, 3.0F, short_wave));
    }
}

void verify_selectivity()
{
    using namespace visual;
    for (const auto& settings : {kAuroraPulse, kMorphPulse}) {
        AccentPulse pulse;
        // Identical repeated attacks become the reference. They cannot
        // launch on cooldown expiry alone, even at a high absolute level.
        for (int beat = 0; beat < 24; ++beat) {
            const bool fired = pulse.advance(0.25F, 1.0F, settings);
            if (beat >= 8) assert(!fired);
        }
        assert(pulse.advance(0.25F, 2.6F, settings));
        for (int i = 0; i < 100; ++i) {
            assert(!pulse.advance(kFrameSeconds, 0, settings));
        }
        assert(pulse.advance(0, 0.75F, settings));
        const float soft = pulse.sample(0, settings);
        AccentPulse strong;
        assert(strong.advance(0, 2.0F, settings));
        assert(soft > 0 && soft < strong.sample(0, settings));
    }
}

// Publish only the last complete hop at each frame, just like the device.
void verify_demo_events()
{
    using namespace visual;
    for (int rate : {16000, 32000}) {
        for (float gain : {0.08F, 1.0F}) {
            Analyzer analyzer;
            assert(analyzer.init(rate));
            SyntheticSource source(rate);
            AudioFeatures features;
            std::array<int16_t, kAudioHop> pcm;
            std::size_t samples = 0;
            uint32_t previous = 0;
            int beats = 0;
            AccentPulse aurora, morph;
            int ribbons = 0, shells = 0;
            for (int frame = 1; frame <= 360; ++frame) {
                while (samples + pcm.size() <= static_cast<std::size_t>(frame * rate / 30)) {
                    source.fill(pcm.data(), pcm.size());
                    for (auto& sample : pcm) {
                        sample = static_cast<int16_t>(sample * gain);
                    }
                    samples += pcm.size();
                    analyzer.process(pcm.data(), samples * 1000000ULL / rate, features);
                }
                const bool hit = !features.silence && features.beat_sequence != previous;
                previous = features.beat_sequence;
                beats += hit;
                const float strength = hit ? features.beat_strength : 0;
                ribbons += aurora.advance(kFrameSeconds, strength, kAuroraPulse);
                shells += morph.advance(kFrameSeconds, strength, kMorphPulse);
            }
            assert(beats > 25);
            assert(ribbons >= 3 && ribbons <= 8 && ribbons * 4 < beats);
            assert(shells >= 3 && shells <= 8 && shells * 4 < beats);
        }
    }
}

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

void verify_radial_margin()
{
    constexpr int width = 1024;
    constexpr int height = 600;
    std::vector<uint16_t> pixels(width * height);
    Canvas canvas(pixels.data(), width, height);
    VisualizerEngine engine;
    assert(engine.activate(2));
    AudioFeatures loud;
    loud.bands.fill(1.0F);
    loud.bass = loud.mid = loud.treble = loud.energy = loud.onset = 1.0F;
    loud.silence = false;
    for (int frame = 0; frame < 90; ++frame) {
        loud.beat_sequence = 1 + frame / 15;
        engine.render(canvas, loud, kFrameSeconds);
    }

    // At peak extension the colored bars reach past the old outer circle,
    // while the panel's limiting top and bottom edges retain a dark margin.
    const auto bright = [](uint16_t color) {
        return ((color >> 11) & 31) >= 12 || ((color >> 5) & 63) >= 26 || (color & 31) >= 17;
    };
    constexpr int margin = 12 * width;
    assert(std::none_of(pixels.begin(), pixels.begin() + margin, bright));
    assert(std::none_of(pixels.end() - margin, pixels.end(), bright));
    int extended = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int dx = x - width / 2;
            const int dy = y - height / 2;
            const int radius_squared = dx * dx + dy * dy;
            if (radius_squared >= 248 * 248 && radius_squared <= 283 * 283 &&
                bright(pixels[y * width + x])) {
                ++extended;
            }
        }
    }
    assert(extended > 400);
}

void verify_kaleidoscope_symmetry(VisualQuality quality)
{
    std::vector<uint16_t> pixels(kWidth * kHeight);
    Canvas canvas(pixels.data(), kWidth, kHeight);
    VisualizerEngine engine(quality);
    assert(engine.activate(1));
    AudioFeatures mixed;
    mixed.bass = 0.8F;
    mixed.mid = 0.65F;
    mixed.treble = 0.45F;
    mixed.silence = false;
    for (int frame = 0; frame < 67; ++frame) {
        engine.render(canvas, mixed, kFrameSeconds);
    }

    const auto bright = [&](int x, int y) { return (pixels[y * kWidth + x] >> 11) >= 9; };
    int foreground = 0;
    int matches = 0;
    for (int y = 2; y < kHeight - 2; ++y) {
        for (int x = 2; x < kWidth - 2; ++x) {
            if (!bright(x, y)) {
                continue;
            }
            ++foreground;
            // Opposite sectors share geometry. Allow one pixel of raster rounding.
            const int opposite_x = kWidth - x;
            const int opposite_y = kHeight - y;
            bool found = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    found = found || bright(opposite_x + dx, opposite_y + dy);
                }
            }
            matches += found;
        }
    }
    assert(foreground > 1000);
    assert(100 * matches > 97 * foreground);
}

void verify_morph_pulse(VisualQuality quality)
{
    std::vector<uint16_t> pixels(kWidth * kHeight);
    Canvas canvas(pixels.data(), kWidth, kHeight);
    VisualizerEngine engine(quality);
    assert(engine.activate(4));
    AudioFeatures beat;
    beat.silence = false;
    beat.beat_sequence = 1;
    beat.onset = 1;
    beat.beat_strength = 1.5F;
    // Keep publishing the same event across a shape transition. The gold
    // core should cross the shells only once, then disappear.
    for (int i = 0; i < 99; ++i) {
        engine.render(canvas, {}, kFrameSeconds);
    }
    for (int i = 0; i <= 30; ++i) {
        engine.render(canvas, beat, kFrameSeconds);
        if (i != 0 && i != 12 && i != 24 && i != 30) {
            continue;
        }
        int radius = -1;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const auto color = pixels[y * kWidth + x];
                if ((color >> 11) >= 29 && ((color >> 5) & 63) >= 58) {
                    radius = std::max(radius, std::abs(y - kHeight / 2));
                }
            }
        }
        if (i == 0) assert(radius >= 0 && radius < 14);
        if (i == 12) assert(radius > 25 && radius < 48);
        if (i == 24) assert(radius > 50);
        if (i == 30) assert(radius == -1);
    }
}

void verify_morph_sequence()
{
    using namespace symphony::visual::morph_contour;
    assert(sample(0.0).from == Shape::Star && sample(kHoldSeconds).blend == 0.0F);
    const Moment halfway = sample(kHoldSeconds + kTransitionSeconds / 2.0);
    assert(halfway.from == Shape::Star && halfway.to == Shape::Circle);
    assert(std::abs(halfway.blend - 0.5F) < 0.00001F);
    assert(sample(kShapeSeconds + 0.1).from == Shape::Circle);
    assert(sample(2 * kShapeSeconds + 0.1).from == Shape::Heart);
    assert(sample(kLoopSeconds + 0.1).from == Shape::Star);

    assert(base_vertex(Shape::Star, 0).y < -0.99F);
    assert(base_vertex(Shape::Star, kVertexCount / 10).y > -0.42F);
    assert(base_vertex(Shape::Heart, 0).y > -0.52F);
    assert(base_vertex(Shape::Heart, kVertexCount / 2).y > 0.95F);

    for (const double boundary : {kShapeSeconds, 2 * kShapeSeconds, kLoopSeconds}) {
        const auto before = sample(boundary - 0.005);
        const auto after = sample(boundary + 0.005);
        for (std::size_t i = 0; i < kVertexCount; ++i) {
            const auto a = vertex(before, i);
            const auto b = vertex(after, i);
            assert(std::abs(a.x - b.x) + std::abs(a.y - b.y) < 0.0001F);
        }
    }

    // Ordered rays and positive radii preserve winding across the entire loop.
    for (int step = 0; step <= 150; ++step) {
        const Moment moment = sample(step * kLoopSeconds / 150.0);
        for (std::size_t i = 0; i < kVertexCount; ++i) {
            const auto a = vertex(moment, i);
            const auto b = vertex(moment, (i + 1) % kVertexCount);
            assert(a.x * b.y - a.y * b.x > 0.005F);
        }
    }
}

void verify_aurora_motion()
{
    constexpr int width = 1024;
    constexpr int height = 600;
    std::vector<uint16_t> pixels(width * height);
    Canvas canvas(pixels.data(), width, height);
    const AudioFeatures silence;
    const auto crests_after = [&](const AudioFeatures& input, int rate, int idle, int active) {
        VisualizerEngine engine;
        assert(engine.activate(3));
        const float dt = 1.0F / rate;
        for (int frame = 0; frame < idle; ++frame) {
            engine.render(canvas, silence, dt);
        }
        for (int frame = 0; frame < active; ++frame) {
            engine.render(canvas, input, dt);
        }
        std::array<int, 25> crests{};
        for (std::size_t i = 0; i < crests.size(); ++i) {
            const int x = 20 + 40 * static_cast<int>(i);
            int y = 0;
            while (y < height && ((pixels[y * width + x] >> 5) & 63U) < 28U) {
                ++y;
            }
            assert(y < height);
            crests[i] = y;
        }
        return crests;
    };
    const auto displacement = [](const auto& a, const auto& b) {
        int largest = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            largest = std::max(largest, std::abs(a[i] - b[i]));
        }
        return largest;
    };

    AudioFeatures onset;
    onset.silence = false;
    onset.beat_sequence = 1;
    onset.onset = 1.0F;
    onset.beat_strength = 1.5F;
    assert(displacement(crests_after(silence, 30, 30, 1), crests_after(onset, 30, 30, 1)) <= 3);
    const int pulse = displacement(crests_after(silence, 30, 30, 8), crests_after(onset, 30, 30, 8));
    assert(pulse >= 3 && pulse <= 12);

    AudioFeatures loud;
    loud.silence = false;
    loud.bass = 1.0F;
    loud.mid = 0.6F;
    loud.treble = 0.7F;
    loud.energy = 0.85F;
    const auto crest_30 = crests_after(loud, 30, 0, 60);
    assert(displacement(crest_30, crests_after(silence, 30, 0, 60)) > 35);
    assert(displacement(crest_30, crests_after(loud, 60, 0, 120)) <= 3);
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
    verify_waves();
    verify_selectivity();
    verify_demo_events();
    verify_radial_margin();
    verify_kaleidoscope_symmetry(VisualQuality::Normal);
    verify_kaleidoscope_symmetry(VisualQuality::Reduced);
    verify_morph_sequence();
    verify_morph_pulse(VisualQuality::Normal);
    verify_morph_pulse(VisualQuality::Reduced);
    verify_aurora_motion();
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
