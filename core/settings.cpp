#include "settings.hpp"

#include <algorithm>
#include <cstring>

namespace symphony {
namespace {

constexpr int kTop = 56, kRow = 90, kTrack = 57;
constexpr int kLeft = 36, kRight = 292;
constexpr Color kText = rgb(232, 238, 255);
constexpr Color kAccent = rgb(75, 230, 220);

bool on_gear(int x, int y) {
    return x >= 0 && x < 56 && y >= 0 && y < 56;
}

// Five columns per glyph, low bit at the top.
void text(Canvas& canvas, int x, int y, const char* label, Color color) {
    constexpr char alphabet[] = "0123456789.xABCDEFGHIJKLMNOPQRSTUVWXYZ";
    constexpr uint8_t glyphs[][5] = {
        {62,81,73,69,62}, {0,66,127,64,0}, {66,97,81,73,70}, {33,65,69,75,49},
        {24,20,18,127,16}, {39,69,69,69,57}, {60,74,73,73,48}, {1,113,9,5,3},
        {54,73,73,73,54}, {6,73,73,41,30}, {0,96,96,0,0}, {34,20,8,20,34},
        {126,9,9,9,126}, {127,73,73,73,54}, {62,65,65,65,34}, {127,65,65,34,28},
        {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122}, {127,8,8,8,127},
        {0,65,127,65,0}, {32,64,65,63,1}, {127,8,20,34,65}, {127,64,64,64,64},
        {127,2,12,2,127}, {127,2,4,8,127}, {62,65,65,65,62}, {127,9,9,9,6},
        {62,65,81,33,94}, {127,9,25,41,70}, {38,73,73,73,50}, {1,1,127,1,1},
        {63,64,64,64,63}, {31,32,64,32,31}, {63,64,56,64,63}, {99,20,8,20,99},
        {3,4,120,4,3}, {97,81,73,69,67}
    };
    static_assert(sizeof(glyphs) / 5 == sizeof(alphabet) - 1);
    for (; *label; ++label, x += 12) {
        const char* glyph = std::strchr(alphabet, *label);
        if (!glyph) continue;
        for (int col = 0; col < 5; ++col) {
            for (int row = 0; row < 7; ++row) {
                if (glyphs[glyph - alphabet][col] & (1 << row)) {
                    canvas.rect(x + col * 2, y + row * 2, 2, 2, color);
                }
            }
        }
    }
}

void disc(Canvas& canvas, int x, int y, int radius, Color color) {
    int dx = radius;
    for (int dy = 0; dy <= radius; ++dy) {
        while (dx * dx + dy * dy > radius * radius) --dx;
        canvas.span(x - dx, x + dx + 1, y + dy, color);
        if (dy) canvas.span(x - dx, x + dx + 1, y - dy, color);
    }
}

} // namespace

void Settings::draw(Canvas& canvas) const {
    for (int y = -12; y <= 12; ++y) {
        for (int x = -12; x <= 12; ++x) {
            const int r2 = x * x + y * y;
            const bool tooth = std::min(std::abs(x), std::abs(y)) <= 2 ||
                               std::abs(std::abs(x) - std::abs(y)) <= 3;
            if (r2 >= 20 && (r2 <= 85 || (tooth && r2 <= 150))) {
                canvas.blend_pixel({28 + x, 28 + y}, kText, open ? 0.90F : 0.35F);
            }
        }
    }
    if (!open) return;
    constexpr int height = kRow * kSliders.size();
    for (int y = 0; y < height; ++y) {
        const int edge = std::min(y, height - y - 1);
        const int inset = edge < 8 ? (8 - edge) * (8 - edge) / 10 : 0;
        canvas.span(12 + inset, 316 - inset, kTop + y, rgb(22, 24, 42));
    }
    for (std::size_t i = 0; i < kSliders.size(); ++i) {
        const auto& slider = kSliders[i];
        const int y = kTop + i * kRow;
        const int value = values[i];
        const char number[] = {char('0' + value / 10), '.', char('0' + value % 10), 'x', 0};
        text(canvas, kLeft, y + 16, slider.label, kText);
        text(canvas, kRight - 46, y + 16, number, kAccent);
        const int range = slider.maximum - slider.minimum;
        const int x = kLeft + ((value - slider.minimum) * (kRight - kLeft) + range / 2) / range;
        canvas.rect(kLeft, y + kTrack - 2, kRight - kLeft, 5, rgb(72, 78, 103));
        canvas.rect(kLeft, y + kTrack - 2, x - kLeft, 5, kAccent);
        disc(canvas, x, y + kTrack, 10, kText);
        disc(canvas, x, y + kTrack, 5, kAccent);
    }
}

void Controls::cancel() {
    target_ = Target::None;
    swipe_.cancel();
}

int Controls::update(bool pressed, int x, int y) {
    if (!pressed) {
        if (target_ == Target::Gear) settings_.open = !settings_.open;
        const int direction = swipe_.update(false);
        cancel();
        return direction;
    }
    // Capture the contact so dragging past a slider end never changes mode.
    if (target_ == Target::None) {
        if (on_gear(x, y)) {
            target_ = Target::Gear;
        } else if (settings_.open) {
            target_ = Target::Panel;
            const int local = y - kTop;
            if (x < 12 || x >= 316 || local < 0 || local >= int(kSliders.size()) * kRow) {
                settings_.open = false;
            } else if (std::abs(local % kRow - kTrack) <= 24) {
                target_ = Target::Slider;
                row_ = local / kRow;
            }
        } else {
            target_ = Target::Artwork;
        }
    }
    if (target_ == Target::Gear && !on_gear(x, y)) target_ = Target::Panel;
    if (target_ == Target::Artwork) return swipe_.update(true, x, y);
    if (target_ == Target::Slider) {
        const auto& slider = kSliders[row_];
        const int offset = std::clamp(x, kLeft, kRight) - kLeft;
        const int width = kRight - kLeft;
        settings_.values[row_] = slider.minimum +
            (offset * (slider.maximum - slider.minimum) + width / 2) / width;
    }
    return 0;
}

} // namespace symphony
