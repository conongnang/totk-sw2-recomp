// What the log says of a picked preset that is not drawn: once when it has not been for a while, and once when it is again.
// Plain code: tests/test_totk_filters.py.
#pragma once

#include <cstdint>

namespace mkwvk::reshade {

/// The presents in a row without the effect after which the log says so: 10 s at 60 fps, past a load or a compile
constexpr uint32_t kUndrawnPresents = 600;

struct Watch {
    enum class Say { Nothing, NotDrawn, Again };
    uint32_t idle = 0;
    bool told = false;

    /// A present with a preset picked; drawn: the effect was recorded since the last one
    Say present(bool drawn) {
        if (drawn) {
            const bool again = told;
            *this = {};
            return again ? Say::Again : Say::Nothing;
        }
        if (told || ++idle < kUndrawnPresents) return Say::Nothing;
        told = true;
        return Say::NotDrawn;
    }
};

}  // namespace mkwvk::reshade
