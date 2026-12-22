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
    target_sources(profile_${kind} PRIVATE scene.cpp)
    target_link_libraries(profile_${kind} PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Test)
    if(PROFILE_QML_DEBUG)
      target_compile_definitions(profile_${kind} PRIVATE QT_QML_DEBUG)
    endif()
  endif()
endforeach()
add_dependencies(profile_gui holonight_icon_lookup_probe)

find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS QuickControls2Private)
set(theme_source "${CMAKE_CURRENT_SOURCE_DIR}/../src/platformtheme")
foreach(variant core linked engine)
  set(plugin profile_theme_${variant})
  qt_add_plugin(${plugin} CLASS_NAME HoloniightThemePlugin PLUGIN_TYPE platformthemes)
  target_sources(${plugin} PRIVATE platform_plugin.cpp "${theme_source}/holonightthemeplugin.h")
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
  if(variant STREQUAL "engine")
    target_compile_definitions(${plugin} PRIVATE PROFILE_IMPORT_PATHS)
  endif()
endforeach()
