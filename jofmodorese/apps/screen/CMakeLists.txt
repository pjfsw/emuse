cmake_minimum_required(VERSION 3.20)

project(screen NONE)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(screen screen.c)
