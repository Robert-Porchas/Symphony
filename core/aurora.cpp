#include "visualizer.hpp"

#include "visual_detail.hpp"

#include <array>
#include <cmath>

namespace symphony {

void VisualizerEngine::Aurora::draw(const Frame& frame) {
    using namespace visual;

    // PCM features arrive in hops. Local envelopes keep the actual crest and
    // hanging trail continuous through loudness changes and onset pulses.
    bass = follow(bass, level(frame.audio.bass), frame.dt, 0.20F, 0.65F);
    mid = follow(mid, level(frame.audio.mid), frame.dt, 0.24F, 0.72F);
    treble = follow(treble, level(frame.audio.treble), frame.dt, 0.15F, 0.46F);
    energy = follow(energy, level(frame.audio.energy), frame.dt, 0.19F, 0.70F);
    beat = follow(beat, frame.pulse, frame.dt, 0.10F, 0.38F);
    advance(drift, 0.057F + 0.040F * energy + 0.014F * beat, frame.dt);
    advance(shimmer, 0.113F + 0.031F * treble, frame.dt);

    auto& canvas = frame.canvas;
    const View view(canvas);
    const bool detailed = frame.quality == VisualQuality::Normal;
    constexpr Color sky = rgb(4, 8, 23);
    constexpr Color night = rgb(3, 11, 23);
    constexpr Color depth = rgb(6, 26, 38);
    constexpr Color frost = rgb(199, 245, 255);
    constexpr std::array<uint32_t, 5> colors{0x71E9BD, 0x55BACD, 0x679AED, 0xB383E5, 0x549DAF};
    const float palette_phase = static_cast<float>(std::fmod(frame.time, 58.0) / 58.0);
    canvas.background(sky, depth, night);
    stars(canvas, view, shimmer, sky, rgb(103, 162, 198), detailed ? 100 : 55);

    const int ribbons = detailed ? 3 : 2;
    const int segments = detailed ? 56 : 32;
    static constexpr std::array<float, 6> edges{0.0F, 0.105F, 0.25F, 0.46F, 0.72F, 1.0F};
    constexpr std::array<float, 5> light{0.77F, 0.49F, 0.30F, 0.16F, 0.067F};
    const Color backdrop = mix(night, depth, 0.74F);

    struct Vertex {
        int x;
        int wake;
        std::array<int, edges.size()> contour;
    };

    for (int i = 0; i < ribbons; ++i) {
        const float layer = static_cast<float>(i) / (ribbons - 1);
        const float phase = drift + layer * 0.32F;
        const float anchor = -126.0F + 190.0F * layer;
        const float broad = 34.0F + 52.0F * bass + 12.0F * beat;
        const float folding = 8.0F + 31.0F * mid;
        const float ripples = 0.9F + 5.2F * treble;
        const auto vertex = [&](int segment) {
            const float t = static_cast<float>(segment) / segments;
            const float swell = broad * sin_turn(t * 0.94F + phase);
            const float lift = 19.0F * bass * sin_turn(t * 0.39F - drift + layer * 0.18F);
            const float fold = folding * sin_turn(t * 2.15F - phase + layer * 0.27F);
            const float ripple = ripples * sin_turn(t * 6.4F + shimmer + layer * 0.29F);
            const float curtain = 0.49F + 0.51F * sin_turn(t * 0.50F);
            const float trail = curtain * (38.0F + 8.0F * layer + 15.0F * cos_turn(t * 1.8F + phase) +
                                           19.0F * mid + 8.0F * bass);
            const int crest = view.y(anchor + swell + lift + fold + ripple);
            Vertex result{static_cast<int>(t * (canvas.width() - 1) + 0.5F),
                          crest - view.length(2.5F + 0.20F * trail), {}};
            for (std::size_t shade = 0; shade < edges.size(); ++shade) {
                result.contour[shade] = crest + static_cast<int>(trail * view.scale * edges[shade] + 0.5F);
            }
            return result;
        };

        Vertex previous = vertex(0);
        for (int segment = 1; segment <= segments; ++segment) {
            const Vertex next = vertex(segment);
            const float t = (segment - 0.5F) / segments;
            const float glint = 0.5F + 0.5F * cos_turn(t * 1.75F + shimmer + layer * 0.28F);
            const Color hue = palette(colors, palette_phase + 0.31F * layer + 0.14F * t);
            const float strength = 0.60F + 0.19F * glint + 0.13F * energy +
                                   0.10F * treble + 0.12F * beat;
            for (std::size_t shade = 0; shade < light.size(); ++shade) {
                const Point a{previous.x, previous.contour[shade]};
                const Point b{next.x, next.contour[shade]};
                const Point c{next.x, next.contour[shade + 1]};
                const Point d{previous.x, previous.contour[shade + 1]};
                const Color color = mix(backdrop, hue, light[shade] * strength);
                canvas.triangle(a, b, c, color);
                canvas.triangle(a, c, d, color);
            }
            canvas.line({previous.x, previous.contour.front()}, {next.x, next.contour.front()},
                        mix(hue, frost, 0.10F + 0.13F * glint + 0.14F * beat));
            if (detailed) {
                canvas.line({previous.x, previous.wake}, {next.x, next.wake},
                            mix(depth, hue, 0.13F + (0.11F + 0.12F * treble) * glint));
            }
            previous = next;
        }
    }
}

}  // namespace symphony
