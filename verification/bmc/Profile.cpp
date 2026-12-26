// @esbmc-extra-flags: --unwind 5 --memlimit 2048m
#include "../../src/orion/ProfileFields.h"
#include <cassert>

extern "C" unsigned nondet_uint();
#ifndef __ESBMC__
extern "C" void __ESBMC_assume(bool);
#endif

/// @brief Check the field mask of a candidate profile.
/// @details Visit all four fields for each possible set of prior observations.
/// @return Zero if the duplicate check agrees with the arithmetic oracle.
int main()
{
    const unsigned mask = nondet_uint();
    __ESBMC_assume(mask < 16u);
    for (unsigned i = 0; i < 4u; ++i) {
        const unsigned bit = 1u << i;
        const bool fresh   = orion::freshProfileField(mask, bit);
        assert(fresh == ((mask / bit) % 2u == 0u));
#ifdef BMC_VACUITY_PROBE
        __ESBMC_assert(fresh, "VANGUARD_VACUITY_PROBE");
#endif
    }
    return 0;
}
