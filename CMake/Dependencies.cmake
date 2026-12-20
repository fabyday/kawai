include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

function(kawai_dependency name archive url hash)
    set(local "${PROJECT_SOURCE_DIR}/build/Deps/${archive}")
    if(EXISTS "${local}")
        set(url "${local}")
    endif()
    FetchContent_Declare(${name} URL "${url}" URL_HASH "SHA256=${hash}" TLS_VERIFY ON)
    FetchContent_GetProperties(${name})
    if(NOT ${name}_POPULATED)
        FetchContent_Populate(${name})
    endif()
    if(EXISTS "${${name}_SOURCE_DIR}/CMakeLists.txt")
        add_subdirectory("${${name}_SOURCE_DIR}" "${${name}_BINARY_DIR}" EXCLUDE_FROM_ALL)
    endif()
    set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|arm64" OR CMAKE_GENERATOR_PLATFORM MATCHES "ARM")
    message(FATAL_ERROR "The packaged esbuild binary requires Windows x64.")
endif()

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static dependencies")
set(SPDLOG_WCHAR_FILENAMES ON CACHE BOOL "Use Unicode log paths" FORCE)
kawai_dependency(quickjs v0.18.0.tar.gz
    https://codeload.github.com/quickjs-ng/quickjs/tar.gz/refs/tags/v0.18.0
    28bcd89aa3683fd2a946537e5ce3f11cc46b5cbf3383c7561aaef3df5ff9f1dd)
kawai_dependency(spdlog v1.17.0.tar.gz
    https://codeload.github.com/gabime/spdlog/tar.gz/refs/tags/v1.17.0
    d8862955c6d74e5846b3f580b1605d2428b11d97a410d86e2fb13e857cd3a744)
kawai_dependency(esbuild esbuild.tgz
    https://registry.npmjs.org/@esbuild/win32-x64/-/win32-x64-0.28.2.tgz
    7286c3611b6f1f4c4d9ec90adcbc478407ff0d28ead96567f361d53e67613e19)
