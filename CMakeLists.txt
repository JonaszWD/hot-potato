# Tells CMake how to build the shared core library, server, display and tests.
# Downloads raylib if it is not installed.

cmake_minimum_required(VERSION 3.16)
project(hotpotato LANGUAGES C)

option(HOTPOTATO_DISPLAY "Build the raylib projector display" ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # POSIX functions

find_package(Threads REQUIRED)

# Game logic and helpers shared by the server, the display and the tests.
add_library(hotpotato_core STATIC
  src/game.c
  src/words.c
  src/banner.c
  src/linebuf.c
  src/protocol.c
  src/view.c)
target_include_directories(hotpotato_core PUBLIC include)
target_compile_options(hotpotato_core PUBLIC "$<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic>")

add_executable(hotpotato_server src/server.c)
target_link_libraries(hotpotato_server PRIVATE hotpotato_core Threads::Threads)

if(HOTPOTATO_DISPLAY)
  find_package(raylib QUIET)
  if(NOT raylib_FOUND)
    message(STATUS "raylib not installed, downloading it")
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
      GIT_REPOSITORY https://github.com/raysan5/raylib.git
      GIT_TAG 5.5
      GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
  endif()

  add_executable(hotpotato_display src/display.c)
  target_link_libraries(hotpotato_display PRIVATE hotpotato_core raylib $<$<BOOL:${UNIX}>:m>)
endif()

include(CTest)
if(BUILD_TESTING)
  # e2e plays a whole game against the real server; the other tests ignore the path.
  foreach(name game text e2e)
    add_executable(test_${name} tests/test_${name}.c)
    target_link_libraries(test_${name} PRIVATE hotpotato_core)
    add_test(NAME ${name} COMMAND test_${name} $<TARGET_FILE:hotpotato_server>)
  endforeach()
  set_tests_properties(e2e PROPERTIES TIMEOUT 90)
endif()
