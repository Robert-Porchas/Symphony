#include "visualizer.hpp"

#include <algorithm>
#include <cmath>

namespace symphony {
namespace {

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

constexpr auto kSine = make_sine_table();

float sin_turn(float turns) {
    const float index = turns * kSineSamples;
    int first = static_cast<int>(index);
    if (index < static_cast<float>(first)) {
        --first;
    }
    const float a = kSine[static_cast<unsigned>(first) & (kSineSamples - 1)];
    const float b = kSine[static_cast<unsigned>(first + 1) & (kSineSamples - 1)];
    return a + (b - a) * (index - first);
}

float cos_turn(float turns) {
    return sin_turn(turns + 0.25F);
}

void advance(float& phase, float cycles_per_second, float dt) {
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

void orbit(Canvas& canvas, const View& view, int segments, float radius, Color color) {
    contour(canvas, segments, color, [&](float t) { return view.polar(t, radius); });
}

void stars(Canvas& canvas, const View& view, float phase, Color dim, Color bright, int count) {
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

float music(const AudioFeatures& audio, float value) {
    return audio.silence ? 0.0F : std::clamp(value, 0.0F, 1.0F);
}

}  // namespace

const std::array<VisualizerEngine::ModeDefinition, VisualizerEngine::mode_count()>
    VisualizerEngine::definitions_{{
        {"Spectrum Bars", [](Modes& mode) { mode.emplace<Spectrum>(Spectrum{}); }},
        {"Geometric Kaleidoscope", [](Modes& mode) { mode.emplace<Kaleidoscope>(Kaleidoscope{}); }},
        {"Radial Spectrum", [](Modes& mode) { mode.emplace<Radial>(Radial{}); }},
        {"Flowing Aurora", [](Modes& mode) { mode.emplace<Aurora>(Aurora{}); }},
        {"Morphing Shapes", [](Modes& mode) { mode.emplace<Morphing>(Morphing{}); }},
    }};

const char* VisualizerEngine::mode_name(int index) {
    return index >= 0 && index < mode_count() ? definitions_[index].name : nullptr;
}

bool VisualizerEngine::activate(int index) {
    if (index < 0 || index >= mode_count()) {
        return false;
    }
    if (index != active_mode()) {
        definitions_[index].reset(mode_);
    }
    return true;
}

int VisualizerEngine::navigate(int direction) {
    const int index = (active_mode() + direction % mode_count() + mode_count()) % mode_count();
    activate(index);
    return index;
}

void VisualizerEngine::render(Canvas& canvas, const AudioFeatures& audio, float dt) {
    dt = std::clamp(dt, 0.0F, 0.25F);
    pulse_ *= std::exp(-dt * 4.6F);
    if (audio.beat_sequence != last_beat_) {
        last_beat_ = audio.beat_sequence;
        if (!audio.silence) {
            pulse_ = std::max(pulse_, 0.55F + 0.45F * music(audio, audio.onset));
        }
    }
    const Frame frame{canvas, audio, dt, pulse_, quality_};
    std::visit([&](auto& mode) { mode.draw(frame); }, mode_);
}

void VisualizerEngine::Spectrum::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    advance(phase, 0.16F, frame.dt);

    constexpr Color top = rgb(6, 5, 19);
    constexpr Color bottom = rgb(5, 4, 14);
    constexpr Color horizon = rgb(23, 12, 42);
    constexpr Color violet = rgb(145, 67, 236);
    constexpr Color aqua = rgb(55, 218, 205);
    constexpr Color white = rgb(234, 249, 247);
    canvas.background(top, horizon, bottom);

    const int center = view.y(32.0F);
    const int start = view.x(-438.0F);
    const int end = view.x(438.0F);
    for (int row = 0; row < 4; ++row) {
        const int line_y = view.y(42.0F + row * (row + 4.0F) * 6.0F);
        canvas.span(start + view.length(row * 17.0F), end - view.length(row * 17.0F),
                    line_y, mix(horizon, violet, 0.12F - row * 0.023F));
    }

    constexpr int count = static_cast<int>(kAudioBands);
    const float attack = 1.0F - std::exp(-frame.dt * 29.0F);
    const float release = 1.0F - std::exp(-frame.dt * 8.0F);
    const float bass = music(frame.audio, frame.audio.bass);
    const float treble = music(frame.audio, frame.audio.treble);
    const int bar_width = view.length(12.0F);
    const int gap = view.length(3.0F);
    const int tip = view.length(1.8F);
    const bool highlights = frame.quality == VisualQuality::Normal;
    for (int i = 0; i < count; ++i) {
        const float band = static_cast<float>(i) / (count - 1);
        const float idle = 0.015F + 0.026F * (0.5F + 0.5F * cos_turn(phase + band * 1.3F));
        const float audible = music(frame.audio, frame.audio.bands[i]);
        const float target = idle + (0.90F + 0.07F * bass * (1.0F - band)) * audible;
        const float speed = target > heights[i] ? attack : release;
        heights[i] += (target - heights[i]) * speed;
        peaks[i] = std::max(heights[i], peaks[i] - frame.dt * 0.51F);

        const int x = view.x(-419.0F + band * 826.0F);
        const int high = view.length(248.0F * heights[i]);
        const int peak = view.length(248.0F * peaks[i]);
        const int reflected = view.length(95.0F * heights[i]);
        const float palette = std::clamp(band + 0.12F * sin_turn(phase), 0.0F, 1.0F);
        const Color accent = mix(violet, aqua, palette);
        const Color stem = mix(horizon, accent, 0.42F + 0.30F * audible);

        canvas.rect(x, center - high, bar_width, high, stem);
        canvas.rect(x + bar_width / 3, center - high, bar_width - bar_width / 3,
                    std::max(1, high / 2), mix(stem, accent, 0.58F));
        canvas.rect(x, center - high, bar_width, tip,
                    mix(accent, white, 0.20F + 0.23F * treble + 0.22F * frame.pulse));
        canvas.rect(x, center + 3 * gap, bar_width, reflected,
                    mix(bottom, accent, 0.12F + 0.19F * audible));
        if (highlights && peak > high + 2 * tip) {
            canvas.rect(x + gap, center - peak, std::max(1, bar_width - 2 * gap), tip,
                        mix(horizon, accent, 0.63F));
        }
    }
    canvas.span(start, end, center + gap, mix(horizon, violet, 0.24F + 0.15F * frame.pulse));
}

void VisualizerEngine::Radial::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = music(frame.audio, frame.audio.bass);
    const float mid = music(frame.audio, frame.audio.mid);
    const float treble = music(frame.audio, frame.audio.treble);
    advance(rotation, 0.017F + 0.013F * mid, frame.dt);
    advance(drift, 0.16F + 0.025F * bass, frame.dt);

    constexpr Color night = rgb(4, 8, 20);
    constexpr Color glow = rgb(11, 24, 46);
    constexpr Color blue = rgb(55, 150, 231);
    constexpr Color gold = rgb(255, 175, 92);
    canvas.background(night, glow, night);
    const bool detailed = frame.quality == VisualQuality::Normal;
    stars(canvas, view, drift, night, rgb(103, 160, 206), detailed ? 90 : 50);

    const float base = 149.0F + 8.0F * bass + 2.0F * sin_turn(drift);
    const int points = detailed ? 96 : 64;
    orbit(canvas, view, points, 246.0F, mix(glow, blue, 0.24F));
    orbit(canvas, view, points, base - 7.0F, mix(glow, blue, 0.51F));
    orbit(canvas, view, points, base - 13.0F, mix(glow, blue, 0.30F));
    if (frame.pulse > 0.09F) {
        orbit(canvas, view, points, 159.0F + (1.0F - frame.pulse) * 109.0F,
              mix(glow, gold, 0.46F * frame.pulse));
    }

    for (std::size_t i = 0; i < kAudioBands; ++i) {
        const float band = static_cast<float>(i) / kAudioBands;
        const float audible = music(frame.audio, frame.audio.bands[i]);
        const float end = base + 8.0F + 71.0F * audible + 3.0F * cos_turn(drift + band * 3.0F);
        const Color hue = mix(blue, gold, 0.5F + 0.5F * sin_turn(band + drift));
        const Color stem = mix(glow, hue, 0.64F + 0.32F * audible);
        const float angle = rotation + band * 0.5F;
        for (int side = 0; side < 2; ++side) {
            const float turn = angle + side * 0.5F;
            canvas.line(view.polar(turn, base), view.polar(turn, end), stem);
            canvas.line(view.polar(turn + 0.0018F, base), view.polar(turn + 0.0018F, end - 3.0F),
                        mix(glow, stem, 0.72F));
            canvas.pixel(view.polar(turn, end + 4.0F + 3.0F * treble), hue);
        }
    }

    const float nucleus = 64.0F + 32.0F * bass + 5.0F * cos_turn(drift);
    const Point center = view.point(0.0F, 0.0F);
    const Color core_light = mix(glow, blue, 0.20F + 0.12F * frame.pulse);
    Point edge = view.polar(0.0F, nucleus * 0.32F);
    for (int i = 1; i <= 24; ++i) {
        const Point next = view.polar(i / 24.0F, nucleus * 0.32F);
        canvas.triangle(center, edge, next, core_light);
        edge = next;
    }
    const int shells = detailed ? 6 : 4;
    for (int i = 0; i < shells; ++i) {
        const float layer = static_cast<float>(i) / (shells - 1);
        const Color color = mix(glow, mix(blue, gold, layer), 0.47F + 0.46F * layer);
        contour(canvas, points, color, [&](float t) {
            const float ripple = (4.0F + 9.0F * mid) * sin_turn(t * 3.0F + drift + layer * 0.25F);
            const float radius = nucleus * (0.43F + layer * 0.60F) + ripple;
            return view.polar(t - rotation, radius, 0.93F);
        });
    }
    orbit(canvas, view, 24, 10.0F + 12.0F * bass + 3.0F * frame.pulse, mix(glow, gold, 0.85F));
}

void VisualizerEngine::Kaleidoscope::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = music(frame.audio, frame.audio.bass);
    const float mid = music(frame.audio, frame.audio.mid);
    const float treble = music(frame.audio, frame.audio.treble);
    advance(rotation, 0.025F + 0.012F * bass, frame.dt);
    advance(drift, 0.135F + 0.018F * mid, frame.dt);

    constexpr Color umber = rgb(15, 6, 18);
    constexpr Color plum = rgb(38, 13, 33);
    constexpr Color rose = rgb(227, 70, 133);
    constexpr Color ember = rgb(250, 167, 88);
    constexpr Color ivory = rgb(255, 226, 161);
    canvas.background(umber, plum, umber);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const int sectors = detailed ? 8 : 6;
    const float sector_angle = 1.0F / sectors;
    const float reach = 202.0F + 27.0F * bass + 9.0F * sin_turn(drift) + 9.0F * frame.pulse;
    const float spread = 0.25F + 0.14F * mid + 0.07F * cos_turn(drift);
    const Color inner = mix(rose, ember, 0.5F + 0.5F * cos_turn(drift));
    const Color outer = mix(ember, rose, 0.38F + 0.24F * sin_turn(drift));

    for (int j = 0; j < sectors; ++j) {
        const float t = rotation + j * sector_angle;
        const Point root = view.polar(t, reach * 0.14F);
        const Point tip = view.polar(t, reach);
        const Point shoulder = view.polar(t, reach * (0.55F + 0.12F * mid));
        const Point hinge = view.polar(t, reach * 0.78F);
        canvas.line(root, tip, mix(plum, inner, 0.65F));
        for (int side : {-1, 1}) {
            const float arm = side * sector_angle * spread;
            const Point wing = view.polar(t + arm, reach * 0.59F);
            const Point feather = view.polar(t + arm * 0.68F, reach * 0.88F);
            const Point jewel = view.polar(t + arm * 1.23F, reach * 0.36F);

            canvas.triangle(root, shoulder, wing, mix(plum, inner, 0.27F));
            canvas.triangle(shoulder, feather, hinge, mix(plum, outer, 0.21F));
            canvas.line(root, wing, inner);
            canvas.line(wing, hinge, inner);
            canvas.line(shoulder, feather, outer);
            canvas.line(feather, tip, outer);
            canvas.line(jewel, wing, mix(plum, ivory, 0.54F));
            canvas.line(root, jewel, mix(plum, inner, 0.76F));

            const int beads = detailed ? 5 : 3;
            for (int i = 0; i < beads; ++i) {
                const float f = (i + 1.0F) / (beads + 1.0F);
                const float angle = t + arm * (0.58F + 0.31F * f + 0.29F * treble);
                const float radius = reach * (0.69F + f * (0.38F + 0.12F * treble));
                const Color color = mix(outer, ivory, 0.22F + treble * 0.56F);
                canvas.line(view.polar(angle, radius), view.polar(angle, radius + 2.0F + 4.0F * treble), color);
            }
        }
    }

    const int layers = detailed ? 5 : 3;
    for (int i = 0; i < layers; ++i) {
        const float f = static_cast<float>(i) / (layers - 1);
        const float radius = reach * (0.19F + 0.52F * f);
        contour(canvas, sectors * 2, mix(plum, inner, 0.80F - 0.51F * f), [&](float t) {
            const float offset = radius * (0.78F + (0.22F + 0.20F * mid) * cos_turn(t * sectors));
            return view.polar(t + rotation + 0.5F * sector_angle, offset);
        });
    }
}

void VisualizerEngine::Aurora::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = music(frame.audio, frame.audio.bass);
    const float mid = music(frame.audio, frame.audio.mid);
    const float treble = music(frame.audio, frame.audio.treble);
    advance(drift, 0.075F + 0.022F * bass + 0.028F * frame.pulse, frame.dt);
    advance(shimmer, 0.125F + 0.035F * treble, frame.dt);

    constexpr Color sky = rgb(4, 8, 25);
    constexpr Color night = rgb(3, 13, 24);
    constexpr Color depth = rgb(5, 30, 40);
    constexpr Color jade = rgb(72, 236, 174);
    constexpr Color ice = rgb(101, 177, 255);
    constexpr Color orchid = rgb(142, 91, 223);
    canvas.background(sky, depth, night);
    const bool detailed = frame.quality == VisualQuality::Normal;
    stars(canvas, view, shimmer, sky, ice, detailed ? 100 : 55);

    const int ribbons = detailed ? 3 : 2;
    const int segments = detailed ? 64 : 38;
    constexpr std::array<float, 6> edge{{0.0F, 0.12F, 0.28F, 0.47F, 0.72F, 1.0F}};
    constexpr std::array<float, 5> shine{{0.72F, 0.45F, 0.27F, 0.15F, 0.075F}};

    struct Vertex {
        int x;
        int crest;
        int trail;
    };
    for (int i = 0; i < ribbons; ++i) {
        const float layer = static_cast<float>(i) / (ribbons - 1);
        const float phase = drift + i * 0.23F;
        const Color tint = mix(orchid, jade, layer);
        const auto vertex = [&](float t) {
            const float sway = (44.0F + 42.0F * bass) * sin_turn(t * 1.13F + phase);
            const float fold = (15.0F + 27.0F * mid) * sin_turn(t * 2.43F - phase + 0.12F * i);
            const float detail = (1.5F + 7.5F * treble) * sin_turn(t * 6.4F + shimmer);
            const float curtain = 0.48F + 0.52F * sin_turn(t * 0.5F);
            const float trail = curtain * (41.0F + 18.0F * cos_turn(t * 2.1F + phase) + 22.0F * mid);
            return Vertex{static_cast<int>(t * canvas.width() + 0.5F),
                          view.y(-104.0F + layer * 178.0F + sway + fold + detail),
                          view.length(trail)};
        };
        Vertex previous = vertex(0.0F);
        for (int step = 1; step <= segments; ++step) {
            const float t = static_cast<float>(step) / segments;
            const Vertex next = vertex(t);
            const float shimmer_light = 0.5F + 0.5F * cos_turn(t * 1.9F + shimmer + layer * 0.33F);
            const Color hue = mix(tint, ice, 0.18F + 0.58F * shimmer_light);
            const Color backdrop = mix(night, depth, 0.76F);
            for (std::size_t shade = 0; shade < shine.size(); ++shade) {
                const Point a{previous.x, previous.crest + static_cast<int>(previous.trail * edge[shade])};
                const Point b{next.x, next.crest + static_cast<int>(next.trail * edge[shade])};
                const Point c{next.x, next.crest + static_cast<int>(next.trail * edge[shade + 1])};
                const Point d{previous.x, previous.crest + static_cast<int>(previous.trail * edge[shade + 1])};
                const float intensity = shine[shade] * (0.55F + 0.25F * shimmer_light +
                                                        0.13F * treble + 0.11F * frame.pulse);
                const Color color = mix(backdrop, hue, intensity);
                canvas.triangle(a, b, c, color);
                canvas.triangle(a, c, d, color);
            }
            canvas.line({previous.x, previous.crest}, {next.x, next.crest},
                        mix(hue, rgb(196, 250, 255), 0.12F + 0.22F * frame.pulse));
            if (detailed) {
                canvas.line({previous.x, previous.crest - previous.trail / 4},
                            {next.x, next.crest - next.trail / 4}, mix(depth, hue, 0.21F));
            }
            previous = next;
        }
    }
}

void VisualizerEngine::Morphing::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    const float bass = music(frame.audio, frame.audio.bass);
    const float mid = music(frame.audio, frame.audio.mid);
    const float treble = music(frame.audio, frame.audio.treble);
    advance(rotation, 0.026F + 0.018F * mid, frame.dt);
    advance(morph, 0.086F + 0.019F * bass, frame.dt);

    constexpr Color midnight = rgb(10, 5, 19);
    constexpr Color wine = rgb(31, 11, 35);
    constexpr Color lilac = rgb(165, 117, 250);
    constexpr Color coral = rgb(254, 91, 137);
    constexpr Color aqua = rgb(96, 218, 235);
    canvas.background(midnight, wine, midnight);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const int shells = detailed ? 16 : 10;
    const int points = detailed ? 96 : 60;
    const float blend = 0.5F + 0.5F * cos_turn(morph);
    const float reach = 222.0F + 35.0F * bass + 8.0F * sin_turn(2.0F * morph);

    for (int i = shells - 1; i >= 0; --i) {
        const float layer = static_cast<float>(i) / (shells - 1);
        const float phase = rotation + layer * (0.14F + 0.09F * mid);
        const float scale = 0.14F + 0.84F * layer;
        const Color shade = mix(lilac, layer > 0.64F ? aqua : coral, 0.46F + 0.37F * blend);
        const float light = 0.62F + 0.18F * cos_turn(morph + 1.45F * layer) +
                            0.11F * frame.pulse + 0.09F * treble;
        const Color trace = mix(wine, shade, light);
        contour(canvas, points, trace, [&](float t) {
            const float three = cos_turn(3.0F * t + morph + layer * 0.15F);
            const float five = cos_turn(5.0F * t - morph + layer * 0.44F);
            const float wave = three + (five - three) * blend;
            const float detail = (1.5F + 9.5F * treble) * sin_turn(11.0F * t + morph);
            const float radius = reach * scale * (0.94F + (0.14F + 0.10F * mid) * wave) + detail * scale;
            return view.point(radius * cos_turn(t + phase) * 1.27F + layer * 62.0F - 28.0F,
                              radius * sin_turn(t + phase) * 0.79F + 9.0F * sin_turn(morph + layer));
        });
    }
}

}  // namespace symphony
