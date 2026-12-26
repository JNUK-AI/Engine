#pragma once

namespace orion {
/// @brief Check whether a profile field is new.
/// @details Each supported field has one distinct bit.
/// @param seen Mask of fields in the current batch.
/// @param bit Bit for the next field.
/// @return True if the batch has no prior entry for this field.
constexpr bool freshProfileField(unsigned seen, unsigned bit)
{
    return (seen & bit) == 0u;
}
}
