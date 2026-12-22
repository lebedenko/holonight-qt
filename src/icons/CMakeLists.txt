add_library(holonight_icons STATIC
    iconrenderer.cpp
    iconrenderer.h
    hniconengine.cpp
    hniconengine.h
    iconlookuptrace.cpp
    iconlookuptrace.h
    iconthemeresolver.cpp
    iconthemeresolver.h
    iconthemeresolver_p.h
)

set_target_properties(holonight_icons PROPERTIES
    AUTOMOC ON
    POSITION_INDEPENDENT_CODE ON
    EXPORT_NAME Icons
)

target_include_directories(holonight_icons PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/holonight/icons>
)

add_library(holonight_gtk_icon_cache SHARED gtkiconcache.cpp gtkiconcache.h)
target_link_libraries(holonight_gtk_icon_cache PRIVATE Qt6::Core)
install(TARGETS holonight_gtk_icon_cache EXPORT HolonightQtTargets LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})

target_link_libraries(holonight_icons PRIVATE holonight_appearance_runtime holonight_gtk_icon_cache PUBLIC
    holonight_theme
    holonight_appearance
    holonight_theme_catalog
    holonight_palette
    Qt6::Core
    Qt6::Gui
    Qt6::Svg
)

add_library(holonight_quick_icons STATIC hniconimageprovider.cpp hniconimageprovider.h)
set_target_properties(holonight_quick_icons PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(holonight_quick_icons PUBLIC holonight_icons Qt6::Quick)

install(TARGETS holonight_icons EXPORT HolonightQtTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES iconthemeresolver.h hniconengine.h iconlookuptrace.h DESTINATION include/holonight/icons)
