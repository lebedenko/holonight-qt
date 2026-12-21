set_source_files_properties(
    ${CMAKE_SOURCE_DIR}/src/style/holonightstyle.cpp
    ${CMAKE_SOURCE_DIR}/src/platformtheme/holonighttheme.cpp
    PROPERTIES SKIP_AUTOMOC OFF
)

set(HOLONIGHT_TEST_ENV
    "QT_QPA_PLATFORM=offscreen"
    "QT_QPA_PLATFORMTHEME="
    "QT_STYLE_OVERRIDE="
    "HOLONIGHT_APPEARANCE_FILE=/tmp/holonight-tests-missing-appearance.toml"
)

# Opt-in probe for scripts/measure-icon-lookups.py.
add_executable(holonight_icon_lookup_probe EXCLUDE_FROM_ALL icon_lookup_probe.cpp)
target_link_libraries(holonight_icon_lookup_probe PRIVATE holonight_icons)

add_executable(holonight_tests
    main.cpp
    test_resolved_appearance.cpp
    test_palette_tokens.cpp
    test_metric_tokens.cpp
    test_palette_qpalette.cpp
    test_palette_contrast.cpp
    test_shape_resolver.cpp
    test_icon_renderer.cpp
    # Style smoke test: compile holonightstyle.cpp directly into the test binary
    ${CMAKE_SOURCE_DIR}/src/style/holonightstyle.cpp
    test_style_smoke.cpp
    # Platform theme smoke test: compile holonighttheme.cpp directly
    ${CMAKE_SOURCE_DIR}/src/platformtheme/holonighttheme.cpp
    ${CMAKE_SOURCE_DIR}/src/platformtheme/portalfiledialog.cpp
    test_platformtheme_smoke.cpp
    test_platformtheme_fonts.cpp
    test_platformtheme_icons.cpp
)

set_target_properties(holonight_tests PROPERTIES AUTOMOC ON)

target_include_directories(holonight_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/style
    ${CMAKE_SOURCE_DIR}/src/platformtheme
)

target_link_libraries(holonight_tests PRIVATE
    holonight_appearance_runtime
    holonight_theme
    holonight_appearance
    holonight_theme_catalog
    holonight_quick_icons
    holonight_gtk_icon_cache
    holonight_palette
    holonight_metrics
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::DBus
    Qt6::Test
    Qt6::Widgets
    GTest::gtest
    HoloNight::Config
)

target_compile_definitions(holonight_tests PRIVATE HOLONIGHT_ICON_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/icons")

add_test(NAME holonight_tests COMMAND holonight_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

set_property(TEST holonight_tests PROPERTY
    ENVIRONMENT "${HOLONIGHT_TEST_ENV}"
)

# ── Style drawPrimitive tests ─────────────────────────────────────────────────

# Platform themes are created while QGuiApplication is still installing its event dispatcher.
# Keep this in a separate process so fatal Qt warnings report bootstrap regressions cleanly.
add_executable(holonight_platformtheme_bootstrap_test
    test_platformtheme_bootstrap.cpp
)

target_link_libraries(holonight_platformtheme_bootstrap_test PRIVATE
    Qt6::Gui
)

add_dependencies(holonight_platformtheme_bootstrap_test qholonight)

add_test(NAME holonight_platformtheme_bootstrap_test
    COMMAND holonight_platformtheme_bootstrap_test
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

set_property(TEST holonight_platformtheme_bootstrap_test PROPERTY
    ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen"
        "QT_QPA_PLATFORMTHEME=holonight"
        "QT_PLUGIN_PATH=${CMAKE_BINARY_DIR}/lib/qt6/plugins"
        "QT_FATAL_WARNINGS=1"
        "HOLONIGHT_APPEARANCE_FILE=/tmp/holonight-tests-missing-appearance.toml"
)

add_executable(holonight_style_primitive_tests
    main.cpp
    ${CMAKE_SOURCE_DIR}/src/style/holonightstyle.cpp
    test_style_drawprimitive.cpp
)

set_target_properties(holonight_style_primitive_tests PROPERTIES AUTOMOC ON)

target_include_directories(holonight_style_primitive_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/style
)

target_link_libraries(holonight_style_primitive_tests PRIVATE
    holonight_appearance_runtime
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    Qt6::Gui
    Qt6::Widgets
    GTest::gtest
)

add_test(NAME holonight_style_primitive_tests COMMAND holonight_style_primitive_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

set_property(TEST holonight_style_primitive_tests PROPERTY
    ENVIRONMENT "${HOLONIGHT_TEST_ENV}"
)

# ── Style drawComplexControl tests ────────────────────────────────────────────

add_executable(holonight_style_complex_tests
    main.cpp
    ${CMAKE_SOURCE_DIR}/src/style/holonightstyle.cpp
    test_style_drawcomplexcontrol.cpp
)

set_target_properties(holonight_style_complex_tests PROPERTIES AUTOMOC ON)

target_include_directories(holonight_style_complex_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/style
)

target_link_libraries(holonight_style_complex_tests PRIVATE
    holonight_appearance_runtime
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    Qt6::Gui
    Qt6::Widgets
    GTest::gtest
)

add_test(NAME holonight_style_complex_tests COMMAND holonight_style_complex_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

set_property(TEST holonight_style_complex_tests PROPERTY
    ENVIRONMENT "${HOLONIGHT_TEST_ENV}"
)

# ── Theme resolver tests ──────────────────────────────────────────────────────

add_executable(holonight_theme_resolver_tests
    main.cpp
    test_semantic_appearance.cpp
    test_theme_resolver.cpp
)

set_target_properties(holonight_theme_resolver_tests PROPERTIES AUTOMOC ON)

target_include_directories(holonight_theme_resolver_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/src/theme
)

target_link_libraries(holonight_theme_resolver_tests PRIVATE
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    Qt6::Gui
    Qt6::Widgets
    GTest::gtest
)

add_test(NAME holonight_theme_resolver_tests COMMAND holonight_theme_resolver_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

set_property(TEST holonight_theme_resolver_tests PROPERTY
    ENVIRONMENT "${HOLONIGHT_TEST_ENV}"
)

# ── QML smoke tests ───────────────────────────────────────────────────────────

add_executable(holonight_qml_smoke_tests
    main.cpp
    test_qml_smoke.cpp
    test_qml_avatar.cpp
    test_example_coverage.cpp
)

set_target_properties(holonight_qml_smoke_tests PROPERTIES AUTOMOC ON)

string(JOIN "," example_composite_types ${HOLONIGHT_CONTROLS_PUBLIC_TYPES})
target_compile_definitions(holonight_qml_smoke_tests PRIVATE
    HOLONIGHT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    HOLONIGHT_COMPOSITE_TYPES="${example_composite_types}"
    HOLONIGHT_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}/qml"
)

target_include_directories(holonight_qml_smoke_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/qml
    ${CMAKE_SOURCE_DIR}/src/theme
)

target_link_libraries(holonight_qml_smoke_tests PRIVATE
    holonight_theme
    holonight_theme_catalog
    holonight_palette
    holonight_metrics
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Test
    Qt6::Widgets
    GTest::gtest
    HoloNight::Config
)

add_dependencies(holonight_qml_smoke_tests
    holonight_qml
    holonight_core_qml
    holonight_controls_qml
)

find_package(Qt6 6.11 REQUIRED COMPONENTS OpenGL)
add_executable(holonight_separator_rendering_tests main.cpp test_separator_rendering.cpp)
target_compile_definitions(holonight_separator_rendering_tests PRIVATE
    HOLONIGHT_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}/qml")
target_link_libraries(holonight_separator_rendering_tests PRIVATE
    Qt6::Qml Qt6::Quick Qt6::OpenGL Qt6::Widgets Qt6::Test GTest::gtest)
add_dependencies(holonight_separator_rendering_tests holonight_controls_qml)
option(HOLONIGHT_ACCELERATED_SEPARATOR_TESTS "Run GPU separator acceptance (requires OpenGL)" OFF)
foreach(ratio IN ITEMS 1.0 1.25 1.5 1.5625 1.75 2.0)
  add_test(NAME holonight_separator_rendering_dpr_${ratio} COMMAND holonight_separator_rendering_tests)
  set_property(TEST holonight_separator_rendering_dpr_${ratio} PROPERTY ENVIRONMENT
      "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=${ratio}")
  if(HOLONIGHT_ACCELERATED_SEPARATOR_TESTS)
    add_test(NAME holonight_separator_opengl_dpr_${ratio} COMMAND holonight_separator_rendering_tests)
    set_property(TEST holonight_separator_opengl_dpr_${ratio} PROPERTY ENVIRONMENT
        "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=rhi;QSG_RHI_BACKEND=opengl;HN_SEPARATOR_BACKEND=opengl;QT_SCALE_FACTOR=${ratio}")
    set_property(TEST holonight_separator_opengl_dpr_${ratio} PROPERTY LABELS "accelerated")
  endif()
endforeach()

add_test(NAME holonight_qml_smoke_tests COMMAND holonight_qml_smoke_tests
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
set_tests_properties(holonight_qml_smoke_tests PROPERTIES TIMEOUT 60)

set_property(TEST holonight_qml_smoke_tests PROPERTY
    ENVIRONMENT "${HOLONIGHT_TEST_ENV};QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/qml"
)

if(BUILD_WAYLAND)
  add_executable(holonight_wayland_coordinate_tests test_wayland_coordinates.cpp)
  target_link_libraries(holonight_wayland_coordinate_tests PRIVATE
      HolonightQt::Wayland Qt6::Test GTest::gtest)
  target_include_directories(holonight_wayland_coordinate_tests PRIVATE ${CMAKE_SOURCE_DIR}/wayland)
  target_include_directories(holonight_wayland_coordinate_tests SYSTEM PRIVATE
      $<TARGET_PROPERTY:Qt6::GuiPrivate,INTERFACE_INCLUDE_DIRECTORIES>)
  # Explicit opt-in real-compositor runner; never connects to the user's session.
  # python3 tests/run_wayland_coordinates.py build/tests/holonight_wayland_coordinate_tests LOG_DIR
  add_executable(holonight_wayland_tests
      main.cpp
      test_wayland_surface_host.cpp
  )
  target_link_libraries(holonight_wayland_tests PRIVATE
      HolonightQt::Wayland
      Qt6::Gui
      Qt6::Test
      Qt6::Widgets
      GTest::gtest
  )
  target_include_directories(holonight_wayland_tests PRIVATE ${CMAKE_SOURCE_DIR}/wayland)
  add_test(NAME holonight_wayland_tests COMMAND holonight_wayland_tests)
  set_property(TEST holonight_wayland_tests PROPERTY ENVIRONMENT "${HOLONIGHT_TEST_ENV}")
endif()

# Copied Qt QML plugins retain relative RPATHs; provide the configured Qt libraries
# explicitly when the isolated runner clears ambient loader paths.
get_target_property(HOLONIGHT_QT_CORE_LIBRARY Qt6::Core IMPORTED_LOCATION_RELEASE)
if(NOT HOLONIGHT_QT_CORE_LIBRARY)
  get_target_property(HOLONIGHT_QT_CORE_LIBRARY Qt6::Core IMPORTED_LOCATION)
endif()
get_filename_component(HOLONIGHT_QT_RUNTIME_DIR "${HOLONIGHT_QT_CORE_LIBRARY}" DIRECTORY)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(HOLONIGHT_PATCHELF_EXECUTABLE NAMES patchelf REQUIRED)

include(ResolveQtTestTools.cmake)

get_property(HOLONIGHT_CONTROLS_PUBLIC_TYPES GLOBAL PROPERTY HOLONIGHT_CONTROLS_PUBLIC_TYPES)
if(NOT HOLONIGHT_CONTROLS_PUBLIC_TYPES)
  message(FATAL_ERROR "The public Holonight.Controls type inventory is empty")
endif()

if(IS_ABSOLUTE "${QT6_INSTALL_QML}")
  set(HOLONIGHT_SYSTEM_QT_QML_DIR "${QT6_INSTALL_QML}")
else()
  set(HOLONIGHT_SYSTEM_QT_QML_DIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_QML}")
endif()

set(HOLONIGHT_BUILD_SYNTAX_THEMES OFF)
if(TARGET generate-syntax-themes)
  set(HOLONIGHT_BUILD_SYNTAX_THEMES ON)
endif()

configure_file(
    test_package_install.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/test_package_install.cmake
    @ONLY
)
configure_file(
    test_qml_import_policy.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/test_qml_import_policy.cmake
    @ONLY
)

add_test(
    NAME holonight_package_install_test
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/test_package_install.cmake
)
add_test(
    NAME holonight_qml_import_policy_test
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/test_qml_import_policy.cmake
)
add_test(
    NAME holonight_qml_source_policy_test
    COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check-qml-import-policy.sh ${CMAKE_SOURCE_DIR}/qml
)

foreach(scope IN ITEMS demo examples/controls-gallery)
  string(REPLACE "/" "_" name "${scope}")
  add_test(NAME holonight_qml_policy_${name}
      COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/check-qml-import-policy.sh ${CMAKE_SOURCE_DIR}/${scope})
endforeach()

find_package(Qt6 ${Qt6_VERSION} EXACT REQUIRED COMPONENTS QuickPrivate QuickTemplates2Private)

# Each process initializes the selected style and appearance before loading QML.
add_executable(holonight_quick_palette_tests quick_palette_main.cpp test_quick_palette.cpp)
target_compile_definitions(holonight_quick_palette_tests PRIVATE
    HOLONIGHT_QML_IMPORT_PATH="${CMAKE_BINARY_DIR}/qml")
target_link_libraries(holonight_quick_palette_tests PRIVATE
    holonight_theme holonight_theme_catalog holonight_palette
    Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::QuickTemplates2Private Qt6::QuickControls2 Qt6::Widgets Qt6::Test GTest::gtest HoloNight::Config)
add_dependencies(holonight_quick_palette_tests holonight_qml holonight_controls_qml)
foreach(scheme IN ITEMS dark light mocha latte storm day ember sol cyber-d cyber-l dracula alucard frost snow canopy glade)
  add_test(NAME holonight_quick_palette_${scheme} COMMAND holonight_quick_palette_tests)
  set_property(TEST holonight_quick_palette_${scheme} PROPERTY ENVIRONMENT
      "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Holonight;UQC_SCHEME=holonight-${scheme}")
endforeach()
add_test(NAME holonight_quick_palette_hybrid COMMAND holonight_quick_palette_tests)
set_property(TEST holonight_quick_palette_hybrid PROPERTY ENVIRONMENT
    "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Holonight;UQC_HYBRID=1;QT_PLUGIN_PATH=${CMAKE_BINARY_DIR}/lib/qt6/plugins")

add_executable(holonight_quick_style_selection quick_style_selection.cpp)
target_link_libraries(holonight_quick_style_selection PRIVATE
    holonight_theme holonight_theme_catalog holonight_palette
    Qt6::Qml Qt6::QmlPrivate Qt6::Quick Qt6::QuickControls2 HoloNight::Config)
add_dependencies(holonight_quick_style_selection holonight_qml holonight_controls_qml)

include(QuickPaletteInfrastructure.cmake)

include(RuntimeComposites.cmake)

if(BUILD_DEMO OR BUILD_CONTROLS_GALLERY)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(HOLONIGHT_EXAMPLE_TARGETS)
  if(BUILD_DEMO)
    list(APPEND HOLONIGHT_EXAMPLE_TARGETS holonight_demo)
  endif()
  if(BUILD_CONTROLS_GALLERY)
    list(APPEND HOLONIGHT_EXAMPLE_TARGETS holonight_controls_gallery)
  endif()
  foreach(example IN LISTS HOLONIGHT_EXAMPLE_TARGETS)
    foreach(mode IN ITEMS default environment command-line configuration)
      add_test(NAME ${example}_startup_${mode}
          COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_example_startup.py
              $<TARGET_FILE:${example}> ${CMAKE_BINARY_DIR}/qml ${mode})
    endforeach()
  endforeach()
endif()

# Deliberately links only Qt: no provider libraries/resources may pre-register modules.
add_executable(holonight_isolated_style_probe isolated_style_probe.cpp)
target_link_libraries(holonight_isolated_style_probe PRIVATE
    Qt6::Gui Qt6::Qml Qt6::QmlPrivate Qt6::QuickControls2)
qt_add_resources(holonight_isolated_style_probe isolated_controls_config
    PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/demo" FILES "${CMAKE_SOURCE_DIR}/demo/qtquickcontrols2.conf")

foreach(ratio IN ITEMS 1.0 1.25)
  add_test(NAME holonight_quick_rendering_dpr_${ratio} COMMAND holonight_quick_palette_tests
      "--gtest_filter=QuickPalette.OffscreenRendering*:QuickPalette.NewButtonStatesRender*")
  set_property(TEST holonight_quick_rendering_dpr_${ratio} PROPERTY ENVIRONMENT
      "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Holonight;QT_SCALE_FACTOR=${ratio}")
endforeach()

add_executable(holonight_fake_file_portal fake_file_portal.cpp)
target_link_libraries(holonight_fake_file_portal PRIVATE Qt6::Core Qt6::DBus)
add_executable(holonight_portal_tests main.cpp test_portal_file_dialog.cpp
    ${CMAKE_SOURCE_DIR}/src/platformtheme/portalfiledialog.cpp)
target_include_directories(holonight_portal_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/platformtheme)
target_link_libraries(holonight_portal_tests PRIVATE Qt6::GuiPrivate Qt6::DBus Qt6::Widgets Qt6::Test GTest::gtest)
target_compile_definitions(holonight_portal_tests PRIVATE PORTAL_FAKE="$<TARGET_FILE:holonight_fake_file_portal>")
add_dependencies(holonight_portal_tests holonight_fake_file_portal)
add_test(NAME holonight_portal_tests COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/run_portal_tests.py $<TARGET_FILE:holonight_portal_tests>)
set_tests_properties(holonight_portal_tests PROPERTIES TIMEOUT 70)

add_executable(holonight_portal_consumer_probe portal_consumer_probe.cpp)
target_link_libraries(holonight_portal_consumer_probe PRIVATE
    Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Test)
add_dependencies(holonight_portal_consumer_probe qholonight holonight_fake_file_portal)
foreach(mode IN ITEMS widgets file folder)
  add_test(NAME holonight_portal_consumer_${mode} COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/run_portal_tests.py $<TARGET_FILE:holonight_portal_consumer_probe>
      $<TARGET_FILE:holonight_fake_file_portal> ${CMAKE_BINARY_DIR}/lib/qt6/plugins ${mode})
endforeach()

foreach(style IN ITEMS Holonight Fusion)
  foreach(scale IN ITEMS 1 1.25)
    add_test(NAME holonight_example_coverage_${style}_${scale}
        COMMAND holonight_qml_smoke_tests "--gtest_filter=ExampleCoverage.*")
    set_property(TEST holonight_example_coverage_${style}_${scale} PROPERTY ENVIRONMENT
        "${HOLONIGHT_TEST_ENV};QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=${style};QT_SCALE_FACTOR=${scale}")
  endforeach()
endforeach()

# Qt-only consumer: all provider state must come from the actual loaded plugins.
add_executable(holonight_platform_palette_consumer platform_palette_consumer.cpp)
target_link_libraries(holonight_platform_palette_consumer PRIVATE
    Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Test)
add_dependencies(holonight_platform_palette_consumer qholonight holonight holonight_qml)
foreach(mode IN ITEMS gui fusion holonight quick override)
  add_test(NAME holonight_platform_palette_${mode}
      COMMAND holonight_platform_palette_consumer ${CMAKE_BINARY_DIR}/lib/qt6/plugins ${mode})
  set_tests_properties(holonight_platform_palette_${mode} PROPERTIES TIMEOUT 60 ENVIRONMENT
      "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/qml")
endforeach()

add_executable(holonight_navigation_tests test_navigation.cpp)
target_link_libraries(holonight_navigation_tests PRIVATE holonight_appearance Qt6::Test GTest::gtest_main)
add_test(NAME holonight_navigation_tests COMMAND holonight_navigation_tests)
