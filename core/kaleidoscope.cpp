#include "visual_detail.hpp"
#include "visualizer.hpp"

#include <array>
#include <cmath>

namespace symphony {
namespace {

using namespace visual;

constexpr std::array<uint32_t, 6> kPetalColors{
    0xd54678, 0xde5951, 0xed9a4c, 0xfbc178, 0xc96c9e, 0xa35ab9,
};
constexpr std::array<uint32_t, 6> kCrownColors{
    0xbb81db, 0xe590b8, 0xf49e82, 0xffde9e, 0xe195aa, 0xc791dc,
};

Vec2 radial(float turns, float radius) {
    return {cos_turn(turns) * radius, sin_turn(turns) * radius};
}

Point transform(const View& view, Vec2 axis, Vec2 vertex, float reflection = 1.0F) {
    const float side = reflection * vertex.y;
    return view.point(axis.x * vertex.x - axis.y * side, axis.y * vertex.x + axis.x * side);
}

Vec2 between(Vec2 start, Vec2 end, float amount) {
    return {start.x + (end.x - start.x) * amount, start.y + (end.y - start.y) * amount};
}

}  // namespace

void VisualizerEngine::Kaleidoscope::draw(const Frame& frame) {
    auto& canvas = frame.canvas;
    const View view(canvas);
    bass = follow(bass, level(frame.audio.bass), frame.dt, 0.13F, 0.42F);
    mid = follow(mid, level(frame.audio.mid), frame.dt, 0.19F, 0.48F);
    treble = follow(treble, level(frame.audio.treble), frame.dt, 0.07F, 0.31F);
    advance(rotation, 0.018F + 0.006F * mid, frame.dt);
    advance(drift, 0.106F + 0.044F * mid + 0.021F * frame.pulse, frame.dt);

    constexpr Color night = rgb(11, 5, 16);
    constexpr Color glow = rgb(32, 12, 29);
    constexpr Color cream = rgb(255, 230, 184);
    canvas.background(night, glow, night);

    constexpr double cycle_seconds = 54.0;
    const float phase = static_cast<float>(std::fmod(frame.time, cycle_seconds) / cycle_seconds);
    const Color petal = palette(kPetalColors, phase);
    const Color crown = palette(kCrownColors, phase);
    const bool detailed = frame.quality == VisualQuality::Normal;
    const int sectors = detailed ? 8 : 6;
    const float sector = 1.0F / sectors;

    const float opening = level(0.41F + 0.27F * sin_turn(drift - 0.10F) +
                                0.25F * bass + 0.12F * frame.pulse);
    const float twist = (0.082F + 0.22F * mid) * sin_turn(drift + 0.21F);
    const float reach = 197.0F + 22.0F * bass + 15.0F * opening;
    const float root_radius = 36.0F + 20.0F * opening;
    const float hinge_radius = 138.0F - 52.0F * opening + 22.0F * twist;
    const float tip_radius = reach - 22.0F + 28.0F * opening - 62.0F * twist * twist;
    const Vec2 shoulder = radial(sector * (0.13F + 0.23F * opening - 0.12F * twist),
                                 reach * 0.63F + 14.0F * twist);
    const Vec2 fork = radial(sector * (0.29F - 0.18F * opening + 0.20F * twist),
                             reach - 29.0F * opening + 9.0F * twist);
    const Vec2 fold_midpoint = between(shoulder, fork, 0.48F);
    const Vec2 etch_start = between({hinge_radius, 0.0F}, fold_midpoint, 0.55F);
    const Vec2 etch_end = between(etch_start, fork, 0.23F + 0.28F * treble);

    const Color shoulder_face = mix(glow, petal, 0.48F + 0.14F * opening);
    const Color open_face = mix(glow, petal, 0.76F + 0.18F * opening);
    const Color tucked_face = mix(glow, petal, 0.37F + 0.29F * (1.0F - opening));
    const Color edge = mix(petal, cream, 0.17F + 0.23F * opening);
    const Color crease = mix(glow, petal, 0.80F);
    const Color engraving = mix(petal, cream, 0.32F + 0.49F * treble + 0.12F * frame.pulse);
    const Color seed = mix(glow, crown, 0.32F + 0.49F * treble);
    const float seed_radius = 246.0F + 10.0F * opening;

    // Mirror a single articulated petal, then rotate it into each sector.
    // The hinge slides toward the center as the shoulder opens, exposing the light face.
    for (int i = 0; i < sectors; ++i) {
        const float turn = rotation + (i + 0.30F * twist) * sector;
        const Vec2 axis = radial(turn, 1.0F);
        const Point root = transform(view, axis, {root_radius, 0.0F});
        const Point hinge = transform(view, axis, {hinge_radius, 0.0F});
        const Point tip = transform(view, axis, {tip_radius, 0.0F});
        for (float side : {-1.0F, 1.0F}) {
            const Point wing = transform(view, axis, shoulder, side);
            const Point corner = transform(view, axis, fork, side);
            canvas.triangle(root, wing, hinge, shoulder_face);
            canvas.triangle(hinge, wing, corner, open_face);
            canvas.triangle(hinge, corner, tip, tucked_face);
            canvas.line(root, wing, crease);
            canvas.line(wing, corner, edge);
            canvas.line(corner, tip, edge);
            canvas.line(wing, hinge, crease);
            if (detailed) {
                canvas.line(transform(view, axis, etch_start, side),
                            transform(view, axis, etch_end, side), engraving);
            }
        }
        canvas.line(hinge, tip, crease);

        const Vec2 gap = radial(turn + 0.5F * sector, 1.0F);
        const Point seed_tip = transform(view, gap, {seed_radius + 9.0F + 7.0F * treble, 0.0F});
        const Point seed_root = transform(view, gap, {seed_radius - 6.0F, 0.0F});
        for (float side : {-1.0F, 1.0F}) {
            const Point seed_wing = transform(view, gap, {seed_radius, 3.0F + 4.0F * treble}, side);
            canvas.line(seed_root, seed_wing, seed);
            canvas.line(seed_wing, seed_tip, seed);
        }
    }

    // The inner crown shifts against the outer petals while its own wedge opens.
    const float unroll = 0.5F + 0.5F * cos_turn(drift + 0.37F);
    const float inner_turn = rotation - sector * (0.27F + 0.86F * twist);
    const float inner_root = 16.0F + 8.0F * bass;
    const float inner_tip = 75.0F + 21.0F * unroll + 18.0F * mid;
    const Vec2 inner_wing = radial(sector * (0.40F - 0.19F * unroll), 47.0F + 10.0F * bass);
    const Color inner_face = mix(glow, crown, 0.59F + 0.16F * unroll);
    const Color inner_edge = mix(crown, cream, 0.29F + 0.17F * frame.pulse);
    const Color inner_ridge = mix(glow, crown, 0.44F);
    for (int i = 0; i < sectors; ++i) {
        const Vec2 axis = radial(inner_turn + i * sector, 1.0F);
        const Point root = transform(view, axis, {inner_root, 0.0F});
        const Point tip = transform(view, axis, {inner_tip, 0.0F});
        const Point left = transform(view, axis, inner_wing, -1.0F);
        const Point right = transform(view, axis, inner_wing);
        canvas.triangle(root, left, tip, inner_face);
        canvas.triangle(root, right, tip, inner_face);
        canvas.line(left, tip, inner_edge);
        canvas.line(right, tip, inner_edge);
        canvas.line(root, tip, inner_ridge);
    }
}

}  // namespace symphony
