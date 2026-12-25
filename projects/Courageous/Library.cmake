# Share the compiled ship between the dedicated hosts and walkthrough tests.
include_guard(GLOBAL)
add_library(courageous STATIC)
foreach(unit IN ITEMS Courageous Aircraft Aircrew RunUp Sortie Decks DecksHangar Exterior Finishes Geometry Handling
        Hangar Illumination Layout Machinery Portals Portholes Sailor)
    target_sources(courageous PRIVATE "${CMAKE_CURRENT_LIST_DIR}/${unit}.cpp")
endforeach()
target_link_libraries(courageous PUBLIC Orion::Core PRIVATE orion_options)
