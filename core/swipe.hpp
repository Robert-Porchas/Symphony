#pragma once

#include <algorithm>
#include <cstdlib>

namespace symphony {

class Swipe {
public:
    // Commit on release so a single contact can switch at most one mode.
    int update(bool pressed, int x = 0, int y = 0)
    {
        if (!pressed) {
            const int direction = tracking_ && std::abs(dx_) >= 72 &&
                                  std::abs(dx_) * 2 >= vertical_travel_ * 3
                                      ? (dx_ < 0 ? 1 : -1)
                                      : 0;
            cancel();
            return direction;
        }
        if (!tracking_) {
            tracking_ = true;
            start_x_ = x;
            start_y_ = y;
        }
        dx_ = x - start_x_;
        vertical_travel_ = std::max(vertical_travel_, std::abs(y - start_y_));
        return 0;
    }

    void cancel()
    {
        tracking_ = false;
        dx_ = 0;
        vertical_travel_ = 0;
    }

private:
    bool tracking_ = false;
    int start_x_ = 0;
    int start_y_ = 0;
    int dx_ = 0;
    int vertical_travel_ = 0;
};

} // namespace symphony
