#include <orion/PhysicalProfile.h>

namespace orion {
/// @satisfies R323
const ConstantTable& physicalConstantsCatalogue()
{
    static constexpr ConstantTable records {
        { { .symbol = "DeltaNuCs", .value = 9192631770., .unit = "Hz", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "c", .value = 299792458., .unit = "m/s", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "h", .value = 6.62607015e-34, .unit = "J s", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "e", .value = 1.602176634e-19, .unit = "C", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "k", .value = 1.380649e-23, .unit = "J/K", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "NA", .value = 6.02214076e23, .unit = "1/mol", .source = "BIPM SI 9", .uncertainty = 0 },
            { .symbol = "Kcd", .value = 683., .unit = "lm/W", .source = "BIPM SI 9", .uncertainty = 0 },

            { .symbol        = "G",
                .value       = 6.67430e-11,
                .unit        = "m^3/(kg s^2)",
                .source      = "CODATA 2022",
                .uncertainty = 1.5e-15 } }
    };
    return records;
}
}
