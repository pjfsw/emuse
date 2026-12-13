cmake_minimum_required(VERSION 3.20)

project(edit NONE)

set(VBCC      vbccm68k)
set(VASM      vasmm68k_mot)
set(VLINK     vlink)


set(ASM_SOURCES
    asm/entry.asm
    asm/memory.asm
    asm/console.asm
    asm/dos.asm
)

# The legacy build (for the legacy shell, through the BIOS): asm/ is its
# platform layer, main_legacy.c its startup
set(C_SOURCES
    src/main_legacy.c
    src/edit.c
    src/console_src.c
    src/strutils.c
)

set(ROOT_ASM_INCLUDE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../include
)

set(OBJECTS)

# Hand-written ASM -> object
foreach(src ${ASM_SOURCES})
    get_filename_component(name ${src} NAME_WE)

    set(obj ${CMAKE_CURRENT_BINARY_DIR}/${name}.o)

    add_custom_command(
        OUTPUT ${obj}
        COMMAND ${VASM}
                -I${ROOT_ASM_INCLUDE}        
                -Fhunk
                -o ${obj}
                ${CMAKE_CURRENT_SOURCE_DIR}/${src}
        DEPENDS ${src}
        VERBATIM
    )

    list(APPEND OBJECTS ${obj})
endforeach()

# C -> ASM -> object
foreach(src ${C_SOURCES})
    get_filename_component(name ${src} NAME_WE)

    set(generated_asm ${CMAKE_CURRENT_BINARY_DIR}/${name}.asm)
    set(obj           ${CMAKE_CURRENT_BINARY_DIR}/${name}.o)

    add_custom_command(
        OUTPUT ${generated_asm}
        COMMAND ${VBCC}
                -I${CMAKE_CURRENT_SOURCE_DIR}/include
                -quiet
                -O=1
                -o=${generated_asm}
                ${CMAKE_CURRENT_SOURCE_DIR}/${src}
        DEPENDS ${src}
        VERBATIM
    )

    add_custom_command(
        OUTPUT ${obj}
        COMMAND ${VASM}
                -no-opt
                -Fhunk
                -o ${obj}
                ${generated_asm}
        DEPENDS ${generated_asm}
        VERBATIM
    )

    list(APPEND OBJECTS ${obj})
endforeach()


# Objects -> HUNK executable
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/edit.exe
    COMMAND ${VLINK}
            -s
            -bamigahunk
            -L${CMAKE_CURRENT_SOURCE_DIR}/lib
            #-L/opt/vbcc/targets/m68k-linux/lib
            -lvc
            -o ${CMAKE_CURRENT_BINARY_DIR}/edit.exe
            ${OBJECTS}
    DEPENDS ${OBJECTS}
    VERBATIM
)

add_custom_target(edit ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/edit.exe
)

# The build for the new kernel, from the same sources: platform_kernel.c
# instead of asm/, main_kernel.c instead of main_legacy.c, and crt0 and
# the libc from the program support. edit_kernel.exe here, edit.exe on
# the card (sdcard/card_files.txt).
include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(edit_kernel
    src/main_kernel.c
    src/platform_kernel.c
    src/edit.c
    src/console_src.c
    src/strutils.c
)
