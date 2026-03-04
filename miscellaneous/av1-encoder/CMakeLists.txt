cmake_minimum_required(VERSION 3.14)
project(av1_encoder LANGUAGES CXX)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(av1_encoder
    src/main.cpp
    src/encoder.cpp
)

target_compile_options(av1_encoder PRIVATE -O2 -Wall -Wextra -Wpedantic)
target_link_libraries(av1_encoder PRIVATE PkgConfig::FFMPEG)
