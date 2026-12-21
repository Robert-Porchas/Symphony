#include "visual_detail.hpp"
#include "visualizer.hpp"

#include <array>
#include <cmath>

namespace symphony {
namespace {

using namespace visual;

constexpr std::array<uint32_t, 6> kLightColors{
    0xe34dff, 0xff477f, 0xff9544, 0xffd94b, 0x8aff60, 0x42ffd9,
};
constexpr std::array<uint32_t, 6> kComplementColors{
    0x42ffdf, 0x49cbff, 0x7869ff, 0xa95fff, 0xe15bff, 0xff568f,
};

Point along(Point a, Point b, float amount) {
    return {a.x + static_cast<int>((b.x - a.x) * amount),
            a.y + static_cast<int>((b.y - a.y) * amount)};
}

}  // namespace

void VisualizerEngine::Kaleidoscope::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    bass = follow(bass, level(frame.audio.bass), frame.dt, 0.045F, 0.29F);
    mid = follow(mid, level(frame.audio.mid), frame.dt, 0.085F, 0.39F);
    treble = follow(treble, level(frame.audio.treble), frame.dt, 0.040F, 0.23F);
    advance(rotation, 0.021F + 0.034F * mid, frame.dt);
    advance(inner_phase, 0.034F + 0.046F * mid, frame.dt);
    advance(fold_phase, 0.105F + 0.13F * bass + 0.17F * frame.pulse, frame.dt);
    advance(drift, 0.11F + 0.12F * mid + 0.17F * treble, frame.dt);

    constexpr Color night = rgb(7, 4, 19);
    constexpr Color shadow = rgb(21, 10, 39);
    constexpr Color white = rgb(221, 249, 255);
    canvas.background(night, shadow, night);

    constexpr double cycle_seconds = 54.0;
    const float phase = static_cast<float>(std::fmod(frame.time, cycle_seconds) / cycle_seconds);
    const bool detailed = frame.quality == VisualQuality::Normal;
    constexpr int max_sectors = 8;
    const int sectors = detailed ? max_sectors : 6;
    const float sector = 1.0F / sectors;

    const float breathing = 0.5F + 0.5F * sin_turn(fold_phase);
    const float opening = level(0.46F * breathing + 0.40F * bass + 0.54F * frame.pulse);
    const float twist = (0.11F + 0.29F * mid) * sin_turn(fold_phase + 0.22F);
    const float root_radius = 72.0F + 25.0F * opening;
    const float valley_radius = 201.0F - 63.0F * opening;
    const float ridge_radius = 115.0F + 48.0F * (1.0F - opening);
    const float tip_radius = 202.0F + 63.0F * opening;
    const Point center = view.point(0.0F, 0.0F);

    // Neighbors use the same vertices on both rings. Moving a valley
    // pulls both adjacent wedges and keeps the sheet connected as it folds.
    std::array<Point, max_sectors> roots{};
    std::array<Point, max_sectors> valleys{};
    for (int i = 0; i < sectors; ++i) {
        const float angle = rotation + i * sector;
        roots[i] = view.polar(angle + sector * twist * 0.67F, root_radius);
        valleys[i] = view.polar(angle - sector * twist * 0.28F, valley_radius);
    }

    // Two repetitions carry color around the folds and preserve the opposing pairs.
    for (int i = 0; i < sectors; ++i) {
        const int next = (i + 1) % sectors;
        const float position = i * sector;
        const float turn = rotation + position;
        const float wave = 0.5F + 0.5F * cos_turn(2.0F * position - drift);
        const Color hot = palette(kLightColors, phase + 0.17F * wave);
        const Color cool = palette(kComplementColors, phase + 0.17F * (1.0F - wave));
        const Color light = mix(shadow, hot, 0.60F + 0.32F * wave);
        const Color dark = mix(shadow, cool, 0.28F + 0.21F * (1.0F - wave));
        const Color edge = mix(mix(hot, cool, wave), white, 0.16F + 0.32F * opening);

        const Point root = roots[i];
        const Point right_root = roots[next];
        const Point valley = valleys[i];
        const Point right_valley = valleys[next];
        const Point ridge = view.polar(turn + sector * (0.50F + 0.61F * twist), ridge_radius);
        const Point tip = view.polar(turn + sector * (0.50F - 0.44F * twist), tip_radius);
        canvas.triangle(center, root, right_root, dark);
        canvas.triangle(root, right_root, ridge, mix(dark, light, 0.34F + 0.31F * opening));
        canvas.triangle(root, valley, ridge, dark);
        canvas.triangle(right_root, ridge, right_valley, light);
        canvas.triangle(valley, tip, ridge, light);
        canvas.triangle(ridge, tip, right_valley, mix(dark, cool, 0.29F + 0.31F * opening));
        canvas.line(ridge, tip, edge);
        canvas.line(valley, tip, edge);
        canvas.line(tip, right_valley, dark);
        canvas.line(root, valley, dark);
        if (detailed) {
            // Nested pleats follow the two hinge lines as the sheet opens.
            const float depth = 0.23F + 0.52F * opening;
            const Point apex = along(ridge, tip, depth);
            canvas.line(along(ridge, valley, depth), apex, edge);
            canvas.line(apex, along(ridge, right_valley, depth), cool);
        }

        const Color accent = mix(cool, white, 0.16F + treble * (0.42F + 0.28F * wave));
        const float glint_turn = turn + sector * (0.17F - 0.27F * twist);
        const float glint_radius = tip_radius + 8.0F + 9.0F * treble;
        const Point glint = view.polar(glint_turn, glint_radius);
        const Point spark = view.polar(glint_turn + sector * (0.06F + 0.07F * treble),
                                       glint_radius - 8.0F - 9.0F * treble);
        canvas.line(glint, spark, accent);
        if (detailed) {
            const Point start = along(ridge, tip, 0.26F + 0.42F * wave);
            canvas.line(start, along(start, right_valley, 0.13F + 0.40F * treble), accent);
        }
    }

    // The center turns against the larger sheet and folds in the opposite
    // direction so an open outer fold exposes a tighter inner crease.
    const float inner_radius = 61.0F + 67.0F * (1.0F - opening);
    const float inner_turn = -inner_phase + sector * twist;
    for (int i = 0; i < sectors; ++i) {
        const float position = i * sector;
        const float turn = inner_turn + position;
        const float wave = 0.5F + 0.5F * cos_turn(2.0F * position + drift + 0.25F);
        const Color light = palette(kComplementColors, phase + 0.15F * wave);
        const Color dark = mix(shadow, light, 0.22F + 0.29F * wave);
        const Point tip = view.polar(turn, inner_radius);
        const Point left = view.polar(turn - sector * 0.5F, inner_radius * (0.38F + 0.36F * opening));
        const Point right = view.polar(turn + sector * 0.5F, inner_radius * (0.38F + 0.36F * opening));
        canvas.triangle(center, left, tip, mix(dark, light, 0.60F + 0.29F * wave));
        canvas.triangle(center, tip, right, dark);
        canvas.line(tip, right, mix(light, white, 0.22F + 0.27F * treble));
    }
}

}  // namespace symphony
