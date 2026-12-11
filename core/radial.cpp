#include "visualizer.hpp"

#include "visual_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace symphony {
namespace {

constexpr double kPaletteSeconds = 66.0;
constexpr float kBaseRadius = 182.0F;
constexpr float kMaxBarLength = 77.0F;
constexpr float kScreenMargin = 14.0F;
constexpr float kTipGap = 8.0F;
constexpr float kHighlightWidth = 1.5F;
constexpr std::array<uint32_t, 5> kHearts{{0xff788f, 0xf962c0, 0xef8de9, 0xc991ff, 0xff8b7b}};
constexpr std::array<uint32_t, 5> kBars{{0x5caeea, 0x8b86ff, 0xe77acb, 0xf9989c, 0x74d4ec}};

constexpr auto kHeart = [] {
    std::array<visual::Vec2, 96> vertices{};
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        vertices[i] = visual::heart_curve(static_cast<float>(i) / vertices.size());
    }
    return vertices;
}();

}  // namespace

void VisualizerEngine::Radial::draw(const Frame& frame) {
    using namespace visual;

    auto& canvas = frame.canvas;
    const View view(canvas);
    bass_motion = follow(bass_motion, level(frame.audio.bass), frame.dt, 0.042F, 0.090F);
    mid_motion = follow(mid_motion, level(frame.audio.mid), frame.dt, 0.082F, 0.135F);
    const float treble = level(frame.audio.treble);
    advance(rotation, 0.015F + 0.011F * mid_motion, frame.dt);
    advance(drift, 0.14F + 0.028F * bass_motion, frame.dt);
    const float color_phase = static_cast<float>(std::fmod(frame.time, kPaletteSeconds) / kPaletteSeconds);

    constexpr Color night = rgb(5, 6, 19);
    constexpr Color dusk = rgb(15, 15, 39);
    constexpr Color white = rgb(253, 239, 250);
    const Color ring_hue = palette(kBars, color_phase + 0.36F);
    const Color glow = mix(dusk, palette(kHearts, color_phase + 0.08F), 0.032F);
    canvas.background(night, glow, night);
    const bool detailed = frame.quality == VisualQuality::Normal;
    stars(canvas, view, drift, night, mix(ring_hue, white, 0.43F), detailed ? 92 : 52);

    // Work back from the closest physical screen edge. Leave room for the
    // rounded pixel coordinates, the tangential stroke and the bright end dots.
    const float edge = std::min({view.cx, view.cy, canvas.width() - 1.0F - view.cx,
                                 canvas.height() - 1.0F - view.cy});
    const float margin = std::max(2.0F, kScreenMargin * view.scale);
    const float limit = (edge - margin - (1.0F + kHighlightWidth * view.scale)) / view.scale;
    if (limit <= 0.0F) {
        return;
    }
    const float bar_budget = std::min(kMaxBarLength + kTipGap, limit * 0.42F);
    const float base = std::min(kBaseRadius + 7.0F * bass_motion + 3.0F * sin_turn(drift), limit - bar_budget);
    const int circle_segments = detailed ? 96 : 64;
    orbit(canvas, view, circle_segments, limit, mix(glow, ring_hue, 0.19F));
    orbit(canvas, view, circle_segments, base * 0.958F, mix(glow, ring_hue, 0.44F));
    orbit(canvas, view, circle_segments, base * 0.917F, mix(glow, ring_hue, 0.24F));
    if (frame.pulse > 0.05F) {
        const float ripple = base + (limit - base) * (1.0F - frame.pulse);
        orbit(canvas, view, circle_segments, ripple,
              mix(glow, palette(kHearts, color_phase + 0.16F), 0.37F * frame.pulse));
    }

    const float tip_gap = std::min(4.0F + 4.0F * treble, 0.24F * bar_budget);
    const float length = std::min(kMaxBarLength, bar_budget - tip_gap);
    const float idle_extension = std::min(12.0F, length * 0.23F);
    for (std::size_t i = 0; i < kAudioBands; ++i) {
        const float band = static_cast<float>(i) / kAudioBands;
        const float audible = level(frame.audio.bands[i]);
        const float signal = audible * (1.53F - 0.53F * audible);
        const float idle = idle_extension * (0.80F + 0.20F * cos_turn(drift + 2.0F * band));
        const float end = base + idle + signal * (length - idle);
        const Color hue = palette(kBars, color_phase + band * 0.48F);
        const Color stem = mix(glow, hue, 0.54F + 0.40F * signal);
        const Color side_light = mix(glow, stem, 0.58F);
        const Color dot = mix(hue, white, 0.07F + 0.21F * treble);
        const float angle = rotation + band * 0.5F;
        const float dx = cos_turn(angle);
        const float dy = sin_turn(angle);
        for (const int side : {-1, 1}) {
            const auto point = [&](float radius, float tangent = 0.0F) {
                return view.point(side * (dx * radius - dy * tangent), side * (dy * radius + dx * tangent));
            };
            canvas.line(point(base), point(end), stem);
            if (detailed) {
                canvas.line(point(base, kHighlightWidth),
                            point(base + (end - base) * 0.87F, kHighlightWidth), side_light);
            }
            canvas.pixel(point(end + tip_gap), dot);
        }
    }

    const float heart_radius = std::min(base * 0.71F,
        92.0F + 33.0F * bass_motion + 4.0F * cos_turn(drift) + 4.0F * frame.pulse);
    const int layers = detailed ? 7 : 5;
    const std::size_t step = detailed ? 1 : 2;
    for (int i = 0; i < layers; ++i) {
        const float layer = static_cast<float>(i) / (layers - 1);
        const float scale = heart_radius * (0.37F + 0.63F * layer);
        const float breathing = sin_turn(drift + layer * 0.21F);
        const float width = 1.0F + 0.027F * breathing + mid_motion * 0.042F;
        const float fold = mid_motion * (0.040F + 0.023F * breathing);
        const float shear = mid_motion * 0.034F * sin_turn(drift + 0.25F + layer * 0.31F);
        const Color hue = palette(kHearts, color_phase + (1.0F - layer) * 0.22F);
        const Color color = mix(glow, hue, 0.51F + 0.38F * layer + 0.10F * frame.pulse);
        const Color edge_light = mix(glow, hue, 0.43F + 0.13F * treble);
        const auto point = [&](std::size_t index) {
            const Vec2 v = kHeart[index];
            return view.point(scale * (v.x * (width + fold * v.y) + shear * v.y),
                              scale * (v.y + fold * (v.x * v.x - 0.26F)));
        };
        Point previous = point(0);
        for (std::size_t vertex = step; vertex <= kHeart.size(); vertex += step) {
            const Point next = point(vertex == kHeart.size() ? 0 : vertex);
            if (detailed && i == layers - 1) {
                canvas.line({previous.x, previous.y + 1}, {next.x, next.y + 1}, edge_light);
            }
            canvas.line(previous, next, color);
            previous = next;
        }
    }
}

}  // namespace symphony
