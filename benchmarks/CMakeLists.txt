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
