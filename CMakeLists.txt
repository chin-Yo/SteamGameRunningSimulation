cmake_minimum_required(VERSION 3.21)
project(SteamGameRunningSimulation LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use the Windows x64 MSVC toolchain with the bundled Steamworks library.")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
add_compile_options(/utf-8 /W4)
add_compile_definitions(UNICODE _UNICODE NOMINMAX)
include(cmake/gpui.cmake)
add_compile_options(/EHsc)

set(app_dir "${CMAKE_CURRENT_SOURCE_DIR}/SteamGameRunningSimulation")
set(steam_bin "${CMAKE_CURRENT_SOURCE_DIR}/redistributable_bin/win64")
add_library(Steamworks SHARED IMPORTED)
set_target_properties(Steamworks PROPERTIES
    IMPORTED_IMPLIB "${steam_bin}/steam_api64.lib"
    IMPORTED_LOCATION "${steam_bin}/steam_api64.dll")

add_executable(SimulatedEntity SimulatedEntity/SimulatedEntity.cpp)
target_include_directories(SimulatedEntity SYSTEM PRIVATE "${app_dir}")
target_link_libraries(SimulatedEntity PRIVATE Steamworks)
add_custom_command(TARGET SimulatedEntity POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:Steamworks>"
            "$<TARGET_FILE_DIR:SimulatedEntity>" VERBATIM)

add_library(SimulationCore STATIC
    SteamGameRunningSimulation/library.cpp SteamGameRunningSimulation/library.h
    SteamGameRunningSimulation/sessions.cpp SteamGameRunningSimulation/sessions.h
    SteamGameRunningSimulation/protocol.h)
target_include_directories(SimulationCore PUBLIC "${app_dir}")
target_link_libraries(SimulationCore PUBLIC advapi32 shell32 ole32)

add_executable(SteamGameRunningSimulation WIN32
    SteamGameRunningSimulation/main.cpp SteamGameRunningSimulation/app.rc
    SteamGameRunningSimulation/tray.cpp SteamGameRunningSimulation/tray.h
    SteamGameRunningSimulation/view.cpp SteamGameRunningSimulation/view.h)
target_link_libraries(SteamGameRunningSimulation PRIVATE gpui SimulationCore shcore)
target_link_options(SteamGameRunningSimulation PRIVATE /ENTRY:wWinMainCRTStartup)
add_dependencies(SteamGameRunningSimulation SimulatedEntity)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT SteamGameRunningSimulation)
install(TARGETS SteamGameRunningSimulation SimulatedEntity RUNTIME DESTINATION .)
install(FILES "$<TARGET_FILE:Steamworks>" DESTINATION .)

option(BUILD_TESTING "Build offline tests" ON)
if(BUILD_TESTING)
    enable_testing()
    add_executable(TestWorker SimulatedEntity/SimulatedEntity.cpp tests/fake/steam/steam_api.h)
    target_include_directories(TestWorker PRIVATE tests/fake "${app_dir}")
    add_executable(SimulationTests tests/tests.cpp)
    target_link_libraries(SimulationTests PRIVATE SimulationCore)
    add_dependencies(SimulationTests TestWorker)
    set_target_properties(SimulationTests TestWorker PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests" FOLDER "Tests")
    add_test(NAME LibraryDiscovery COMMAND SimulationTests)
    add_test(NAME WorkerLifecycle COMMAND SimulationTests "$<TARGET_FILE:TestWorker>")
    # The GPUI driver is intentionally available only in Debug.
    add_test(NAME WindowInteraction
        COMMAND "${CMAKE_COMMAND}" "-DAPP=$<TARGET_FILE:SteamGameRunningSimulation>"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/window.cmake"
        CONFIGURATIONS Debug)
    set_tests_properties(LibraryDiscovery WorkerLifecycle WindowInteraction PROPERTIES TIMEOUT 30)
endif()
