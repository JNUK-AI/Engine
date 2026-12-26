#pragma once
#include <array>
#include <cstddef>

namespace orion {
/// @brief Signed powers of metre, kilogram, second, ampere, kelvin, mole and candela.
/// @details Use one signed integer for each base dimension.
using Dimensions = std::array<int, 7>;

/// @brief Store a scalar in coherent SI units.
/// @details The type carries the powers. No conversion to a bare number is implicit.
/// @tparam Powers Signed exponents in base unit order.
template <Dimensions Powers> struct Quantity final {
    double value; ///< Magnitude in the specified units.
};

/// @brief Read the base powers of a quantity.
/// @details The magnitude does not affect the result.
/// @tparam Powers Signed exponents in base unit order.
/// @param sample Quantity to inspect.
/// @return All seven exponents.
/// @satisfies R319
template <Dimensions Powers> constexpr Dimensions quantityDimensions(Quantity<Powers> sample)
{
    static_cast<void>(sample);
    return Powers;
}

/// @brief Add two compatible quantities.
/// @details Deduction must give identical powers for both inputs.
/// @tparam Powers Common dimension.
/// @param a First term.
/// @param b Second term.
/// @return Sum in the same units.
/// @satisfies R320
template <Dimensions Powers> constexpr Quantity<Powers> quantityAddition(Quantity<Powers> a, Quantity<Powers> b)
{
    return { a.value + b.value };
}

/// @brief Add compatible magnitudes.
/// @details Both operands use coherent units.
/// @tparam Powers Common dimension.
/// @param a First term.
/// @param b Second term.
/// @return Sum with unchanged powers.
template <Dimensions Powers> constexpr Quantity<Powers> operator+(Quantity<Powers> a, Quantity<Powers> b)
{
    return quantityAddition(a, b);
}

/// @brief Subtract compatible magnitudes.
/// @details Both operands must have the same type.
/// @tparam Powers Common dimension.
/// @param a Initial value.
/// @param b Amount to remove.
/// @return Difference with unchanged powers.
template <Dimensions Powers> constexpr Quantity<Powers> operator-(Quantity<Powers> a, Quantity<Powers> b)
{
    return { a.value - b.value };
}

/// @brief Combine exponents at translation time.
/// @details An exponent outside the signed range makes the constant expression invalid.
/// @param left First dimension.
/// @param right Second dimension.
/// @param divide Subtract powers for a quotient.
/// @return Combined dimension.
/// @satisfies R321
consteval Dimensions quantityProducts(Dimensions left, Dimensions right, bool divide)
{
    for (std::size_t i = 0; i < left.size(); ++i)
        left[i] = divide ? left[i] - right[i] : left[i] + right[i];
    return left;
}

/// @brief Multiply quantities.
/// @details Add corresponding powers.
/// @tparam A First dimension.
/// @tparam B Second dimension.
/// @param a First factor.
/// @param b Second factor.
/// @return Product in coherent units.
template <Dimensions A, Dimensions B>
constexpr Quantity<quantityProducts(A, B, false)> operator*(Quantity<A> a, Quantity<B> b)
{
    return { a.value * b.value };
}

/// @brief Divide quantities.
/// @details Use floating point division with a nonzero divisor.
/// @tparam A Numerator dimension.
/// @tparam B Denominator dimension.
/// @param a Numerator.
/// @param b Denominator.
/// @return Quotient with the denominator powers removed.
template <Dimensions A, Dimensions B>
constexpr Quantity<quantityProducts(A, B, true)> operator/(Quantity<A> a, Quantity<B> b)
{
    return { a.value / b.value };
}

/// @brief Metres.
/// @details Use coherent units for all arithmetic.
using Length = Quantity<Dimensions { 1, 0, 0, 0, 0, 0, 0 }>;
/// @brief Seconds.
/// @details Use coherent units for all arithmetic.
using Duration = Quantity<Dimensions { 0, 0, 1, 0, 0, 0, 0 }>;
/// @brief Metres per second squared.
/// @details Use coherent units for all arithmetic.
using Acceleration = Quantity<Dimensions { 1, 0, -2, 0, 0, 0, 0 }>;
/// @brief Pascals.
/// @details Use coherent units for all arithmetic.
using AbsolutePressure = Quantity<Dimensions { -1, 1, -2, 0, 0, 0, 0 }>;
/// @brief Kelvin interval.
/// @details Use coherent units for all arithmetic.
using TemperatureDifference = Quantity<Dimensions { 0, 0, 0, 0, 1, 0, 0 }>;

/// @brief Absolute temperature point.
/// @details Only differences can translate a point.
struct Temperature final {
    double kelvin; ///< Temperature from absolute zero.
};

/// @brief Convert a Celsius point to kelvins.
/// @details A Celsius interval uses TemperatureDifference directly.
/// @param celsius Absolute reading in degrees Celsius.
/// @return Absolute point in kelvins.
/// @satisfies R322
constexpr Temperature quantityTemperatureOffsets(double celsius)
{
    return { celsius + 273.15 };
}

/// @brief Measure a temperature interval.
/// @details The common origin cancels.
/// @param end Final point.
/// @param start Initial point.
/// @return Signed change in kelvins.
constexpr TemperatureDifference operator-(Temperature end, Temperature start)
{
    return { end.kelvin - start.kelvin };
}

/// @brief Translate an absolute temperature.
/// @details An interval has no origin offset.
/// @param start Initial point.
/// @param change Signed interval in kelvins.
/// @return Final point.
constexpr Temperature operator+(Temperature start, TemperatureDifference change)
{
    return { start.kelvin + change.value };
}
}
