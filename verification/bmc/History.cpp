#include "../../src/orion/History.h"
#include <cassert>

/// @brief Check every reachable history depth after one commit.
/// @details Test the production eviction predicate up to and including overflow.
/// @return Zero if all assertions hold.
int main()
{
    for (unsigned depth = 0; depth <= 64; ++depth) {
        unsigned size = depth + 1;
        if (orion::evictOldest(size))
            --size;
        assert(size == (depth == 64 ? 64 : depth + 1));
#ifdef BMC_VACUITY_PROBE
        assert(size < 64);
#endif
    }
    return 0;
}
