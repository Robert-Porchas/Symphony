#include "renderer.hpp"

#include <algorithm>
#include <cstdlib>

namespace symphony {
namespace {

Color interpolate(Color first, Color second, float blend, float rounding) {
    const auto channel = [first, second, blend, rounding](unsigned shift, unsigned mask) {
        const int from = (first >> shift) & mask;
        const int to = (second >> shift) & mask;
        return static_cast<unsigned>(from + (to - from) * blend + rounding) << shift;
    };
    return static_cast<Color>(channel(11, 31) | channel(5, 63) | channel(0, 31));
}

}  // namespace

Color mix(Color first, Color second, float amount) {
    return interpolate(first, second, std::clamp(amount, 0.0F, 1.0F), 0.5F);
}

Canvas::Canvas(uint16_t* pixels, int width, int height, int stride)
    : pixels_(pixels), width_(width), height_(height), stride_(stride ? stride : width) {}

void Canvas::background(Color top, Color center, Color bottom) {
    const float step = 2.0F / static_cast<float>(std::max(height_ - 1, 1));
    for (int y = 0; y < height_; ++y) {
        const float t = std::min(2.0F, y * step);
        const bool upper = t < 1.0F;
        const Color from = upper ? top : center;
        const Color to = upper ? center : bottom;
        const float blend = upper ? t : t - 1.0F;

        // Ordered 2×2 dithering softens RGB565 banding. Color work stays per scanline.
        const Color even = interpolate(from, to, blend, (y & 1) ? 0.875F : 0.125F);
        const Color odd = interpolate(from, to, blend, (y & 1) ? 0.375F : 0.625F);
        auto* row = pixels_ + y * stride_;
        if (even == odd) {
            std::fill_n(row, width_, even);
            continue;
        }
        for (int x = 0; x + 1 < width_; x += 2) {
            row[x] = even;
            row[x + 1] = odd;
        }
        if (width_ & 1) {
            row[width_ - 1] = even;
        }
    }
}

bool Canvas::contains(Point point) const {
    return static_cast<unsigned>(point.x) < static_cast<unsigned>(width_) &&
           static_cast<unsigned>(point.y) < static_cast<unsigned>(height_);
}

void Canvas::pixel(Point point, Color color) {
    if (contains(point)) {
        pixels_[point.y * stride_ + point.x] = color;
    }
}

void Canvas::blend_pixel(Point point, Color color, float opacity) {
    if (contains(point)) {
        auto& pixel = pixels_[point.y * stride_ + point.x];
        pixel = mix(pixel, color, opacity);
    }
}

void Canvas::span(int x_begin, int x_end, int y, Color color) {
    const int start = std::max(0, x_begin);
    const int end = std::min(width_, x_end);
    if (static_cast<unsigned>(y) < static_cast<unsigned>(height_) && start < end) {
        std::fill_n(pixels_ + y * stride_ + start, end - start, color);
    }
}

void Canvas::rect(int x, int y, int width, int height, Color color) {
    const int start = std::max(0, x);
    const int end = std::min(width_, x + width);
    if (start >= end) {
        return;
    }
    const int last_row = std::min(height_, y + height);
    for (int row = std::max(0, y); row < last_row; ++row) {
        std::fill_n(pixels_ + row * stride_ + start, end - start, color);
    }
}

void Canvas::line(Point first, Point last, Color color) {
    const int dx = std::abs(last.x - first.x);
    const int dy = -std::abs(last.y - first.y);
    const int sx = first.x < last.x ? 1 : -1;
    const int sy = first.y < last.y ? 1 : -1;
    const bool inside = contains(first) && contains(last);
    int error = dx + dy;

    for (;;) {
        if (inside || contains(first)) {
            pixels_[first.y * stride_ + first.x] = color;
        }
        if (first.x == last.x && first.y == last.y) {
            break;
        }
        const int doubled = 2 * error;
        if (doubled >= dy) {
            first.x += sx;
            error += dy;
        }
        if (doubled <= dx) {
            first.y += sy;
            error += dx;
        }
    }
}

// Trace the core and its two dim neighbors in one walk. Choose the
// minor axis for the fringe to keep steep and shallow strokes equally lit.
void Canvas::neon_line(Point first, Point last, Color core, Color fringe) {
    const auto inset = [&](Point p) {
        return p.x > 0 && p.x < width_ - 1 && p.y > 0 && p.y < height_ - 1;
    };
    if (!inset(first) || !inset(last)) {
        line(first, last, core);
        return;
    }
    const int dx = std::abs(last.x - first.x);
    const int dy = std::abs(last.y - first.y);
    const int sx = first.x < last.x ? 1 : -1;
    const int sy = first.y < last.y ? stride_ : -stride_;
    const int major = std::max(dx, dy);
    const int minor = std::min(dx, dy);
    const int step = dx >= dy ? sx : sy;
    const int side = dx >= dy ? sy : sx;
    auto* pixel = pixels_ + first.y * stride_ + first.x;
    int error = major / 2;
    for (int i = 0; ; ++i) {
        pixel[-side] = fringe;
        pixel[0] = core;
        pixel[side] = fringe;
        if (i == major) {
            break;
        }
        pixel += step;
        error -= minor;
        if (error < 0) {
            error += major;
            pixel += side;
        }
    }
}

void Canvas::triangle(Point a, Point b, Point c, Color color) {
    if (a.y > b.y) std::swap(a, b);
    if (b.y > c.y) std::swap(b, c);
    if (a.y > b.y) std::swap(a, b);
    if (a.y == c.y) {
        return;
    }

    // Use the same long edge in each half. The lower scanline belongs to the next strip.
    constexpr int fraction = 1024;
    const int long_slope = (c.x - a.x) * fraction / (c.y - a.y);
    const auto half = [&](Point start, Point end) {
        const int first_y = std::max(0, start.y);
        const int last_y = std::min(height_, end.y);
        if (first_y >= last_y) {
            return;
        }
        const int short_slope = (end.x - start.x) * fraction / (end.y - start.y);
        int x_long = a.x * fraction + (first_y - a.y) * long_slope;
        int x_short = start.x * fraction + (first_y - start.y) * short_slope;
        for (int y = first_y; y < last_y; ++y) {
            span(std::min(x_long, x_short) / fraction,
                 std::max(x_long, x_short) / fraction + 1, y, color);
            x_long += long_slope;
            x_short += short_slope;
        }
    };
    half(a, b);
    half(b, c);
}

}  // namespace symphony
