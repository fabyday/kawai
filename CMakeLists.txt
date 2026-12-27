cmake_minimum_required(VERSION 3.20)
project(Kawai LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "Kawai requires a Windows target.")
endif()

function(kawai_configure_target target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_definitions(${target} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    endif()
endfunction()

include(CMake/Dependencies.cmake)
add_library(KawaiHost STATIC
    Source/Core/Application.cpp
    Source/Core/Logger.cpp
    Source/Platform/MessageLoop.cpp
    Source/Plugin/Compiler.cpp
    Source/Plugin/LivePlugin.cpp
    Source/Plugin/Runtime.cpp
    Source/Service/NativeServices.cpp
    Source/Service/DependencyResolver.cpp
    Source/Service/ServiceManager.cpp
)
kawai_configure_target(KawaiHost)
target_include_directories(KawaiHost PUBLIC Source SDK)
target_include_directories(KawaiHost SYSTEM PRIVATE "${quickjs_SOURCE_DIR}" "${spdlog_SOURCE_DIR}/include")
target_link_libraries(KawaiHost PRIVATE user32 qjs spdlog::spdlog bcrypt)

add_executable(Kawai WIN32 Source/Entry/Main.cpp)
kawai_configure_target(Kawai)
target_link_libraries(Kawai PRIVATE KawaiHost)

if(MSVC)
    target_link_options(Kawai PRIVATE /STACK:8388608)
endif()

add_subdirectory(Services)
set(focus_border_files
    Plugins/FocusBorder/FocusBorder.ts
    Plugins/FocusBorder/index.js
    Plugins/FocusBorder/settings.json
)
set(tiling_files Plugins/Tiling/Tiling.ts Plugins/Tiling/Layout.ts Plugins/Tiling/settings.json)
add_custom_target(KawaiPlugins ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/$<CONFIG>/Plugins/Tiling"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${tiling_files}
        "${PROJECT_BINARY_DIR}/$<CONFIG>/Plugins/Tiling"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/$<CONFIG>/Plugins/FocusBorder"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_BINARY_DIR}/$<CONFIG>/Services"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${esbuild_SOURCE_DIR}/esbuild.exe" Docs/ThirdPartyNotices.txt
        "${PROJECT_BINARY_DIR}/$<CONFIG>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different Services/FocusBorder.services Services/Tiling.services
        "${PROJECT_BINARY_DIR}/$<CONFIG>/Services"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${focus_border_files}
        "${PROJECT_BINARY_DIR}/$<CONFIG>/Plugins/FocusBorder"
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    VERBATIM
)

install(TARGETS Kawai RUNTIME DESTINATION . COMPONENT KawaiRuntime)
install(FILES "${esbuild_SOURCE_DIR}/esbuild.exe" LICENSE Docs/ThirdPartyNotices.txt
    DESTINATION . COMPONENT KawaiRuntime)
install(FILES Services/FocusBorder.services Services/Tiling.services DESTINATION Services COMPONENT KawaiRuntime)
install(FILES ${tiling_files} DESTINATION Plugins/Tiling COMPONENT KawaiRuntime)
install(FILES ${focus_border_files} DESTINATION Plugins/FocusBorder COMPONENT KawaiRuntime)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(Tests)
endif()
