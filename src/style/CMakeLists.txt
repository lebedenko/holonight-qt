qt_add_plugin(holonight
    CLASS_NAME HoloniightStylePlugin
    PLUGIN_TYPE styles
)

add_library(holonight_style_impl STATIC
    holonightstyle.h
    holonightstyle.cpp
)
set_target_properties(holonight_style_impl PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(holonight PRIVATE
    holonightstyleplugin.h
    holonightstyleplugin.cpp
)

set_target_properties(holonight PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/qt6/plugins/styles"
)

target_link_libraries(holonight PRIVATE holonight_style_impl)
target_link_libraries(holonight_style_impl PUBLIC
    holonight_appearance_runtime
    holonight_appearance
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    Qt6::Widgets
)

holonight_runtime_path(holonight "${QT6_INSTALL_PLUGINS}/styles")

install(TARGETS holonight
    LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/styles
)
