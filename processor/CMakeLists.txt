cmake_minimum_required(VERSION 3.25)
project(Processor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
add_library(processor STATIC
    src/AacDecoder.cpp
    src/AacEncoder.cpp
    src/AacHuffman.cpp
    src/AacTransform.cpp
    src/Avc.cpp
    src/Filters.cpp
    src/Processing.cpp
    src/QuickTimeReader.cpp
    src/QuickTimeWriter.cpp
)
add_library(Engine::Processor ALIAS processor)
target_compile_features(processor PUBLIC cxx_std_23)
target_include_directories(processor PUBLIC include)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(processor PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()

option(PROCESSOR_BUILD_EXAMPLE "Build the QuickTime file processing example" OFF)
if(PROCESSOR_BUILD_EXAMPLE)
    add_executable(process_movie examples/ProcessMovie.cpp)
    target_link_libraries(process_movie PRIVATE Engine::Processor)
endif()

if(PROJECT_IS_TOP_LEVEL)
    include(CTest)
endif()
if(BUILD_TESTING)
    add_executable(processor_tests
        tests/Main.cpp
        tests/Aac.cpp
        tests/Avc.cpp
        tests/Filters.cpp
        tests/Movie.cpp
        tests/Processing.cpp
        tests/QuickTime.cpp
    )
    target_link_libraries(processor_tests PRIVATE Engine::Processor)
    foreach(suite Filtering Input Bounds Pictures Sound Lifecycle OutputMovie Processing)
        add_test(NAME Processor.${suite} COMMAND processor_tests ${suite})
    endforeach()
    add_test(NAME Processor.Independence COMMAND "${CMAKE_COMMAND}"
        "-Dprocessor_links=$<TARGET_PROPERTY:processor,LINK_LIBRARIES>"
        "-Dprocessor_features=$<TARGET_PROPERTY:processor,INTERFACE_COMPILE_FEATURES>"
        "-Dtest_links=$<TARGET_PROPERTY:processor_tests,LINK_LIBRARIES>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/Independence.cmake")
    find_program(PROCESSOR_SYSML sysml HINTS "${CMAKE_CURRENT_SOURCE_DIR}/../build/model-tools/bin")
    if(PROCESSOR_SYSML)
        add_test(NAME Processor.Model COMMAND "${PROCESSOR_SYSML}" validate
            --profile sysml-2.0-requirements-structure-v1 "${CMAKE_CURRENT_SOURCE_DIR}/model")
    endif()
endif()
