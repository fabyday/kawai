add_executable(KawaiServiceTests
    Unit/DependencyTests.cpp
    Integration/ServiceLifecycleTests.cpp
    Mocks/RecordingService.cpp
    Main.cpp
)
kawai_configure_target(KawaiServiceTests)
target_include_directories(KawaiServiceTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(KawaiServiceTests PRIVATE KawaiHost)

foreach(scenario IN ITEMS
    empty diamond invalidRegistration duplicateId missingDependency repeatedDependency
    incompatibleMajor outdatedMinor selfCycle indirectCycle rollback lifecycle reentrancy
)
    add_test(NAME Service.${scenario} COMMAND KawaiServiceTests ${scenario})
endforeach()

add_test(NAME Host.Check COMMAND Kawai --check)
set(focus_source "${PROJECT_SOURCE_DIR}/Plugins/FocusBorder")
# Keep deterministic fixtures separate from the user's editable settings.
set(focus_fixture "${CMAKE_CURRENT_BINARY_DIR}/FocusBorder")
file(MAKE_DIRECTORY "${focus_fixture}")
file(WRITE "${focus_fixture}/settings.json" "{\"radius\":14}\n")
add_custom_command(OUTPUT FocusBorder.test.js
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${focus_source}/FocusBorder.ts" "${focus_source}/index.js" "${focus_fixture}"
    COMMAND "${esbuild_SOURCE_DIR}/esbuild.exe" "${focus_fixture}/FocusBorder.ts"
        --bundle --packages=external --format=iife --global-name=KawaiPlugin --platform=neutral
        --target=es2020 --tsconfig-raw={} --outfile=FocusBorder.test.js
    DEPENDS "${focus_source}/FocusBorder.ts" "${focus_source}/index.js" "${focus_fixture}/settings.json"
    VERBATIM)
add_executable(KawaiHostTests Integration/HostTests.cpp Integration/PluginTests.cpp
    Integration/LivePluginTests.cpp
    Fixtures/WindowLab/Layout.cpp Unit/LayoutTests.cpp
    ../Services/Overlay/BorderRegion.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/FocusBorder.test.js")
if(MSVC)
    target_link_options(KawaiHostTests PRIVATE /STACK:8388608)
endif()
kawai_configure_target(KawaiHostTests)
target_include_directories(KawaiHostTests PRIVATE ../Services .)
target_link_libraries(KawaiHostTests PRIVATE KawaiHost gdi32)
add_test(NAME Host.InvalidArgument COMMAND KawaiHostTests invalidArgument)
add_test(NAME Host.MessageLoop COMMAND KawaiHostTests messageLoop)
add_test(NAME Host.Plugin COMMAND KawaiHostTests plugin)
add_test(NAME Host.LivePlugin COMMAND KawaiHostTests livePlugin)
add_test(NAME Host.LabLayout COMMAND KawaiHostTests labLayout)
set_tests_properties(Host.LivePlugin PROPERTIES TIMEOUT 15)
add_test(NAME Host.BorderRegion COMMAND KawaiHostTests borderRegion)
set_tests_properties(Host.Plugin PROPERTIES TIMEOUT 10)
set_tests_properties(Host.Check Host.InvalidArgument Host.MessageLoop PROPERTIES TIMEOUT 10)

add_subdirectory(Fixtures/FocusBorder)

add_executable(KawaiWindowLab WIN32 Fixtures/WindowLab/WindowLab.cpp Fixtures/WindowLab/Layout.cpp
    Fixtures/WindowLab/SplitView.cpp)
kawai_configure_target(KawaiWindowLab)
target_link_libraries(KawaiWindowLab PRIVATE user32 gdi32 advapi32)
