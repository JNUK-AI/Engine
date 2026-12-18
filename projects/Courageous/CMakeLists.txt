# The demonstration owns its content tests, independently of the extension linked into the hosts.
include(Library.cmake)
add_executable(courageous_tests CourageousTests.cpp)
target_compile_definitions(courageous_tests PRIVATE COURAGEOUS_WORLD="${CMAKE_CURRENT_SOURCE_DIR}/Courageous.world")
target_link_libraries(courageous_tests PRIVATE courageous GTest::gtest_main engine_options)
if(ENGINE_BUILD_HOSTS)
    target_sources(courageous_tests PRIVATE ShadowBenchmark.cpp "${PROJECT_SOURCE_DIR}/tests/FrameProbe.cpp")
    target_include_directories(courageous_tests PRIVATE "${PROJECT_SOURCE_DIR}/tests")
    target_link_libraries(courageous_tests PRIVATE engine_desktop OpenGL::GL)
endif()
gtest_discover_tests(courageous_tests DISCOVERY_MODE PRE_TEST PROPERTIES LABELS demo)

add_test(NAME Demo.SuiteIsolation COMMAND ${CMAKE_COMMAND}
    -DMODEL=${PROJECT_SOURCE_DIR}/model/Engine.sysml
    -DDEMO_TESTS=$<TARGET_FILE:courageous_tests>
    -P ${PROJECT_SOURCE_DIR}/cmake/Trace.cmake)
set_tests_properties(Demo.SuiteIsolation PROPERTIES LABELS demo)

foreach(mode IN ITEMS closed bow lifts)
    add_test(NAME Demo.Hangar_${mode} COMMAND courageous_tests --gtest_filter=DeckWalk.PortalConfiguration)
    set_tests_properties(Demo.Hangar_${mode} PROPERTIES LABELS demo ENVIRONMENT "COURAGEOUS_HANGAR=${mode}")
endforeach()
