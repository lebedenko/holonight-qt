find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS DBus QuickControls2Private)

qt_add_plugin(qholonight
    CLASS_NAME HoloniightThemePlugin
    PLUGIN_TYPE platformthemes
)

add_library(holonight_platformtheme_impl STATIC
    portalfiledialog.h
    portalfiledialog.cpp
    holonighttheme.h
    holonighttheme.cpp
)
set_target_properties(holonight_platformtheme_impl PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(qholonight PRIVATE
    holonightthemeplugin.h
    holonightthemeplugin.cpp
)

qt_add_resources(qholonight "platformtheme_pixmaps"
    PREFIX "/holonight/platformtheme/pixmaps"
    BASE "icons"
    FILES icons/application-x-executable.svg
)

set(platformtheme_dir "${QT6_INSTALL_PLUGINS}/platformthemes")
cmake_path(ABSOLUTE_PATH platformtheme_dir BASE_DIRECTORY "${CMAKE_INSTALL_PREFIX}")
set(qml_install_dir "${QT6_INSTALL_QML}")
cmake_path(ABSOLUTE_PATH qml_install_dir BASE_DIRECTORY "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH platformtheme_qml_relative_path "${platformtheme_dir}" "${qml_install_dir}")
target_compile_definitions(qholonight PRIVATE
    HOLONIGHT_PLATFORMTHEME_QML_PATH="${platformtheme_qml_relative_path}"
)
holonight_runtime_path(qholonight "${platformtheme_dir}")

set_target_properties(qholonight PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/qt6/plugins/platformthemes"
)

target_link_libraries(qholonight PRIVATE holonight_platformtheme_impl Qt6::Qml Qt6::QuickControls2Private ${CMAKE_DL_LIBS})
target_link_libraries(holonight_platformtheme_impl PUBLIC
    holonight_appearance_runtime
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
