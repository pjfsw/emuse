# add_driver(<name> <sources...>)
#
# Build a driver for the kernel (see kernel/include/driver.h): <name>.device
# in the current binary directory. The sources are C (vbcc) and assembly,
# linked after driver_header.asm, which makes the DriverHeader out of the
# driver's driver_name, driver_start, driver_stop and driver_control. There
# is no libc: a driver only uses what the kernel gives it.
#
# Include this file from the driver's CMakeLists.txt.

set(DRIVER_DIR ${CMAKE_CURRENT_LIST_DIR})
set(DRIVER_INCLUDES
    ${DRIVER_DIR}/../kernel/include             # driver.h, char_device.h, errors.h, ...
    ${DRIVER_DIR}/../include                    # hardware.i, stddef.h, the headers for messages
)
set(DRIVER_ASM
    ${DRIVER_DIR}/driver_header.asm             # MUST be first: the header is at the start of the first hunk
    ${DRIVER_DIR}/../libc/arch/m68k/div.asm     # __divs/__divu: 32-bit division, called by vbcc's code
)

function(add_driver name)
    set(objects)
    set(include_flags)
    set(headers)
    foreach(directory ${DRIVER_INCLUDES})
        list(APPEND include_flags -I${directory})
        file(GLOB directory_headers CONFIGURE_DEPENDS ${directory}/*.h ${directory}/*.i)
        list(APPEND headers ${directory_headers})
    endforeach()

    foreach(source ${DRIVER_ASM} ${ARGN})
        get_filename_component(source ${source} ABSOLUTE)
        get_filename_component(base ${source} NAME_WE)
        get_filename_component(extension ${source} LAST_EXT)
        set(object ${CMAKE_CURRENT_BINARY_DIR}/${name}_${base}.o)
        set(assembly ${source})
        if(extension STREQUAL ".c")
            set(assembly ${CMAKE_CURRENT_BINARY_DIR}/${name}_${base}.asm)
            add_custom_command(
                OUTPUT ${assembly}
                COMMAND vbccm68k ${include_flags} -quiet -c99 -cpu=68000 -O=1 -warnings-as-errors
                        -o=${assembly} ${source}
                DEPENDS ${source} ${headers}
                VERBATIM
            )
        endif()
        add_custom_command(
            OUTPUT ${object}
            COMMAND vasmm68k_mot -quiet -no-opt ${include_flags} -Fhunk -o ${object} ${assembly}
            DEPENDS ${assembly} ${headers}
            VERBATIM
        )
        list(APPEND objects ${object})
    endforeach()

    set(driver ${CMAKE_CURRENT_BINARY_DIR}/${name}.device)
    add_custom_command(
        OUTPUT ${driver}
        COMMAND vlink -s -bamigahunk -M${CMAKE_CURRENT_BINARY_DIR}/${name}.map -o ${driver} ${objects}
        DEPENDS ${objects}
        VERBATIM
    )
    add_custom_target(${name}_device ALL DEPENDS ${driver})
endfunction()
