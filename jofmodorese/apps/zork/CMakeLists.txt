cmake_minimum_required(VERSION 3.20)

project(zork NONE)

# MojoZork by Ryan C. Gordon (zlib license, see LICENSE.txt), from
# https://github.com/icculus/mojozork, commit ff7e0074 (2026-09-14):
# runs Infocom's version 3 games, such as Zork I (sdcard/resources/games)
include(${CMAKE_CURRENT_SOURCE_DIR}/../../libc/program.cmake)

add_program(zork mojozork.c)
