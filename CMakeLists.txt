cmake_minimum_required(VERSION 3.20)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" VOXRELAY_VERSION_RAW)
string(STRIP "${VOXRELAY_VERSION_RAW}" VOXRELAY_VERSION)

project(VoxRelay VERSION ${VOXRELAY_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VOXRELAY_BUILD_TESTS "Build unit tests" ON)

set(VOXRELAY_CORE_SOURCES
    src/core/Json.cpp
    src/core/Logger.cpp
    src/core/ActivityLogger.cpp
    src/core/Utils.cpp
    src/core/Config.cpp
    src/core/Process.cpp
    src/core/ProcessMonitor.cpp
    src/net/Socket.cpp
    src/net/HttpClient.cpp
    src/net/AsyncClient.cpp
    src/net/SourceModAPI.cpp
    src/net/Subscribe.cpp
    src/net/SourceRCON.cpp
    src/game/Sourcemod.cpp
    src/game/AccessManager.cpp
    src/game/BanManager.cpp
    src/game/TriggerManager.cpp
    src/game/Player.cpp
    src/game/PlayerManager.cpp
    src/audio/FFmpegAudioPlayer.cpp
    src/audio/AudioClip.cpp
    src/audio/AntiSpam.cpp
    src/audio/Advertiser.cpp
    src/audio/AudioManager.cpp
    src/app/VoxRelay.cpp
    src/app/URLInfo.cpp
    src/app/Commands.cpp
    src/app/CommandHandler.cpp
    src/app/VoxRelayHandler.cpp
    src/gui/GuiServer.cpp
)

add_library(voxrelay_core STATIC ${VOXRELAY_CORE_SOURCES})
target_include_directories(voxrelay_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(voxrelay_core PUBLIC VOXRELAY_VERSION="${VOXRELAY_VERSION}")

if(WIN32)
    target_compile_definitions(voxrelay_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
    target_link_libraries(voxrelay_core PUBLIC ws2_32 psapi)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(voxrelay_core PUBLIC Threads::Threads)
endif()

if(MSVC)
    target_compile_options(voxrelay_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(voxrelay_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    add_executable(voxrelay src/main.cpp resources/app.rc)
    add_executable(voxrelay-gui WIN32 src/gui_main.cpp resources/app.rc)
    target_link_libraries(voxrelay-gui PRIVATE shell32)
else()
    add_executable(voxrelay src/main.cpp)
    add_executable(voxrelay-gui src/gui_main.cpp)
endif()
target_link_libraries(voxrelay PRIVATE voxrelay_core)
target_link_libraries(voxrelay-gui PRIVATE voxrelay_core)

if(MINGW)
    target_link_options(voxrelay PRIVATE -static -static-libgcc -static-libstdc++)
    target_link_options(voxrelay-gui PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(VOXRELAY_BUILD_TESTS)
    enable_testing()
    add_executable(voxrelay_tests tests/test_core.cpp)
    target_link_libraries(voxrelay_tests PRIVATE voxrelay_core)
    add_test(NAME voxrelay_unit_tests COMMAND voxrelay_tests)
endif()
