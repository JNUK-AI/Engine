# Exercise the real default build, including source discovery and incremental rebuilds.
cmake_minimum_required(VERSION 3.25)
string(RANDOM LENGTH 12 suffix)
set(root "${CMAKE_CURRENT_BINARY_DIR}/checks ${suffix}")
set(source "${root}/projects/Sample")
file(MAKE_DIRECTORY "${source}")
file(WRITE "${root}/CMakeLists.txt" "cmake_minimum_required(VERSION 3.25)
project(Fixture NONE)
include(\"${CMAKE_CURRENT_LIST_DIR}/../cmake/SourceChecks.cmake\")
")
file(WRITE "${source}/Example.h" [=[
/**
 * @brief Store a sample.
 * @details Expose its value only to the implementation.
 */
class Sample {
    /// @brief Read a value.
    /// @details Return the input unchanged.
    /// @tparam T Stored value type.
    /// @param value Value to read.
    /// @return The supplied value.
    template<class T> T read(T value);
};
]=])
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${root}" -B "${root}/build" COMMAND_ERROR_IS_FATAL ANY)

function(check_build)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${root}/build"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(ARGC EQUAL 0)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Valid fixture rejected: ${output}${errors}")
        endif()
    elseif(result EQUAL 0 OR NOT "${output}${errors}" MATCHES "Example[.](h|cpp):[0-9]+")
        message(FATAL_ERROR "Expected build failure with file and line for ${ARGV}: ${output}${errors}")
    endif()
    foreach(expected IN LISTS ARGV)
        if(NOT "${output}${errors}" MATCHES "${expected}")
            message(FATAL_ERROR "Missing diagnostic for ${expected}: ${output}${errors}")
        endif()
    endforeach()
endfunction()

check_build()
if(CASE STREQUAL "docs")
    file(READ "${source}/Example.h" valid)
    foreach(tag IN ITEMS brief details tparam param return)
        string(REGEX REPLACE "[@]${tag} [^\n]+" "" broken "${valid}")
        file(WRITE "${source}/Example.h" "${broken}")
        check_build("@${tag}")
    endforeach()
    file(WRITE "${source}/Example.h" "${valid}\nusing Bare = int;\nint missing();\nstruct Hidden {};\n")
    check_build(Bare missing Hidden)
    file(WRITE "${source}/Example.h" [=[
/// @brief Test a local declaration.
/// @details Local types can be absent from Doxygen's XML.
void example()
{
    struct Local {};
    using Alias = int;
}
]=])
    check_build(Local Alias)
    string(REPLACE "@details Return" "\n    /// Return" broken "${valid}")
    file(WRITE "${source}/Example.h" "${broken}")
    check_build("@details")
    string(REPLACE "@param value" "@param wrong" broken "${valid}")
    file(WRITE "${source}/Example.h" "${broken}")
    check_build("@param value")
    file(WRITE "${source}/Example.h" "${valid}")
elseif(CASE STREQUAL "auto")
    file(WRITE "${source}/Example.cpp" [=[
#include <map>
#include <memory>
#include <tuple>
#include <vector>
/// @brief Exercise permitted initializers.
/// @details Check that string and comment contents do not count as declarations.
void example()
{
    // auto x = opaque();
    const char* text = R"cpp(auto x = opaque();)cpp";
    auto fn = [](int i) { return i; };
    auto* ptr = new std::vector<int>();
    auto item = std::get<int>(std::tuple<int>{1});
    auto box = std::make_unique<std::vector<int>>();
    std::multimap<int, int> values;
    auto [first, last] = values.equal_range(1);
    for (auto it = first; it != last; ++it) {}
    auto cursor = values.begin();
    auto copy = cursor;
    delete ptr;
}
]=])
    check_build()
    file(READ "${source}/Example.cpp" valid)
    foreach(bad IN ITEMS "const auto& value =\n    lookup()" "auto result = read()" "auto result = get<int>() + 1"
                         "auto x = 1" "for (auto& x : values) {}" "auto other = [](auto x) { return x; }"
                         "auto x = lookup(get<int>())" "auto x = new int[2] + offset()" "auto x = values.begin() == values.end()")
        string(REPLACE "delete ptr;" "${bad}; delete ptr;" broken "${valid}")
        file(WRITE "${source}/Example.cpp" "${broken}")
        check_build("auto")
    endforeach()
    file(WRITE "${source}/Example.cpp" "${valid}" [=[
/// @brief Check separate scopes.
/// @details The earlier cursor was an iterator in another function.
/// @param cursor An ordinary integer.
void unrelated(int cursor) {
    auto copy = cursor;
}
]=])
    check_build("ambiguous auto")
    file(WRITE "${source}/Example.cpp" "${valid}")
else()
    message(FATAL_ERROR "Unknown source check case")
endif()
check_build()
file(REMOVE_RECURSE "${root}")
