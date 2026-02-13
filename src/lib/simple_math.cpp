#include "simple_math.h"

namespace simple_math {

std::uint32_t mix_accumulate(std::uint32_t x) {
    x ^= (x << 13);
    x ^= (x >> 17);
    x ^= (x << 5);
    return (x * 2654435761u) + 97u;
}

}
