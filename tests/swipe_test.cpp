#include "swipe.hpp"

#include <cassert>

int main()
{
    symphony::Swipe swipe;
    assert(swipe.update(false) == 0);
    assert(swipe.update(true, 100, 100) == 0);
    assert(swipe.update(false) == 0);
    assert(swipe.update(true, 100, 100) == 0);
    assert(swipe.update(true, 145, 101) == 0);
    assert(swipe.update(false) == 0);

    assert(swipe.update(true, 450, 100) == 0);
    assert(swipe.update(true, 370, 108) == 0);
    assert(swipe.update(true, 290, 102) == 0);
    assert(swipe.update(false) == 1);
    assert(swipe.update(false) == 0);

    assert(swipe.update(true, 200, 100) == 0);
    assert(swipe.update(true, 272, 105) == 0);
    assert(swipe.update(false) == -1);

    assert(swipe.update(true, 200, 100) == 0);
    assert(swipe.update(true, 300, 275) == 0);
    assert(swipe.update(true, 310, 100) == 0);
    assert(swipe.update(false) == 0);

    assert(swipe.update(true, 200, 100) == 0);
    assert(swipe.update(true, 350, 100) == 0);
    swipe.cancel();
    assert(swipe.update(false) == 0);

    assert(swipe.update(true, 200, 100) == 0);
    assert(swipe.update(true, 320, 100) == 0);
    assert(swipe.update(true, 212, 100) == 0);
    assert(swipe.update(false) == 0);
}
