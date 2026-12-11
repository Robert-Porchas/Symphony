#include "visualizer.hpp"

#include "morph_contour.hpp"
#include "visual_detail.hpp"

#include <array>
#include <cmath>

namespace symphony {

void VisualizerEngine::Morphing::draw(const Frame& frame) {
    using namespace visual;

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
    const float reach = 187.0F + 39.0F * bass + 9.0F * frame.pulse + 5.0F * sin_turn(deformation);
    const float shape_wave = 0.014F + 0.050F * mid + 0.017F * frame.pulse;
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

    constexpr Color midnight = rgb(8, 5, 16);
    constexpr Color depth = rgb(25, 12, 32);
    constexpr Color ivory = rgb(255, 235, 239);
    constexpr std::array<uint32_t, 5> colors{0x9D75EC, 0xDD65BE, 0xFF927E, 0xD2A4EB, 0x6BBBE9};
    const float phase = static_cast<float>(std::fmod(frame.time, 63.0) / 63.0);
    const Color key = palette(colors, phase);
    canvas.background(midnight, mix(depth, key, 0.035F), midnight);

    const auto outline_at = [&](float scale, Color color) {
        const auto project = [&](std::size_t index) {
            return view.point(outline[index].x * scale, outline[index].y * scale);
        };
        const Point first = project(0);
        Point previous = first;
        for (std::size_t i = stride; i < outline.size(); i += stride) {
            const Point next = project(i);
            canvas.line(previous, next, color);
            previous = next;
        }
        canvas.line(previous, first, color);
    };

    const int shells = detailed ? 12 : 8;
    for (int i = 0; i < shells; ++i) {
        const float layer = static_cast<float>(i) / (shells - 1);
        const float scale = 0.14F + layer * 0.80F;
        const Color shade = palette(colors, phase + 0.26F * (1.0F - layer));
        const float glow = 0.38F + 0.33F * layer + 0.12F * cos_turn(deformation - 1.17F * layer) +
                           0.08F * treble + 0.09F * frame.pulse;
        outline_at(scale, mix(depth, shade, glow));
    }
    if (detailed) {
        outline_at(1.016F, mix(depth, key, 0.33F + 0.12F * treble));
        outline_at(0.984F, mix(depth, key, 0.61F + 0.12F * frame.pulse));
    }
    outline_at(1.0F, mix(key, ivory, 0.20F + 0.14F * treble + 0.14F * frame.pulse));
}

}  // namespace symphony
