cmake_minimum_required(VERSION 3.20)

project(view NONE)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(view view.c bitmap.c cells.c ${PROGRAM_LIBC_DIR}/src/terminal.c)
