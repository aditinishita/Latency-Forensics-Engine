#pragma once
#include <cstdint>





enum class MarketRegime : uint8_t {
    NORMAL            = 0,
    FLASH_CRASH       = 1,
    LIQUIDITY_DROUGHT = 2,
    QUOTE_STUFFING    = 3,
    TOXIC_SWEEP       = 4,
    CANCEL_STORM      = 5,
    OPENING_BURST     = 6,

    REGIME_COUNT      = 7,
};

inline const char* regime_name(MarketRegime r) {
    switch (r) {
        case MarketRegime::NORMAL:            return "NORMAL";
        case MarketRegime::FLASH_CRASH:       return "FLASH_CRASH";
        case MarketRegime::LIQUIDITY_DROUGHT: return "LIQUIDITY_DROUGHT";
        case MarketRegime::QUOTE_STUFFING:    return "QUOTE_STUFFING";
        case MarketRegime::TOXIC_SWEEP:       return "TOXIC_SWEEP";
        case MarketRegime::CANCEL_STORM:      return "CANCEL_STORM";
        case MarketRegime::OPENING_BURST:     return "OPENING_BURST";
        default:                              return "UNKNOWN";
    }
}


struct RegimeParams {

    double cancel_ratio;
    double aggressive_ratio;


    double price_stddev_scale;
    double price_bias;
    double price_cluster_sigma;


    double qty_scale;
    uint32_t qty_spike_min;


    uint32_t burst_repeat;
    bool     cancel_recent_bias;


    double transition_prob;
};


inline RegimeParams regime_params(MarketRegime r) {
    switch (r) {
        case MarketRegime::NORMAL:
            return {0.20, 0.10, 1.0,  0.0,  0.0,   1.0,  0,    1,  false, 0.0002};
        case MarketRegime::FLASH_CRASH:
            return {0.05, 0.75, 2.0, -80.0, 0.0,   8.0,  500,  1,  false, 0.001};
        case MarketRegime::LIQUIDITY_DROUGHT:
            return {0.82, 0.05, 0.5,  0.0,  0.0,   0.4,  0,    1,  false, 0.0005};
        case MarketRegime::QUOTE_STUFFING:
            return {0.70, 0.02, 0.3,  0.0,  5.0,   0.5,  0,    16, false, 0.001};
        case MarketRegime::TOXIC_SWEEP:
            return {0.02, 0.95, 3.0,  0.0,  0.0,  20.0,  2000, 1,  false, 0.0008};
        case MarketRegime::CANCEL_STORM:
            return {0.92, 0.01, 0.8,  0.0,  0.0,   0.3,  0,    1,  true,  0.0005};
        case MarketRegime::OPENING_BURST:
            return {0.08, 0.30, 0.4,  0.0,  8.0,   5.0,  0,    1,  false, 0.001};
        default:
            return {0.20, 0.10, 1.0,  0.0,  0.0,   1.0,  0,    1,  false, 0.0002};
    }
}



struct RegimeTransition {
    MarketRegime next;
    uint32_t     weight;
};


inline MarketRegime regime_transition(MarketRegime current, uint32_t roll) {

    static const RegimeTransition table[(int)MarketRegime::REGIME_COUNT][4] = {

        {{MarketRegime::NORMAL, 80}, {MarketRegime::FLASH_CRASH, 5},
         {MarketRegime::QUOTE_STUFFING, 5}, {MarketRegime::TOXIC_SWEEP, 10}},

        {{MarketRegime::NORMAL, 60}, {MarketRegime::LIQUIDITY_DROUGHT, 30},
         {MarketRegime::CANCEL_STORM, 5}, {MarketRegime::FLASH_CRASH, 5}},

        {{MarketRegime::NORMAL, 70}, {MarketRegime::CANCEL_STORM, 20},
         {MarketRegime::LIQUIDITY_DROUGHT, 5}, {MarketRegime::QUOTE_STUFFING, 5}},

        {{MarketRegime::NORMAL, 75}, {MarketRegime::CANCEL_STORM, 15},
         {MarketRegime::TOXIC_SWEEP, 5}, {MarketRegime::QUOTE_STUFFING, 5}},

        {{MarketRegime::NORMAL, 55}, {MarketRegime::FLASH_CRASH, 20},
         {MarketRegime::LIQUIDITY_DROUGHT, 20}, {MarketRegime::TOXIC_SWEEP, 5}},

        {{MarketRegime::NORMAL, 65}, {MarketRegime::LIQUIDITY_DROUGHT, 25},
         {MarketRegime::QUOTE_STUFFING, 5}, {MarketRegime::CANCEL_STORM, 5}},

        {{MarketRegime::NORMAL, 90}, {MarketRegime::TOXIC_SWEEP, 5},
         {MarketRegime::FLASH_CRASH, 3}, {MarketRegime::OPENING_BURST, 2}},
    };

    uint32_t cumulative = 0;
    for (int i = 0; i < 4; i++) {
        cumulative += table[(int)current][i].weight;
        if (roll < cumulative) return table[(int)current][i].next;
    }
    return MarketRegime::NORMAL;
}
