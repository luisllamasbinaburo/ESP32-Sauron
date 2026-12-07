cmake_minimum_required(VERSION 3.10)
project(sauron_sim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SKETCH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../Sauron)
file(GLOB SKETCH_SOURCES ${SKETCH_DIR}/*.cpp)

# main.cpp includes Sauron.ino itself
add_executable(sauron_sim main.cpp ${SKETCH_SOURCES})
target_include_directories(sauron_sim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fake ${SKETCH_DIR})

if(MSVC)
  target_compile_options(sauron_sim PRIVATE /W3 /wd4244 /wd4305 /D_CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(sauron_sim PRIVATE -Wall -Wextra)
endif()
