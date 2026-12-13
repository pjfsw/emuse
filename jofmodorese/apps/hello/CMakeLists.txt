cmake_minimum_required(VERSION 3.20)

project(hello NONE)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(hello hello.c)
