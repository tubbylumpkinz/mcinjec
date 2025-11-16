cmake_minimum_required(VERSION 3.10)
project(UWPInjector)

set(CMAKE_CXX_STANDARD 17)

add_executable(UWPInjector main.cpp)
target_link_libraries(UWPInjector uuid)

add_library(payload SHARED payload.cpp)
