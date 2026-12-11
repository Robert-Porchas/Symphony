#pragma once

#include "visual_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace symphony::visual::morph_contour {

inline constexpr std::size_t kVertexCount = 80;
inline constexpr double kHoldSeconds = 3.4;
inline constexpr double kTransitionSeconds = 5.0;
inline constexpr double kShapeSeconds = kHoldSeconds + kTransitionSeconds;
inline constexpr double kLoopSeconds = 3.0 * kShapeSeconds;

enum class Shape : uint8_t { Star, Circle, Heart };

struct Moment {
    Shape from;
    Shape to;
    float blend;
};

inline Moment sample(double seconds) {
    const double elapsed = std::fmod(std::max(0.0, seconds), kLoopSeconds);
    const int index = std::min(2, static_cast<int>(elapsed / kShapeSeconds));
    const float t = std::clamp(
        static_cast<float>((elapsed - index * kShapeSeconds - kHoldSeconds) / kTransitionSeconds),
        0.0F, 1.0F);
    const float eased = t * t * t * (t * (6.0F * t - 15.0F) + 10.0F);
    return {static_cast<Shape>(index), static_cast<Shape>((index + 1) % 3), std::clamp(eased, 0.0F, 1.0F)};
}

namespace detail {

using Contour = std::array<Vec2, kVertexCount>;
constexpr std::size_t kHeartSamples = 160;

constexpr Vec2 ray(std::size_t index) {
    const float turns = static_cast<float>(index) / kVertexCount;
    return {sin_turn(turns), -cos_turn(turns)};
}

constexpr Vec2 multiply(Vec2 vector, float magnitude) {
    return {vector.x * magnitude, vector.y * magnitude};
}

constexpr float cross(Vec2 a, Vec2 b) {
    return a.x * b.y - a.y * b.x;
}

constexpr Vec2 subtract(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}

constexpr Contour circle() {
    Contour points{};
    for (std::size_t i = 0; i < points.size(); ++i) {
        points[i] = ray(i);
    }
    return points;
}

constexpr Contour star() {
    Contour points{};
    constexpr std::size_t samples_per_side = kVertexCount / 10;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const std::size_t side = i / samples_per_side;
        const Vec2 direction = ray(i);
        const Vec2 a = multiply(ray(side * samples_per_side), side % 2 == 0 ? 1.0F : 0.48F);
        const Vec2 b = multiply(ray((side + 1) * samples_per_side), side % 2 == 0 ? 0.48F : 1.0F);
        const Vec2 edge = subtract(b, a);
        points[i] = multiply(direction, cross(a, edge) / cross(direction, edge));
    }
    return points;
}

constexpr Contour heart() {
    std::array<Vec2, kHeartSamples + 1> outline{};
    for (std::size_t i = 0; i < kHeartSamples; ++i) {
        outline[i] = heart_curve(static_cast<float>(i) / kHeartSamples);
    }
    outline.back() = outline.front();

    // Correspondence uses the same upward origin ray and clockwise winding.
    // A radial interpolation on ordered rays remains a simple closed contour.
    Contour points{};
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec2 direction = ray(i);
        float nearest = 2.0F;
        for (std::size_t j = 0; j < kHeartSamples; ++j) {
            const Vec2 a = outline[j];
            const Vec2 edge = subtract(outline[j + 1], a);
            const float denominator = cross(direction, edge);
            constexpr float tolerance = 0.00001F;
            if (denominator > -tolerance && denominator < tolerance) {
                continue;
            }
            const float segment = cross(a, direction) / denominator;
            const float radius = cross(a, edge) / denominator;
            if (segment >= -tolerance && segment <= 1.0F + tolerance && radius > 0.0F && radius < nearest) {
                nearest = radius;
            }
        }
        points[i] = multiply(direction, nearest);
    }
    return points;
}

inline constexpr std::array<Contour, 3> kShapes{star(), circle(), heart()};

constexpr bool normalized() {
    for (const auto& shape : kShapes) {
        for (const Vec2 point : shape) {
            const float length_squared = point.x * point.x + point.y * point.y;
            if (length_squared < 0.14F || length_squared > 1.44F) {
                return false;
            }
        }
    }
    return true;
}

static_assert(kVertexCount % 10 == 0, "Star tip rays must be sampled");
static_assert(normalized(), "Every ray must hit each normalized shape");

}  // namespace detail

constexpr Vec2 base_vertex(Shape shape, std::size_t index) {
    return detail::kShapes[static_cast<std::size_t>(shape)][index];
}

constexpr Vec2 vertex(Moment moment, std::size_t index) {
    const Vec2 a = base_vertex(moment.from, index);
    const Vec2 b = base_vertex(moment.to, index);
    return {a.x + (b.x - a.x) * moment.blend, a.y + (b.y - a.y) * moment.blend};
}

}  // namespace symphony::visual::morph_contour
