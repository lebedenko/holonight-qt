# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

if(NOT BUILD_TESTS)
  message(FATAL_ERROR "The profiling probes require BUILD_TESTS for Qt Test and the icon fixture")
endif()

option(PROFILE_QML_DEBUG "Allow attaching the QML profiler to Quick probes" OFF)
foreach(kind gui widgets quick hybrid)
  add_executable(profile_${kind} ../tests/startup_probe.cpp)
  target_link_libraries(profile_${kind} PRIVATE Qt6::Gui)
  target_compile_definitions(profile_${kind} PRIVATE HOLONIGHT_PROFILE)
  if(kind MATCHES "widgets|hybrid")
    target_link_libraries(profile_${kind} PRIVATE Qt6::Widgets)
  endif()
  if(kind MATCHES "quick|hybrid")
    target_sources(profile_${kind} PRIVATE scene.cpp creation.cpp)
    target_link_libraries(profile_${kind} PRIVATE Qt6::Quick Qt6::QuickPrivate Qt6::QuickControls2 Qt6::Test)
    if(PROFILE_QML_DEBUG)
      target_compile_definitions(profile_${kind} PRIVATE QT_QML_DEBUG)
    endif()
  endif()
endforeach()
add_dependencies(profile_gui holonight_icon_lookup_probe)

find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS QuickPrivate QuickControls2Private)
set(theme_source "${CMAKE_CURRENT_SOURCE_DIR}/../src/platformtheme")
foreach(variant core linked engine enginefree matched)
  set(plugin profile_theme_${variant})
  qt_add_plugin(${plugin} CLASS_NAME HoloniightThemePlugin PLUGIN_TYPE platformthemes)
  if(variant MATCHES "^(enginefree|matched)$")
    target_sources(${plugin} PRIVATE enginefree_plugin.cpp)
    target_compile_definitions(${plugin} PRIVATE HOLONIGHT_PLATFORMTHEME_QML_PATH="../../qml")
  else()
    target_sources(${plugin} PRIVATE platform_plugin.cpp)
  endif()
  target_sources(${plugin} PRIVATE "${theme_source}/holonightthemeplugin.h")
  target_include_directories(${plugin} PRIVATE "${theme_source}")
  qt_add_resources(${plugin} "platformtheme_pixmaps"
      PREFIX "/holonight/platformtheme/pixmaps"
      BASE "${theme_source}/icons"
      FILES "${theme_source}/icons/application-x-executable.svg"
  )
  set_target_properties(${plugin} PROPERTIES
      OUTPUT_NAME qholonight
      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${variant}/lib/qt6/plugins/platformthemes"
  )
  target_link_libraries(${plugin} PRIVATE holonight_platformtheme_impl)
  if(NOT variant STREQUAL "core")
    # Keep unused Quick dependencies in DT_NEEDED even without style selection.
    target_link_options(${plugin} PRIVATE LINKER:--no-as-needed)
    target_link_libraries(${plugin} PRIVATE Qt6::Qml Qt6::QuickControls2Private ${CMAKE_DL_LIBS})
  endif()
  if(variant STREQUAL "matched")
    set_target_properties(${plugin} PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "$<TARGET_PROPERTY:qholonight,INSTALL_RPATH>")
  endif()
  if(variant STREQUAL "engine")
    target_compile_definitions(${plugin} PRIVATE PROFILE_IMPORT_PATHS)
  endif()
endforeach()

# The driver stages these beside the production plugin in a separate search root.
qt_add_plugin(profile_theme_split CLASS_NAME HoloniightThemePlugin PLUGIN_TYPE platformthemes)
target_sources(profile_theme_split PRIVATE split_plugin.cpp "${theme_source}/holonightthemeplugin.h")
target_include_directories(profile_theme_split PRIVATE "${theme_source}")
target_link_libraries(profile_theme_split PRIVATE holonight_platformtheme_impl ${CMAKE_DL_LIBS})
qt_add_resources(profile_theme_split "split_pixmaps"
    PREFIX "/holonight/platformtheme/pixmaps"
    BASE "${theme_source}/icons"
    FILES "${theme_source}/icons/application-x-executable.svg"
)
set_target_properties(profile_theme_split PROPERTIES OUTPUT_NAME qholonight
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/split/platformthemes")
qt_add_binary_resources(split_config split.qrc DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/split/platformthemes/style.rcc")
add_dependencies(profile_theme_split split_config)

add_library(split_scene SHARED split_scene.cpp)
target_link_libraries(split_scene PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::QmlPrivate)
foreach(kind gui widgets quick hybrid late)
  add_executable(split_${kind} split_main.cpp)
  target_link_libraries(split_${kind} PRIVATE Qt6::Gui)
  if(kind MATCHES "widgets|hybrid")
    target_link_libraries(split_${kind} PRIVATE Qt6::Widgets)
  endif()
  if(kind MATCHES "quick|hybrid")
    target_link_libraries(split_${kind} PRIVATE split_scene)
    target_compile_definitions(split_${kind} PRIVATE PROFILE_IMMEDIATE)
  elseif(kind STREQUAL "late")
    target_compile_definitions(split_${kind} PRIVATE PROFILE_LATE)
  endif()
endforeach()

find_package(Qt6 REQUIRED COMPONENTS WaylandClient)
find_package(Qt6WaylandScannerTools REQUIRED)
find_package(WaylandScanner REQUIRED)
find_package(Wayland REQUIRED COMPONENTS Client)
find_package(PkgConfig REQUIRED)
pkg_get_variable(protocols wayland-protocols pkgdatadir)
add_library(profile_presentation STATIC)
set_target_properties(profile_presentation PROPERTIES POSITION_INDEPENDENT_CODE ON)
qt6_generate_wayland_protocol_client_sources(profile_presentation PRIVATE_CODE
    FILES "${protocols}/stable/presentation-time/presentation-time.xml")
target_include_directories(profile_presentation SYSTEM PUBLIC "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(profile_presentation PUBLIC Wayland::Client Qt6::WaylandClient)

# Only the desktop driver adds this directory to QT_PLUGIN_PATH.
foreach(kind widgets quick)
  add_library(desktop_${kind} MODULE desktop.cpp)
  set_target_properties(desktop_${kind} PROPERTIES AUTOMOC ON
      LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/desktop/generic")
  target_link_libraries(desktop_${kind} PRIVATE Qt6::GuiPrivate Qt6::Test profile_presentation)
  if(kind STREQUAL "widgets")
    target_link_libraries(desktop_widgets PRIVATE Qt6::Widgets)
    target_compile_definitions(desktop_widgets PRIVATE DESKTOP_WIDGETS)
  else()
    target_link_libraries(desktop_quick PRIVATE Qt6::Quick Qt6::QuickPrivate Qt6::QuickControls2 Qt6::OpenGL)
  endif()
endforeach()

# Load a generated copy of the demo for geometry and lifecycle experiments.
qt_add_executable(scrolling_fixture scrolling_fixture.cpp)
target_link_libraries(scrolling_fixture PRIVATE Qt6::Quick Qt6::QuickControls2)

add_executable(idle_fixture idle_fixture.cpp)
target_link_libraries(idle_fixture PRIVATE Qt6::Quick)
if(PROFILE_QML_DEBUG)
  target_compile_definitions(idle_fixture PRIVATE QT_QML_DEBUG)
endif()
add_library(idle_observer MODULE idle_observer.cpp)
set_target_properties(idle_observer PROPERTIES AUTOMOC ON
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/idle/generic")
target_link_libraries(idle_observer PRIVATE Qt6::Quick)

add_executable(idle_seat idle_seat.cpp)
qt6_generate_wayland_protocol_client_sources(idle_seat PRIVATE_CODE
    FILES "${protocols}/staging/ext-idle-notify/ext-idle-notify-v1.xml")
target_include_directories(idle_seat SYSTEM PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(idle_seat PRIVATE Wayland::Client Qt6::WaylandClient)

add_executable(lifecycle_fixture lifecycle_fixture.cpp)
target_link_libraries(lifecycle_fixture PRIVATE Qt6::Widgets Qt6::Quick Qt6::Test holonight_appearance)
