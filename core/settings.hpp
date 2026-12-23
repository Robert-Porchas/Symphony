#pragma once

#include "renderer.hpp"
#include "swipe.hpp"
#include <array>

namespace symphony {

// Each entry adds a labeled slider row. Store values in tenths.
struct Slider {
    const char* label;
    int minimum, initial, maximum;
};
inline constexpr std::array<Slider, 1> kSliders{{{"SENSITIVITY", 0, 10, 40}}};

struct Settings {
    Settings() {
        for (std::size_t i = 0; i < kSliders.size(); ++i) values[i] = kSliders[i].initial;
    }
    float sensitivity() const { return values[0] * 0.1F; }
    void draw(Canvas& canvas) const;

    std::array<int, kSliders.size()> values{};
    bool open = false;
};

class Controls {
public:
    int update(bool pressed, int x = 0, int y = 0);
    void cancel();
    const Settings& settings() const { return settings_; }

private:
    enum class Target { None, Gear, Panel, Slider, Artwork };
    Target target_ = Target::None;
    int row_ = 0;
    Swipe swipe_;
    Settings settings_;
};

} // namespace symphony
