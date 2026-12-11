cmake_minimum_required(VERSION 3.21)

project(strawberry_web LANGUAGES CXX)

# Strawberry Web: a Qt plugin DLL for Strawberry (local HTTP/SSE UI on 127.0.0.1)
# plus a standalone demo that runs the same UI against a simulated player.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

option(BUILD_PLUGIN "Build the Strawberry plugin DLL" ON)
option(BUILD_DEMO "Build the standalone demo executable" ON)

# Path to strawberryplugin.h. Pinned to the synced copy in src/ by default;
# override with -DSTRAWBERRY_PLUGIN_SDK=<sdk>/include.
set(STRAWBERRY_PLUGIN_SDK "${CMAKE_CURRENT_SOURCE_DIR}/src"
    CACHE PATH "Directory containing strawberryplugin.h")

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

set(WEB_SHARED
  shared/webserver.cpp
  shared/webserver.h
  shared/playerbackend.h
  shared/resources.qrc
)

if(BUILD_PLUGIN)
  if(NOT EXISTS "${STRAWBERRY_PLUGIN_SDK}/strawberryplugin.h")
    message(FATAL_ERROR
      "strawberryplugin.h not found in STRAWBERRY_PLUGIN_SDK (${STRAWBERRY_PLUGIN_SDK}). "
      "Pass -DSTRAWBERRY_PLUGIN_SDK=<dir> or sync the SDK header into src/.")
  endif()

  find_package(PkgConfig REQUIRED)
  pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)

  add_library(strawberry-web MODULE
    ${WEB_SHARED}
    src/webplugin.cpp
    src/webplugin.h
    src/webplugin.json
    src/hostplayer.cpp
    src/hostplayer.h
    src/coverreader.cpp
    src/coverreader.h
    src/websettingsdialog.cpp
    src/websettingsdialog.h
  )
  target_include_directories(strawberry-web PRIVATE
    "${STRAWBERRY_PLUGIN_SDK}"
    "${CMAKE_CURRENT_SOURCE_DIR}/shared"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
  )
  target_link_libraries(strawberry-web PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network PkgConfig::TAGLIB
  )
  set_target_properties(strawberry-web PROPERTIES
    PREFIX ""
    OUTPUT_NAME "strawberry-web"
  )
  message(STATUS "Plugin output: $<TARGET_FILE:strawberry-web>")
endif()

if(BUILD_DEMO)
  add_executable(strawberry-web-demo
    ${WEB_SHARED}
    demo/main.cpp
    demo/mockplayer.cpp
    demo/mockplayer.h
  )
  target_include_directories(strawberry-web-demo PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/shared"
    "${CMAKE_CURRENT_SOURCE_DIR}/demo"
  )
  target_link_libraries(strawberry-web-demo PRIVATE Qt6::Core Qt6::Network)
  set_target_properties(strawberry-web-demo PROPERTIES
    OUTPUT_NAME "strawberry-web-demo"
  )
endif()

if(BUILD_PLUGIN)
  # Dev helper: check whether a media file yields embedded artwork.
  add_executable(coverprobe
    tools/coverprobe.cpp
    src/coverreader.cpp
    src/coverreader.h
  )
  target_include_directories(coverprobe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(coverprobe PRIVATE Qt6::Core PkgConfig::TAGLIB)

  # Dev helper: preview the plugin settings dialog without loading the plugin.
  add_executable(settingspreview
    tools/settingsdemo.cpp
    src/websettingsdialog.cpp
    src/websettingsdialog.h
  )
  target_include_directories(settingspreview PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_link_libraries(settingspreview PRIVATE Qt6::Widgets Qt6::Network)
endif()
