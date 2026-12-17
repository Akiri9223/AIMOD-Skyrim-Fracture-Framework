cmake_minimum_required(VERSION 3.21)

project(FractureFramework VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
  # Source files contain UTF-8 (Chinese) comments and strings.
  add_compile_options(/utf-8 /Zc:preprocessor /Zc:__cplusplus /MP /permissive-)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif ()

find_package(CommonLibSSE CONFIG REQUIRED)

add_commonlibsse_plugin(FractureFramework
  NAME "FractureFramework"
  AUTHOR "FractureFramework"
  VERSION ${PROJECT_VERSION}
  COMPATIBLE_RUNTIMES "1.6.1170.0"
  SOURCES
    "src/main.cpp"
    "src/Config.cpp"
    "src/Fracture.cpp"
    "src/FractureSystem.cpp"
    "src/FractureGraph.cpp"
    "src/Json.cpp"
    "src/Vfx.cpp"
    "src/Events.cpp"
)

target_include_directories(FractureFramework PRIVATE "src")

target_precompile_headers(FractureFramework PRIVATE "src/PCH.h")

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" PREFIX "Source"
  FILES
    "src/PCH.h"
    "src/Config.h"
    "src/Config.cpp"
    "src/Fracture.h"
    "src/Fracture.cpp"
    "src/FractureSystem.h"
    "src/FractureSystem.cpp"
    "src/Events.h"
    "src/Events.cpp"
    "src/main.cpp"
)
