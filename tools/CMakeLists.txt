if(BUILD_SYNTAX_THEMES)
    find_package(KF6SyntaxHighlighting REQUIRED)
    add_subdirectory(theme-generator)
endif()

add_executable(generate_holonight_colors generate_holonight_colors.cpp)

target_link_libraries(generate_holonight_colors PRIVATE holonight_palette)

set_target_properties(generate_holonight_colors PROPERTIES
    CXX_STANDARD 23
)

if(BUILD_TESTS)
    foreach(scheme IN LISTS HOLONIGHT_SCHEMES)
        string(REPLACE "-" "_" name "${scheme}")
        add_test(NAME generated_${name}_colors_current
            COMMAND generate_holonight_colors --scheme ${scheme} --check ${CMAKE_SOURCE_DIR}/data/${scheme}.colors)
    endforeach()
endif()
