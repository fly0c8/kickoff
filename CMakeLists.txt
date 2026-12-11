cmake_minimum_required(VERSION 3.16)
project(Kickoff LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# --- raylib -----------------------------------------------------------------
# Uses an installed raylib 5.5 if CMake can find one, otherwise downloads it.
# WebAssembly: configure with  emcmake cmake -B build-web  (see web/README.md)
if(EMSCRIPTEN)
  set(PLATFORM Web CACHE STRING "" FORCE)
else()
  find_package(raylib 5.5 QUIET)
endif()
if(NOT raylib_FOUND)
  include(FetchContent)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(raylib)
endif()

# --- game -------------------------------------------------------------------
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_executable(Kickoff ${GAME_SOURCES})
target_link_libraries(Kickoff PRIVATE raylib)

if(EMSCRIPTEN)
  # Browser build: index.html + index.js + index.wasm + sounds/*.ogg
  # The page downloads the sound files into the virtual file system before the game starts.
  target_compile_definitions(Kickoff PRIVATE PLATFORM_WEB)
  set_target_properties(Kickoff PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
  file(GLOB WEB_SOUNDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/sounds ${CMAKE_CURRENT_SOURCE_DIR}/sounds/*.ogg)
  list(TRANSFORM WEB_SOUNDS PREPEND "\"")
  list(TRANSFORM WEB_SOUNDS APPEND "\"")
  string(REPLACE ";" ", " WEB_SOUND_LIST "${WEB_SOUNDS}")
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html ${CMAKE_CURRENT_BINARY_DIR}/shell.html @ONLY)
  target_link_options(Kickoff PRIVATE
    -sUSE_GLFW=3
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=134217728
    -sFORCE_FILESYSTEM=1
    -sMINIFY_HTML=0
    "-sEXPORTED_RUNTIME_METHODS=['FS']"
    --shell-file ${CMAKE_CURRENT_BINARY_DIR}/shell.html)
  set_property(TARGET Kickoff APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html)
  add_custom_command(TARGET Kickoff POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/sounds $<TARGET_FILE_DIR:Kickoff>/sounds)
# Real crowd recordings (see sounds/CREDITS.md) are copied next to the executable
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sounds)
  add_custom_command(TARGET Kickoff POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/sounds $<TARGET_FILE_DIR:Kickoff>/sounds)
endif()

if(MSVC)
  target_compile_options(Kickoff PRIVATE /W3 /permissive-)
  # No console window in Release builds
  set_target_properties(Kickoff PROPERTIES
    LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
else()
  target_compile_options(Kickoff PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

if(APPLE)
  target_link_libraries(Kickoff PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()
