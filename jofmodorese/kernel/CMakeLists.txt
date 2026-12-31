cmake_minimum_required(VERSION 3.20)

project(kernel NONE)

set(VBCC      vbccm68k)
set(VASM      vasmm68k_mot)
set(VLINK     vlink)

# entry.asm MUST be first: the loader starts execution at the
# beginning of the first code hunk.
set(ASM_SOURCES
    arch/m68k/entry.asm
    arch/m68k/bios.asm
    arch/m68k/vectors.asm
    arch/m68k/scheduler_arch.asm
    arch/m68k/irq.asm
    src/devices/uart.asm
    src/devices/screen_card.asm
    ../libc/arch/m68k/div.asm
)

set(C_SOURCES
    src/kmain.c
    src/init.c
    src/scheduler.c
    src/syscall.c
    src/allocator.c
    src/kstring.c
    src/panic.c
    src/wait_queue.c
    src/mutex.c
    src/input.c
    src/console.c
    src/block_device.c
    src/file_system.c
    src/file_descriptor.c
    src/loader.c
    src/clock.c
    src/fs/fat16.c
    src/devices/bios_partition.c
    src/devices/serial.c
    src/devices/screen.c
    src/apps/shell/shell.c
    src/apps/shell/output.c
    src/apps/shell/ps.c
    src/apps/shell/memtest.c
    src/apps/shell/free.c
    src/apps/shell/read.c
    src/apps/shell/ls.c
    src/apps/shell/cat.c
    src/apps/shell/cd.c
    src/apps/shell/cp.c
    src/apps/shell/echo.c
    src/apps/shell/kill.c
    src/apps/shell/date.c
    src/apps/shell/uptime.c
    src/apps/shell/screen_command.c
    src/apps/shell/rm.c
    src/apps/shell/rename.c
    src/apps/shell/protect.c
    src/apps/shell/mkdir.c
    src/apps/shell/rmdir.c
    ../libc/src/string.c
    ../libc/src/stdio.c
    ../libc/src/printf.c
    ../libc/src/line_editor.c
    ../libc/src/unistd.c
    ../libc/src/getopt.c
    ../libc/src/time.c
    src/build_date.c        # MUST be last: see build_date_depends below
)

set(ROOT_ASM_INCLUDE
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

set(KERNEL_INCLUDE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# User-side library (strcmp, ...). Linked into the kernel image for now,
# as long as the apps are; later a library of its own.
set(LIBC_INCLUDE
    ${CMAKE_CURRENT_SOURCE_DIR}/../libc/include
)

# No vbcc C library is linked. The runtime helpers that the generated
# code calls (__divs/__divu for 32-bit division and modulo on the
# 68000) are in libc/arch/m68k/div.asm.

# Every C file depends on all headers, also the private ones under src/:
# a changed struct (Task, ...) must recompile everything that uses it.
# CONFIGURE_DEPENDS also picks up headers that are added later.
file(GLOB KERNEL_HEADERS CONFIGURE_DEPENDS ${KERNEL_INCLUDE}/*.h ${ROOT_ASM_INCLUDE}/*.h ${LIBC_INCLUDE}/*.h)
file(GLOB_RECURSE KERNEL_SOURCE_HEADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h)
list(APPEND KERNEL_HEADERS ${KERNEL_SOURCE_HEADERS})

set(OBJECTS)

# Hand-written ASM -> object
foreach(src ${ASM_SOURCES})
    get_filename_component(name ${src} NAME_WE)

    set(obj ${CMAKE_CURRENT_BINARY_DIR}/${name}.o)

    add_custom_command(
        OUTPUT ${obj}
        COMMAND ${VASM}
                -quiet
                -no-opt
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

    # The build date is compiled again after a change to any of the others
    set(build_date_depends)
    if(name STREQUAL "build_date")
        set(build_date_depends ${OBJECTS})
    endif()

    add_custom_command(
        OUTPUT ${generated_asm}
        COMMAND ${VBCC}
                -I${KERNEL_INCLUDE}
                -I${ROOT_ASM_INCLUDE}
                -I${LIBC_INCLUDE}
                -quiet
                -c99
                -cpu=68000
                -O=1
                -warnings-as-errors
                -o=${generated_asm}
                ${CMAKE_CURRENT_SOURCE_DIR}/${src}
        DEPENDS ${src} ${KERNEL_HEADERS} ${build_date_depends}
        VERBATIM
    )

    add_custom_command(
        OUTPUT ${obj}
        COMMAND ${VASM}
                -quiet
                -no-opt
                -Fhunk
                -o ${obj}
                ${generated_asm}
        DEPENDS ${generated_asm}
        VERBATIM
    )

    list(APPEND OBJECTS ${obj})
endforeach()

# Objects -> HUNK executable. -Z keeps zeros at the end of a hunk in the
# file: the BIOS loads the kernel, and does not clear what is left out
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel.exe
    COMMAND ${VLINK}
            -s
            -Z
            -bamigahunk
            -M${CMAKE_CURRENT_BINARY_DIR}/kernel.map
            -o ${CMAKE_CURRENT_BINARY_DIR}/kernel.exe
            ${OBJECTS}
    DEPENDS ${OBJECTS}
    VERBATIM
)

# HUNK executable -> hex file for the boot menu serial loader
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/kernel.hex
    COMMAND python3
            ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/mkhex.py
            ${CMAKE_CURRENT_BINARY_DIR}/kernel.exe
            ${CMAKE_CURRENT_BINARY_DIR}/kernel.hex
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel.exe
    VERBATIM
)

add_custom_target(kernel ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/kernel.exe ${CMAKE_CURRENT_BINARY_DIR}/kernel.hex
)
