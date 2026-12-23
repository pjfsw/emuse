cmake_minimum_required(VERSION 3.20)

project(basic NONE)

# EhBASIC for the new kernel: all assembly in one section, so vasm makes
# the hunk file the loader reads by itself, without vlink.
# Warning 2028: MOVEQ with values over 127, which EhBASIC does on purpose
set(executable ${CMAKE_CURRENT_BINARY_DIR}/basic.exe)
add_custom_command(
    OUTPUT ${executable}
    COMMAND vasmm68k_mot -quiet -nowarn=2028 -no-opt -nosym -spaces -Fhunkexe
            -I${CMAKE_CURRENT_SOURCE_DIR}
            -o ${executable} ${CMAKE_CURRENT_SOURCE_DIR}/basic.asm
    DEPENDS basic.asm basic.i platform.asm files.asm
    VERBATIM
)
add_custom_target(basic ALL DEPENDS ${executable})
