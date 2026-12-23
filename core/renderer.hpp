#pragma once

#include <cstdint>

namespace symphony {

using Color = uint16_t;

constexpr Color rgb(unsigned red, unsigned green, unsigned blue) {
    return static_cast<Color>(((red & 0xf8U) << 8U) |
                              ((green & 0xfcU) << 3U) | (blue >> 3U));
}

// Amount runs from zero (first) to one (second).
Color mix(Color first, Color second, float amount);

struct Point {
    int x;
    int y;
};

// Non-owning view of a writable framebuffer. Dimensions and stride are in pixels.
class Canvas {
public:
    Canvas(uint16_t* pixels, int width, int height, int stride = 0);

    int width() const { return width_; }
    int height() const { return height_; }

    void background(Color top, Color center, Color bottom);
    void pixel(Point point, Color color);
    void blend_pixel(Point point, Color color, float opacity);
    void span(int x_begin, int x_end, int y, Color color);
    void rect(int x, int y, int width, int height, Color color);
    void line(Point first, Point last, Color color);
    void neon_line(Point first, Point last, Color core, Color fringe);
    void triangle(Point a, Point b, Point c, Color color);

private:
    bool contains(Point point) const;

    uint16_t* pixels_;
    int width_;
    int height_;
    int stride_;
};

}  // namespace symphony
