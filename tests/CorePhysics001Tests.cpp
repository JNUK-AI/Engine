#include "orion/Simulation.h"
#include "orion/World.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <initializer_list>
#include <limits>
#include <optional>
#include <orion/PhysicalProfile.h>
#include <orion/Project.h>
#include <orion/Quantity.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unistd.h>

/// @file
/// @brief Check physical units and the lifetime of the Play snapshot.
namespace orion::Tests {
/// @brief Test both additive operations at translation time.
/// @details A different dimension must fail each expression.
/// @tparam A Left operand.
/// @tparam B Right operand.
template <typename A, typename B>
concept Addable = requires(A left, B right) { left + right; };
/// @brief Test whether subtraction is valid.
/// @details The expression does not run.
/// @tparam A Left operand.
/// @tparam B Right operand.
template <typename A, typename B>
concept Subtractable = requires(A left, B right) { left - right; };

/// @brief Check the seven exponents.
/// @details Use distinct signs and nonzero entries on every axis.
TEST(QuantityDimensions, SignedAxes)
{
    constexpr Dimensions powers { 1, -2, 3, -4, 5, -6, 7 };
    constexpr Quantity<powers> sample { 2 };
    static_assert(quantityDimensions(sample) == powers);
    EXPECT_EQ(quantityDimensions(sample), powers);
}

/// @brief Reject mixed sums and differences.
/// @details Preserve the common dimension of compatible inputs.
TEST(QuantityAddition, MatchingAxes)
{
    static_assert(!Addable<Length, Duration>);
    static_assert(!Subtractable<Length, Duration>);
    constexpr Length left { 4 };
    constexpr Length right { 2 };
    EXPECT_DOUBLE_EQ((left + right).value, 6);
    EXPECT_DOUBLE_EQ((left - right).value, 2);
}

/// @brief Form and cancel acceleration.
/// @details Exercise repeated division and multiplication.
TEST(QuantityProducts, Acceleration)
{
    constexpr Length length { 18 };
    constexpr Duration time { 3 };
    constexpr Acceleration acceleration = length / time / time;
    constexpr Length restored           = acceleration * time * time;
    EXPECT_DOUBLE_EQ(acceleration.value, 2);
    EXPECT_DOUBLE_EQ(restored.value, length.value);
}

/// @brief Compare Celsius points and intervals.
/// @details A point has an offset. A difference has none.
TEST(QuantityTemperatureOffsets, IcePoint)
{
    constexpr Temperature ice  = quantityTemperatureOffsets(0);
    constexpr Temperature warm = quantityTemperatureOffsets(1);
    static_assert(!Addable<Temperature, Temperature>);
    static_assert(!Addable<TemperatureDifference, Temperature>);
    EXPECT_DOUBLE_EQ(ice.kelvin, 273.15);
    EXPECT_DOUBLE_EQ((warm - ice).value, 1);
    EXPECT_DOUBLE_EQ((ice + TemperatureDifference { 1 }).kelvin, warm.kelvin);
}

namespace {
/// @brief Check the source and uncertainty.
/// @details The last entry uses the measured gravitational constant.
/// @param record Published entry.
/// @param measured Whether the experiment has nonzero uncertainty.
void checkEdition(const PhysicalConstant& record, bool measured)
{
    constexpr double deviation     = 1.5e-15;
    const double uncertainty       = measured ? deviation : 0.;
    const std::string_view edition = measured ? "CODATA 2022" : "BIPM SI 9";
    EXPECT_EQ(record.source, edition);
    EXPECT_DOUBLE_EQ(record.uncertainty, uncertainty);
}
/// @brief Compare one catalogue entry with its source.
/// @details Check the unit separately from the numerical value.
/// @param index Catalogue position.
/// @param magnitude Reference magnitude.
/// @param unit Reference unit.
void checkRecord(std::size_t index, double magnitude, std::string_view unit)
{
    const PhysicalConstant& record = physicalConstantsCatalogue().at(index);
    constexpr std::size_t measured = 7;
    EXPECT_DOUBLE_EQ(record.value, magnitude);
    EXPECT_EQ(record.unit, unit);
    checkEdition(record, index == measured);
}
/// @brief Check an invalid batch.
/// @details Accept only the documented exception and a useful diagnostic.
/// @param registry Active registry.
/// @param batch Candidate selection.
void reject(Registry& registry, std::initializer_list<EnvironmentSetting> batch)
{
    try {
        registry.selectEnvironment(batch);
        ADD_FAILURE() << "Invalid batch accepted";
    } catch (const std::invalid_argument& error) {
        EXPECT_NE(std::string_view(error.what()).find("R326"), std::string_view::npos);
    }
}
/// @brief Check the lifetime of the active snapshot.
/// @details A stopped session has no active profile.
/// @param session Stopped simulation.
void checkStopped(const Simulation& session)
{
    try {
        static_cast<void>(session.physics());
        ADD_FAILURE() << "Stopped session still has a profile";
    } catch (const std::bad_optional_access&) {
        EXPECT_FALSE(session.active());
    }
}
/// @brief Restart a session with an independent registry.
/// @details The default profile must replace the earlier selection.
/// @param first Active session.
/// @param source Unmodified world.
void restart(Simulation& first, const World& source)
{
    EXPECT_EQ(PhysicalProfile::constants().data(), physicalConstantsCatalogue().data());
    first.stop();
    checkStopped(first);
    first.play(source, Registry { });
    EXPECT_DOUBLE_EQ(first.physics().gravityY.value, -9.81);
}
/// @brief Accept an entire valid batch after a failure.
/// @details Check the lower and upper physical limits.
/// @param session Simulation to restart.
/// @param registry Source of the selection.
void recover(Simulation& session, Registry& registry)
{
    session.stop();
    registry.selectEnvironment(
        { { .name = "gravity", .value = 0, .unit = "m/s^2" }, { .name = "temperature", .value = 0, .unit = "K" },
            { .name = "pressure", .value = 0, .unit = "Pa" }, { .name = "humidity", .value = 1, .unit = "1" } });
    session.play(World { }, registry);
    EXPECT_DOUBLE_EQ(session.physics().temperature.kelvin, 0);
    EXPECT_DOUBLE_EQ(session.physics().pressure.value, 0);
    EXPECT_DOUBLE_EQ(session.physics().humidity, 1);
}
}
/// @brief Check published values and units.
/// @details The final entry is a measurement with standard uncertainty.
TEST(PhysicalConstantsCatalogue, Editions)
{
    const ConstantTable& constants = physicalConstantsCatalogue();
    const std::array expected { 9192631770., 299792458., 6.62607015e-34, 1.602176634e-19, 1.380649e-23, 6.02214076e23,
        683., 6.67430e-11 };
    const std::array units { "Hz", "m/s", "J s", "C", "J/K", "1/mol", "lm/W", "m^3/(kg s^2)" };
    ASSERT_EQ(constants.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        checkRecord(i, expected.at(i), units.at(i));
    }
}

/// @brief Keep a snapshot across pause and resume.
/// @details A second session can select a different profile while the first stays active.
TEST(PhysicalProfileSessionConstants, Independent)
{
    Registry registry;
    Simulation first;
    Simulation second;
    World source;
    constexpr double lunar   = 1.62;
    constexpr double reduced = 4;
    double observed          = 0;
    registry.addSystem("probe", [&observed](World&, const Step& tick) { observed = tick.physics.gravityY.value; });
    registry.selectEnvironment({ { .name = "gravity", .value = lunar, .unit = "m/s^2" } });
    first.play(source, registry);
    first.pause(true);
    registry.selectEnvironment({ { .name = "gravity", .value = reduced, .unit = "m/s^2" } });
    second.play(source, registry);
    first.play(source, registry);
    first.advance(Step::seconds, { });
    EXPECT_DOUBLE_EQ(observed, -1.62);
    EXPECT_DOUBLE_EQ(first.physics().gravityY.value, -1.62);
    EXPECT_DOUBLE_EQ(second.physics().gravityY.value, -4);
    restart(first, source);
}

/// @brief Check the default gravity direction.
/// @details The local acceleration is independent of the gravitational constant.
TEST(PhysicalProfileDefaultGravity, Earth)
{
    const PhysicalProfile earth = physicalProfileDefaultGravity();
    EXPECT_DOUBLE_EQ(earth.gravityY.value, -9.81);
    EXPECT_DOUBLE_EQ(earth.temperature.kelvin, 288.15);
    EXPECT_DOUBLE_EQ(earth.pressure.value, 101325);
}

/// @brief Reject a malformed batch atomically.
/// @details Units, limits, duplicate fields and constant names cannot corrupt an earlier selection.
TEST(PhysicalProfileProfileValidation, Recovery)
{
    Registry registry;
    registry.selectEnvironment({ { .name = "gravity", .value = 2, .unit = "m/s^2" } });
    const std::array bad { EnvironmentSetting { .name = "gravity", .value = -1, .unit = "m/s^2" },
        EnvironmentSetting { .name = "gravity", .value = 1, .unit = "m" },
        EnvironmentSetting { .name = "temperature", .value = -1, .unit = "K" },
        EnvironmentSetting { .name = "temperature", .value = std::numeric_limits<double>::quiet_NaN(), .unit = "K" },
        EnvironmentSetting { .name = "pressure", .value = std::numeric_limits<double>::infinity(), .unit = "Pa" },
        EnvironmentSetting { .name = "pressure", .value = -1, .unit = "Pa" },
        EnvironmentSetting { .name = "humidity", .value = 1.1, .unit = "1" },
        EnvironmentSetting { .name = "humidity", .value = -1, .unit = "1" },
        EnvironmentSetting { .name = "c", .value = 1, .unit = "m/s" } };
    constexpr EnvironmentSetting pressure { .name = "pressure", .value = 123, .unit = "Pa" };
    for (const EnvironmentSetting& input : bad) {
        reject(registry, { pressure, input });
    }
    for (const EnvironmentSetting& input : bad) {
        reject(registry, { input });
    }
    reject(registry, { pressure, pressure });
    reject(registry, { { }, { }, { }, { }, { } });
    Simulation session;
    session.play(World { }, registry);
    EXPECT_DOUBLE_EQ(session.physics().gravityY.value, -2);
    EXPECT_DOUBLE_EQ(session.physics().pressure.value, 101325);
    recover(session, registry);
}

/// @brief Check interior events and consecutive boundaries.
/// @details Include a session beyond the precision of a double tick index.
TEST(PhysicalClockSubtick, Boundaries)
{
    constexpr double past   = .1;
    constexpr double beyond = 1.1;
    constexpr int frames    = 144;

    const PhysicalClock clock { .tick = 9007199254740993ULL };

    const PhysicalClock event = clock.physicalClockSubtick(.125);
    EXPECT_EQ(event.tick, clock.tick);
    EXPECT_DOUBLE_EQ(event.fraction, .125);
    EXPECT_THROW(event.physicalClockSubtick(past), std::invalid_argument);
    EXPECT_THROW(clock.physicalClockSubtick(-1), std::invalid_argument);
    EXPECT_THROW(clock.physicalClockSubtick(beyond), std::invalid_argument);
    EXPECT_THROW(clock.physicalClockSubtick(std::numeric_limits<double>::quiet_NaN()), std::invalid_argument);
    const PhysicalClock last { .tick = std::numeric_limits<std::uint64_t>::max() };
    EXPECT_THROW(last.physicalClockSubtick(1), std::overflow_error);
    EXPECT_EQ(event.physicalClockSubtick(1).tick, clock.tick + 1);
    EXPECT_DOUBLE_EQ(event.physicalClockSubtick(1).fraction, 0);
    Registry registry;
    std::uint64_t count = 0;
    registry.addSystem("clock", [&count](World&, const Step& step) {
        EXPECT_EQ(step.clock.tick, count);
        EXPECT_DOUBLE_EQ(step.clock.fraction, 0);
        EXPECT_DOUBLE_EQ(step.time, count * Step::seconds);
        ++count;
    });
    Simulation session;
    session.play(World { }, registry);
    for (int i = 0; i < frames; ++i) {
        session.advance(1. / frames, { });
    }
    session.pause(true);
    session.step({ });
    EXPECT_EQ(count, 61U);
}

/// @brief Read a legacy project without adding profile data.
/// @details Compare the file before and after Play and check the empty editor.
TEST(PhysicalProfileLegacyLoad, UnchangedFile)
{
    const std::filesystem::path file
        = std::filesystem::temp_directory_path() / ("orion-profile-" + std::to_string(getpid()) + ".world");
    saveProject(file, World { });
    std::ifstream before(file);
    std::ostringstream original;
    original << before.rdbuf();
    Registry registry;
    World world = loadProject(file, registry);
    Simulation session;
    session.play(world, registry);
    EXPECT_DOUBLE_EQ(session.physics().gravityY.value, -9.81);
    EXPECT_TRUE(world.entities().empty());
    session.stop();
    std::ifstream after(file);
    std::ostringstream current;
    current << after.rdbuf();
    EXPECT_EQ(original.str(), current.str());
    std::filesystem::remove(file);
}
}
