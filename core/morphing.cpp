#include "visualizer.hpp"

#include "morph_contour.hpp"
#include "visual_detail.hpp"

#include <array>
#include <cmath>

namespace symphony {

void VisualizerEngine::Morphing::draw(const Frame& frame) {
    using namespace visual;

    accent.advance(frame.dt, frame.strike, kMorphPulse, frame.sensitivity);
    bass = follow(bass, level(frame.audio.bass), frame.dt, 0.13F, 0.53F);
    mid = follow(mid, level(frame.audio.mid), frame.dt, 0.18F, 0.62F);
    treble = follow(treble, level(frame.audio.treble), frame.dt, 0.13F, 0.43F);
    advance(rotation, 0.071F + 0.024F * mid, frame.dt);
    advance(deformation, 0.114F + 0.026F * mid, frame.dt);

    auto& canvas = frame.canvas;
    const View view(canvas);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const auto moment = morph_contour::sample(frame.time);
    const std::size_t stride = detailed ? 1 : 2;
    const float tilt = 0.029F * sin_turn(rotation);
    const float sine = sin_turn(tilt);
    const float cosine = cos_turn(tilt);
    const float reach = 203.0F + 28.0F * bass + 8.0F * frame.pulse + 5.0F * sin_turn(deformation);
    const float shape_wave = 0.014F + 0.034F * mid;
    const float surface_wave = 0.004F + 0.015F * treble;

    std::array<Vec2, morph_contour::kVertexCount> outline;
    for (std::size_t i = 0; i < outline.size(); i += stride) {
        const float turns = static_cast<float>(i) / outline.size();
        const Vec2 p = morph_contour::vertex(moment, i);
        const float wave = 1.0F + shape_wave * sin_turn(turns * 3.0F + deformation) +
                           surface_wave * sin_turn(turns * 9.0F - deformation);
        // Deform along the existing rays before applying a common small tilt.
        const float amplitude = wave * reach;
        outline[i] = {amplitude * (p.x * cosine - p.y * sine), amplitude * (p.x * sine + p.y * cosine)};
    }

    constexpr Color midnight = rgb(2, 1, 9);
    constexpr Color depth = rgb(10, 3, 24);
    constexpr std::array<uint32_t, 8> colors{
        0x00FFDE, 0x00CAFF, 0x284AFF, 0x8920FF, 0xF000FF, 0xFF126C, 0xAE16FF, 0x1267FF};
    const float phase = static_cast<float>(std::fmod(frame.time, 63.0) / 63.0);
    canvas.background(midnight, depth, midnight);

    const auto outline_at = [&](float scale, Color color, Color fringe) {
        const auto project = [&](std::size_t index) {
            return view.point(outline[index].x * scale, outline[index].y * scale);
        };
        const Point first = project(0);
        Point previous = first;
        for (std::size_t i = stride; i < outline.size(); i += stride) {
            const Point next = project(i);
            canvas.neon_line(previous, next, color, fringe);
            previous = next;
        }
        canvas.neon_line(previous, first, color, fringe);
    };

    const int shells = detailed ? 13 : 9;
    for (int i = 0; i < shells; ++i) {
        const float layer = static_cast<float>(i) / (shells - 1);
        const float front = accent.sample(layer, kMorphPulse);
        const float scale = 0.09F + layer * 0.91F + 0.020F * front * (0.25F + 0.75F * layer);
        const Color shade = palette(colors, phase + 0.86F * layer);
        const float glow = 0.76F + 0.10F * cos_turn(deformation - layer) + 0.10F * treble;
        const bool rim = i == shells - 1;
        const Color base = mix(depth, shade, rim ? 1.0F : glow);
        // Bright gold crosses the cooler shells without washing out the
        // violet and cyan fringes between beats.
        const Color edge = mix(shade, rgb(255, 170, 16), level(front * 1.45F));
        const Color halo = mix(depth, edge, (rim ? 0.62F : 0.30F) + 0.85F * front);
        outline_at(scale, mix(base, rgb(255, 255, 178), level(1.25F * front)), halo);
    }
}

}  // namespace symphony
