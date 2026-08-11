#pragma once
#include <cstdint>




class CalibratedClock {
public:
    double tsc_ghz_;

    CalibratedClock() : tsc_ghz_(0.0) {}


    double measure_tsc_ghz();


    bool is_valid() const {
        return tsc_ghz_ > 1.0 && tsc_ghz_ < 6.0;
    }
};
