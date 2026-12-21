find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS DBus QuickControls2Private)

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
set(qml_install_dir "${QT6_INSTALL_QML}")
cmake_path(ABSOLUTE_PATH qml_install_dir BASE_DIRECTORY "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH platformtheme_qml_relative_path "${gtk_cache_plugin_dir}" "${qml_install_dir}")
target_compile_definitions(qholonight PRIVATE
    HOLONIGHT_PLATFORMTHEME_QML_PATH="${platformtheme_qml_relative_path}"
)
file(RELATIVE_PATH gtk_cache_relative_path "${gtk_cache_plugin_dir}" "${CMAKE_INSTALL_FULL_LIBDIR}")
set_property(TARGET qholonight APPEND PROPERTY INSTALL_RPATH "$ORIGIN/${gtk_cache_relative_path}")

set_target_properties(qholonight PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/qt6/plugins/platformthemes"
)

target_link_libraries(qholonight PRIVATE
    holonight_appearance_runtime
    holonight_appearance
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    holonight_icons
    Qt6::Gui
    Qt6::DBus
    Qt6::Qml
    Qt6::QuickControls2Private
    ${CMAKE_DL_LIBS}
    Qt6::GuiPrivate
)

install(TARGETS qholonight
    LIBRARY DESTINATION ${QT6_INSTALL_PLUGINS}/platformthemes
)
