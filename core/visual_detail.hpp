#pragma once

#include "renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace symphony::visual {

constexpr int kSineSamples = 512;

constexpr std::array<float, kSineSamples> make_sine_table() {
    std::array<float, kSineSamples> values{};
    constexpr int quarter = kSineSamples / 4;
    for (int i = 0; i < kSineSamples; ++i) {
        const int half = i % (2 * quarter);
        const int step = half <= quarter ? half : 2 * quarter - half;
        const float x = 1.570796327F * step / quarter;
        const float x2 = x * x;
        const float sine = x * (1.0F - x2 * (1.0F / 6.0F - x2 *
            (1.0F / 120.0F - x2 * (1.0F / 5040.0F - x2 / 362880.0F))));
        values[i] = i < 2 * quarter ? sine : -sine;
    }
    return values;
}

inline constexpr auto kSine = make_sine_table();

constexpr float sin_turn(float turns) {
    const float index = turns * kSineSamples;
    int first = static_cast<int>(index);
    if (index < static_cast<float>(first)) {
        --first;
    }
    const float a = kSine[static_cast<unsigned>(first) & (kSineSamples - 1)];
    const float b = kSine[static_cast<unsigned>(first + 1) & (kSineSamples - 1)];
    return a + (b - a) * (index - first);
}

constexpr float cos_turn(float turns) {
    return sin_turn(turns + 0.25F);
}

inline void advance(float& phase, float cycles_per_second, float dt) {
    phase += cycles_per_second * dt;
    if (phase >= 1.0F) {
        phase -= 1.0F;
    }
}

// Compose in landscape coordinates and preserve the proportions on smaller canvases.
struct View {
    explicit View(const Canvas& canvas)
        : scale(std::min(canvas.width() / 1024.0F, canvas.height() / 600.0F)),
          cx(canvas.width() * 0.5F), cy(canvas.height() * 0.5F) {}

    int x(float offset) const { return static_cast<int>(cx + offset * scale + 0.5F); }
    int y(float offset) const { return static_cast<int>(cy + offset * scale + 0.5F); }
    int length(float value) const { return std::max(1, static_cast<int>(value * scale + 0.5F)); }
    Point point(float dx, float dy) const { return {x(dx), y(dy)}; }

    Point polar(float turns, float radius, float aspect = 1.0F) const {
        return point(cos_turn(turns) * radius, sin_turn(turns) * radius * aspect);
    }

    float scale;
    float cx;
    float cy;
};

template <typename Sample>
void contour(Canvas& canvas, int count, Color color, const Sample& sample) {
    const Point origin = sample(0.0F);
    Point previous = origin;
    for (int i = 1; i < count; ++i) {
        const Point next = sample(static_cast<float>(i) / count);
        canvas.line(previous, next, color);
        previous = next;
    }
    canvas.line(previous, origin, color);
}

inline void orbit(Canvas& canvas, const View& view, int segments, float radius, Color color) {
    contour(canvas, segments, color, [&](float t) { return view.polar(t, radius); });
}

inline void stars(Canvas& canvas, const View& view, float phase, Color dim, Color bright, int count) {
    uint32_t seed = 0x7ad1e087U;
    for (int i = 0; i < count; ++i) {
        seed = seed * 1664525U + 1013904223U;
        const float x = static_cast<float>((seed >> 16U) % 1000) - 500.0F;
        seed = seed * 1664525U + 1013904223U;
        const float y = static_cast<float>((seed >> 16U) % 572) - 286.0F;
        const float light = 0.30F + 0.27F * cos_turn(phase + i * 0.13F);
        canvas.pixel(view.point(x, y), mix(dim, bright, light));
    }
}

constexpr float level(float value) {
    return std::clamp(value, 0.0F, 1.0F);
}

inline float follow(float current, float target, float dt, float attack, float release) {
    const float time_constant = target > current ? attack : release;
    return current + (target - current) * (1.0F - std::exp(-dt / time_constant));
}

constexpr float smoothstep(float value) {
    return value * value * (3.0F - 2.0F * value);
}

// Interpolate in 8-bit RGB, then quantize once to the canvas format.
template <std::size_t N>
Color palette(const std::array<uint32_t, N>& keys, float turns) {
    static_assert(N > 0);
    constexpr int count = static_cast<int>(N);
    const float position = turns * N;
    int index = static_cast<int>(position);
    if (position < index) {
        --index;
    }
    const int wrapped = (index % count + count) % count;
    const uint32_t a = keys[wrapped];
    const uint32_t b = keys[(wrapped + 1) % count];
    const float blend = smoothstep(position - index);
    const auto channel = [&](unsigned shift) {
        const float first = (a >> shift) & 255U;
        const float last = (b >> shift) & 255U;
        return static_cast<unsigned>(first + (last - first) * blend + 0.5F);
    };
    return rgb(channel(16), channel(8), channel(0));
}

struct Vec2 {
    float x;
    float y;
};

constexpr Vec2 heart_curve(float turns) {
    const float sine = sin_turn(turns);
    const float y = 13.0F * cos_turn(turns) - 5.0F * cos_turn(2.0F * turns) -
                    2.0F * cos_turn(3.0F * turns) - cos_turn(4.0F * turns);
    return {sine * sine * sine, -(y + 2.5F) / 15.0F};
}

// Distances are fractions of a path. Eight slots cover a 950 ms crossing
// plus its trailing edge at the analyzer's shortest beat interval (145 ms).
class PulseTrain {
public:
    void advance(float dt, float strike, float crossing_seconds) {
        for (auto& wave : waves_) {
            if (wave.strength > 0.0F) {
                wave.position += dt / crossing_seconds;
                if (wave.position >= 1.25F) {
                    wave.strength = 0.0F;
                }
            }
        }
        if (strike > 0.0F) {
            waves_[next_] = {0.0F, level(strike)};
            next_ = (next_ + 1) % waves_.size();
        }
    }

    // Use the brighter wave where two fronts overlap. The trailing edge
    // continues beyond the endpoint so even the last sample fades smoothly.
    float sample(float distance, float half_width) const {
        float light = 0.0F;
        for (const auto& wave : waves_) {
            const float delta = std::abs(distance - wave.position);
            if (wave.strength > 0.0F && delta < half_width) {
                light = std::max(light, wave.strength * smoothstep(1.0F - delta / half_width));
            }
        }
        return light;
    }

private:
    struct Wave {
        float position;
        float strength;
    };
    std::array<Wave, 8> waves_{};
    std::size_t next_ = 0;
};

class BeatEnvelope {
public:
    void trigger(float strength) {
        drive_ = std::max(drive_, level(strength));
    }

    float advance(float dt) {
        constexpr float attack = 0.055F;
        constexpr float decay = 0.245F;
        const float rise = std::exp(-dt / attack);
        const float fall = std::exp(-dt / decay);
        // Integrate a first-order follower against the exponentially falling
        // drive over this frame, so splitting a frame does not change the pulse.
        value_ = value_ * rise + drive_ * (decay / (decay - attack)) * (fall - rise);
        drive_ *= fall;
        return level(value_);
    }

private:
    float drive_ = 0.0F;
    float value_ = 0.0F;
};

}  // namespace symphony::visual
