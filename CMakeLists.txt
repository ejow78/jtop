cmake_minimum_required(VERSION 3.20)
project(jtop VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
  ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
  GIT_TAG v5.0.0
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(ftxui)

add_library(jtop_core STATIC
  src/core/format.cpp
  src/core/process_list.cpp
  src/core/system_metrics.cpp
)

target_include_directories(jtop_core PUBLIC src)

if (MSVC)
  target_compile_options(jtop_core PRIVATE /W4 /utf-8)
endif()

if (WIN32)
  target_compile_definitions(jtop_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(jtop_core PUBLIC pdh iphlpapi psapi dxgi)
endif()

add_executable(jtop
  src/main.cpp
  src/ui/dashboard.cpp
)

target_link_libraries(jtop PRIVATE
  jtop_core
  ftxui::screen
  ftxui::dom
  ftxui::component
)

if (MSVC)
  target_compile_options(jtop PRIVATE /W4 /utf-8)
endif()

enable_testing()

add_executable(jtop_tests
  tests/test_core.cpp
)
target_link_libraries(jtop_tests PRIVATE jtop_core)
if (MSVC)
  target_compile_options(jtop_tests PRIVATE /W4 /utf-8)
endif()

add_test(NAME jtop_core_tests COMMAND jtop_tests)
