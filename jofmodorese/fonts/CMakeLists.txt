cmake_minimum_required(VERSION 3.20)

project(fonts NONE)

# font6x10.i -> 6x10.font, as the driver takes it (VgaFont in include/vga_device.h)
set(font_files)
foreach(size 4x8 4x10 6x8 6x10)
    set(source ${CMAKE_CURRENT_SOURCE_DIR}/font${size}.i)
    set(font ${CMAKE_CURRENT_BINARY_DIR}/${size}.font)
    add_custom_command(
        OUTPUT ${font}
        COMMAND vasmm68k_mot -quiet -Fbin -o ${font} ${source}
        DEPENDS ${source}
        VERBATIM
    )
    list(APPEND font_files ${font})
endforeach()
add_custom_target(fonts ALL DEPENDS ${font_files})
