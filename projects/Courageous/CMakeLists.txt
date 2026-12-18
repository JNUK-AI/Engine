# The demonstration owns its content tests, independently of the extension linked into the hosts.
add_executable(courageous_tests CourageousTests.cpp Courageous.cpp)
target_compile_definitions(courageous_tests PRIVATE COURAGEOUS_WORLD="${CMAKE_CURRENT_SOURCE_DIR}/Courageous.world")
target_link_libraries(courageous_tests PRIVATE Engine::Core GTest::gtest_main engine_options)
gtest_discover_tests(courageous_tests DISCOVERY_MODE PRE_TEST PROPERTIES LABELS demo)

add_test(NAME Demo.SuiteIsolation COMMAND ${CMAKE_COMMAND}
    -DMODEL=${PROJECT_SOURCE_DIR}/model/Engine.sysml
    -DDEMO_TESTS=$<TARGET_FILE:courageous_tests>
    -P ${PROJECT_SOURCE_DIR}/cmake/Trace.cmake)
set_tests_properties(Demo.SuiteIsolation PROPERTIES LABELS demo)
