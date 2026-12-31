cmake_minimum_required(VERSION 3.20)

project(vga NONE)

include(${CMAKE_CURRENT_SOURCE_DIR}/../driver.cmake)

add_driver(vga vga.c vga_card.asm)
