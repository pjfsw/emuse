cmake_minimum_required(VERSION 3.20)

project(edit NONE)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(edit
    src/edit.c
    src/text.c
    src/text_file.c
    ${PROGRAM_LIBC_DIR}/src/terminal.c
)
