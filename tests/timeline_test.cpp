#include "../src/timeline.h"

#include <cassert>
#include <limits>

int main() {
    using windows_smtc::make_timeline;
    using windows_smtc::seconds_to_ticks;
    assert(seconds_to_ticks(0.125) == 1250000);
    assert(seconds_to_ticks(0.0000001) == 1);
    assert(seconds_to_ticks(-1) == 0);
    assert(seconds_to_ticks(std::numeric_limits<double>::quiet_NaN()) == 0);
    assert(seconds_to_ticks(std::numeric_limits<double>::infinity()) == 0);

    const auto song = make_timeline(247.125, 85.625);
    assert(song.duration == 2471250000LL);
    assert(song.position == 856250000);
    assert(make_timeline(247.125, 0).position == 0);
    assert(make_timeline(247.125, 300).position == song.duration);
    assert(make_timeline(0, 300).position == 0);
}
