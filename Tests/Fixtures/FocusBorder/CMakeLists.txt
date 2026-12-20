# Legacy standalone Chakra fixture. The VM editor scenario now runs the host plugin.
set(plugin_source "${PROJECT_SOURCE_DIR}/Plugins/FocusBorder/index.js")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${plugin_source}")
file(READ "${plugin_source}" KAWAI_FOCUS_POLICY)
configure_file(PolicySource.h.in PolicySource.h @ONLY)

add_executable(KawaiFocusBorderDemo EXCLUDE_FROM_ALL Main.cpp Overlay.cpp Policy.cpp)
kawai_configure_target(KawaiFocusBorderDemo)
target_include_directories(KawaiFocusBorderDemo PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(KawaiFocusBorderDemo PRIVATE USE_EDGEMODE_JSRT)
target_link_libraries(KawaiFocusBorderDemo PRIVATE chakrart dwmapi user32 gdi32 advapi32)
