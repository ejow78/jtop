cmake_minimum_required(VERSION 3.20)
project(jtop VERSION 0.1.0 LANGUAGES CXX)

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

add_executable(jtop
  src/main.cpp
  src/core/format.cpp
  src/core/process_list.cpp
  src/core/system_metrics.cpp
  src/ui/dashboard.cpp
)

target_include_directories(jtop PRIVATE src)

target_link_libraries(jtop PRIVATE
  ftxui::screen
  ftxui::dom
  ftxui::component
)

if (MSVC)
  target_compile_options(jtop PRIVATE /W4 /utf-8)
endif()

if (WIN32)
  target_compile_definitions(jtop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(jtop PRIVATE pdh iphlpapi psapi)
endif()
