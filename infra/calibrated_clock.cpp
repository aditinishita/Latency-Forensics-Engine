#include "calibrated_clock.h"
#include "../engine/core/timing.h"
#include <algorithm>

double CalibratedClock::measure_tsc_ghz() {
    tsc_ghz_ = calibrate_tsc_ghz();
    return tsc_ghz_;
}
