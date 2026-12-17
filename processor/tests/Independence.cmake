cmake_minimum_required(VERSION 3.25)
# P08. Check explicit target dependencies, leaving compiler runtime selection
# to the toolchain. This test runs independently of the optional model checker.
if(NOT "${processor_links}" STREQUAL "" OR NOT "${test_links}" STREQUAL "Engine::Processor")
    message(FATAL_ERROR "Unexpected library inputs, processor=${processor_links}, tests=${test_links}")
endif()
if(NOT "cxx_std_23" IN_LIST processor_features)
    message(FATAL_ERROR "Processor must publish its C++23 requirement")
endif()
