find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS DBus)

qt_add_plugin(qholonight
    CLASS_NAME HoloniightThemePlugin
    PLUGIN_TYPE platformthemes
)

target_sources(qholonight PRIVATE
    portalfiledialog.h
    portalfiledialog.cpp
    holonighttheme.h
    holonighttheme.cpp
    holonightthemeplugin.h
    holonightthemeplugin.cpp
)

qt_add_resources(qholonight "platformtheme_pixmaps"
    PREFIX "/holonight/platformtheme/pixmaps"
    BASE "icons"
    FILES icons/application-x-executable.svg
)

set(gtk_cache_plugin_dir "${QT6_INSTALL_PLUGINS}/platformthemes")
cmake_path(ABSOLUTE_PATH gtk_cache_plugin_dir BASE_DIRECTORY "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH gtk_cache_relative_path "${gtk_cache_plugin_dir}" "${CMAKE_INSTALL_FULL_LIBDIR}")
set_property(TARGET qholonight APPEND PROPERTY INSTALL_RPATH "$ORIGIN/${gtk_cache_relative_path}")

set_target_properties(qholonight PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/qt6/plugins/platformthemes"
)

target_link_libraries(qholonight PRIVATE
    holonight_appearance
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    holonight_icons
    Qt6::Gui
    Qt6::DBus
    Qt6::GuiPrivate
)

install(TARGETS qholonight
    LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/platformthemes
)
