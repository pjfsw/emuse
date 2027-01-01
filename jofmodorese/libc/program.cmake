# add_program(<name> <C sources...>)
#
# Build a program for the new kernel: <name>.exe in the current binary
# directory, a hunk file the loader reads. The C sources are compiled
# with vbcc and linked after crt0 (which calls main) with the libc.
#
# Include this file from the program's CMakeLists.txt.

set(PROGRAM_LIBC_DIR ${CMAKE_CURRENT_LIST_DIR})
set(PROGRAM_INCLUDES
    ${PROGRAM_LIBC_DIR}/include
    ${PROGRAM_LIBC_DIR}/../kernel/include       # syscall.h, errors.h, ... the kernel's interface
    ${PROGRAM_LIBC_DIR}/../include              # stddef.h
)
set(PROGRAM_LIBC_SOURCES
    ${PROGRAM_LIBC_DIR}/src/string.c
    ${PROGRAM_LIBC_DIR}/src/stdio.c
    ${PROGRAM_LIBC_DIR}/src/file.c
    ${PROGRAM_LIBC_DIR}/src/keys.c
    ${PROGRAM_LIBC_DIR}/src/line_editor.c
    ${PROGRAM_LIBC_DIR}/src/printf.c
    ${PROGRAM_LIBC_DIR}/src/stdlib.c
    ${PROGRAM_LIBC_DIR}/src/unistd.c
    ${PROGRAM_LIBC_DIR}/src/getopt.c
    ${PROGRAM_LIBC_DIR}/src/time.c
)
set(PROGRAM_LIBC_ASM
    ${PROGRAM_LIBC_DIR}/arch/m68k/div.asm       # __divs/__divu: 32-bit division, called by vbcc's code
    ${PROGRAM_LIBC_DIR}/arch/m68k/memory.asm    # memset, memcpy, memmove
)

function(add_program name)
    set(sources ${ARGN})
    set(objects)
    set(include_flags)
    foreach(directory ${PROGRAM_INCLUDES})
        list(APPEND include_flags -I${directory})
    endforeach()
    file(GLOB headers CONFIGURE_DEPENDS ${PROGRAM_LIBC_DIR}/include/*.h
                                         ${PROGRAM_LIBC_DIR}/../kernel/include/*.h)

    # crt0 first: _start must be at the beginning of the first code hunk
    foreach(source ${PROGRAM_LIBC_DIR}/arch/m68k/crt0.asm ${PROGRAM_LIBC_ASM})
        get_filename_component(base ${source} NAME_WE)
        set(object ${CMAKE_CURRENT_BINARY_DIR}/${name}_${base}.o)
        add_custom_command(
            OUTPUT ${object}
            COMMAND vasmm68k_mot -quiet -no-opt -Fhunk -o ${object} ${source}
            DEPENDS ${source}
            VERBATIM
        )
        list(APPEND objects ${object})
    endforeach()

    # C -> assembly -> object
    foreach(source ${sources} ${PROGRAM_LIBC_SOURCES})
        get_filename_component(source ${source} ABSOLUTE)
        get_filename_component(base ${source} NAME_WE)
        set(assembly ${CMAKE_CURRENT_BINARY_DIR}/${name}_${base}.asm)
        set(object ${CMAKE_CURRENT_BINARY_DIR}/${name}_${base}.o)
        add_custom_command(
            OUTPUT ${assembly}
            COMMAND vbccm68k ${include_flags} -quiet -c99 -cpu=68000 -O=1 -warnings-as-errors
                    -o=${assembly} ${source}
            DEPENDS ${source} ${headers}
            VERBATIM
        )
        add_custom_command(
            OUTPUT ${object}
            COMMAND vasmm68k_mot -quiet -no-opt -Fhunk -o ${object} ${assembly}
            DEPENDS ${assembly}
            VERBATIM
        )
        list(APPEND objects ${object})
    endforeach()

    # Link: -s leaves out the symbols, -bamigahunk makes the hunk file
    set(executable ${CMAKE_CURRENT_BINARY_DIR}/${name}.exe)
    add_custom_command(
        OUTPUT ${executable}
        COMMAND vlink -s -bamigahunk -M${CMAKE_CURRENT_BINARY_DIR}/${name}.map -o ${executable} ${objects}
        DEPENDS ${objects}
        VERBATIM
    )
    add_custom_target(${name} ALL DEPENDS ${executable})
endfunction()
