#pragma once

#include "../protocol/BinaryFastProtocol.hpp"

#include <cstring>
#include <immintrin.h>

namespace ultra {

class SimdDecoder {
public:
    static FastOrder decode(const BinaryFastPacket* packet) noexcept {
        BinaryFastPacket local{};
#if defined(__AVX2__)
        const __m256i raw = _mm256_load_si256(reinterpret_cast<const __m256i*>(packet));
        _mm256_store_si256(reinterpret_cast<__m256i*>(&local), raw);
#else
        std::memcpy(&local, packet, sizeof(local));
#endif
        return {local.order_id, local.price, local.quantity, local.side, local.type};
    }
};

}
