find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
find_program(DOXYGEN doxygen REQUIRED)

# Check repository sources even when their project or test target is disabled.
set(patterns "")
foreach(directory IN ITEMS include src editor player extensions examples tools projects tests)
    foreach(extension IN ITEMS h hh hpp hxx cpp cc cxx ipp inl)
        list(APPEND patterns "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/*.${extension}")
    endforeach()
endforeach()
file(GLOB_RECURSE orion_sources CONFIGURE_DEPENDS ${patterns})
list(FILTER orion_sources EXCLUDE REGEX "/tools/vanguard/")

# A manifest also invalidates the stamp on a deletion or an added file with an old timestamp.
set(manifest "${CMAKE_CURRENT_BINARY_DIR}/source-files.txt")
file(GENERATE OUTPUT "${manifest}" CONTENT "$<JOIN:${orion_sources},\n>\n")
set(checker "${CMAKE_CURRENT_LIST_DIR}/CheckSource.py")
set(stamp "${CMAKE_CURRENT_BINARY_DIR}/source-checked.stamp")
add_custom_command(OUTPUT "${stamp}"
    COMMAND "${Python3_EXECUTABLE}" "${checker}" "${DOXYGEN}" "${manifest}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
    DEPENDS "${checker}" "${CMAKE_CURRENT_LIST_DIR}/../Doxyfile" "${manifest}" ${orion_sources}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Checking Doxygen contracts and C++ type deduction"
    VERBATIM)
add_custom_target(check-source ALL DEPENDS "${stamp}")
