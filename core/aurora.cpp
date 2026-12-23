#include "visualizer.hpp"

#include "visual_detail.hpp"

#include <array>

namespace symphony {
namespace {

void ribbon_strip(Canvas& canvas, Point top_left, Point top_right, int bottom_left,
                  int bottom_right, Color color) {
    const int first_y = std::max(0, std::min(top_left.y, top_right.y));
    const int last_y = std::min(canvas.height(), std::max(bottom_left, bottom_right));
    const int width = top_right.x - top_left.x;
    if (first_y >= last_y || width == 0) {
        return;
    }

    // Intersect each scanline with the two slanted edges. The neighboring
    // strip shares the same edge, so each pixel belongs to one band.
    constexpr int unit = 1024;
    const int top_delta = top_right.y - top_left.y;
    const int bottom_delta = bottom_right - bottom_left;
    const int top_step = top_delta ? width * unit / top_delta : 0;
    const int bottom_step = bottom_delta ? width * unit / bottom_delta : 0;
    int top_x = (first_y - top_left.y) * top_step;
    int bottom_x = (first_y - bottom_left) * bottom_step;
    for (int y = first_y; y < last_y; ++y) {
        const int upper = top_x / unit;
        const int lower = bottom_x / unit;
        int left = 0;
        int right = width;
        if (top_delta > 0) {
            right = std::min(right, upper + 1);
        } else if (top_delta < 0) {
            left = std::max(left, upper);
        }
        if (bottom_delta > 0) {
            left = std::max(left, lower + 1);
        } else if (bottom_delta < 0) {
            right = std::min(right, lower);
        }
        canvas.span(top_left.x + left, top_left.x + right, y, color);
        top_x += top_step;
        bottom_x += bottom_step;
    }
}

}  // namespace

void VisualizerEngine::Aurora::draw(const Frame& frame) {
    using namespace visual;

    bass = follow(bass, level(frame.audio.bass), frame.dt, 0.20F, 0.65F);
    mid = follow(mid, level(frame.audio.mid), frame.dt, 0.24F, 0.72F);
    treble = follow(treble, level(frame.audio.treble), frame.dt, 0.15F, 0.46F);
    energy = follow(energy, level(frame.audio.energy), frame.dt, 0.19F, 0.70F);
    beat = follow(beat, frame.pulse, frame.dt, 0.10F, 0.38F);
    advance(drift, 0.061F + 0.081F * bass + 0.012F * energy + 0.045F * beat, frame.dt);
    advance(shimmer, 0.13F + 0.23F * treble, frame.dt);
    accent.advance(frame.dt, frame.strike, kAuroraPulse, frame.sensitivity);

    auto& canvas = frame.canvas;
    const View view(canvas);
    const bool detailed = frame.quality == VisualQuality::Normal;
    constexpr Color sky = rgb(3, 6, 19);
    constexpr Color haze = rgb(9, 22, 39);
    constexpr Color night = rgb(8, 8, 26);
    constexpr Color frost = rgb(220, 250, 255);
    constexpr std::array<uint32_t, 6> colors{
        0x29F6AC, 0x3FF0F0, 0x6579F1, 0xBE65F5, 0xED68C5, 0x609EE0,
    };
    canvas.background(sky, haze, night);
    stars(canvas, view, shimmer, sky, rgb(82, 139, 174), detailed ? 92 : 42);

    struct Ribbon {
        float height;
        float phase;
        float span;
        float swing;
        float fold;
        float width;
        Color flash;
    };

    constexpr std::array<Ribbon, 3> ribbons{{
        {113.0F, 0.52F, 1.12F, 39.0F, 16.0F, 58.0F, rgb(255, 76, 204)},
        {-14.0F, 0.29F, 0.87F, 54.0F, 17.0F, 75.0F, rgb(255, 87, 223)},
        {-122.0F, 0.00F, 0.83F, 47.0F, 20.0F, 66.0F, rgb(91, 255, 255)},
    }};

    // Concentrate the light near the crest and let the body trail into the sky.
    static constexpr std::array<float, 5> edges{-0.13F, 0.0F, 0.12F, 0.43F, 1.0F};
    constexpr std::array<float, 4> light{0.16F, 0.76F, 0.41F, 0.15F};
    struct Vertex {
        int x;
        std::array<int, edges.size()> contour;
        int filament;
        float wave;
    };

    const int segments = detailed ? 54 : 32;
    const std::size_t first_band = detailed ? 0 : 1;
    for (std::size_t i = 0; i < ribbons.size(); i += detailed ? 1 : 2) {
        const auto& ribbon = ribbons[i];
        const float phase = drift + ribbon.phase;
        const auto vertex = [&](int segment) {
            const float t = static_cast<float>(segment) / segments;
            const float distance = i == 0 ? 1.0F - t : t;
            const float wave = accent.sample(distance, kAuroraPulse) *
                               smoothstep(level(distance / 0.17F)) * (1.0F - 0.36F * distance);
            const float swell = (ribbon.swing + (i == 0 ? 45.0F : 29.0F) * bass) * sin_turn(t * ribbon.span - phase);
            const float fold_phase = t * (1.18F + ribbon.span) + phase;
            const float fold = (ribbon.fold + (i == 1 ? 37.0F : 23.0F) * mid) *
                               sin_turn(fold_phase + 0.18F * sin_turn(t - phase));
            const float ripple_phase = t * 5.3F + shimmer + ribbon.phase + 0.18F * sin_turn(fold_phase);
            const float ripple = (1.9F + (i == 2 ? 8.5F : 4.0F) * treble) * sin_turn(ripple_phase);
            const float bend = (5.5F + 3.8F * cos_turn(t + ribbon.phase)) * wave;
            const float crest = ribbon.height + swell + fold + ripple - 30.0F * mid - bend;
            const float taper = 0.59F + 0.38F * sin_turn(t * 0.56F + 0.16F * sin_turn(phase));
            const float width = taper * (ribbon.width + 23.0F * cos_turn(fold_phase - 0.16F) +
                                         19.0F * bass + 14.0F * mid + 10.0F * beat) + 46.0F * wave;
            Vertex result{static_cast<int>(t * canvas.width() + 0.5F), {},
                          view.y(crest + width * (0.32F + 0.08F * sin_turn(ripple_phase))), wave};
            for (std::size_t i = 0; i < edges.size(); ++i) {
                result.contour[i] = view.y(crest + width * edges[i]);
            }
            return result;
        };

        Vertex previous = vertex(0);
        for (int segment = 1; segment <= segments; ++segment) {
            const Vertex next = vertex(segment);
            const float t = (segment - 0.5F) / segments;
            const float wave = 0.5F * (previous.wave + next.wave);
            const float glint = 0.5F + 0.5F * cos_turn(t * 1.75F - shimmer + ribbon.phase);
            const Color hue = palette(colors, 0.37F * t + ribbon.phase - drift);
            const Color lit = mix(hue, ribbon.flash, level(wave * 1.25F));
            const float intensity = 0.72F + 0.14F * glint + 0.12F * energy + 0.87F * wave;
            const auto point_at = [](const Vertex& v, std::size_t i) {
                return Point{v.x, v.contour[i]};
            };
            for (std::size_t i = first_band; i < light.size(); ++i) {
                const Color shade = mix(haze, lit, light[i] * intensity);
                ribbon_strip(canvas, point_at(previous, i), point_at(next, i),
                             previous.contour[i + 1], next.contour[i + 1], shade);
            }
            if (detailed) {
                canvas.line({previous.x, previous.filament}, {next.x, next.filament},
                            mix(haze, lit, 0.32F + 0.18F * treble * glint + 0.28F * wave));
            }
            canvas.line(point_at(previous, 1), point_at(next, 1),
                        mix(lit, frost, 0.34F + 0.13F * glint + 0.50F * wave + 0.07F * beat));
            previous = next;
        }
    }
}

}  // namespace symphony
