cmake_minimum_required(VERSION 3.20)
project(emuse C)

# Generate compile_commands.json for VS Code / Clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_C_STANDARD 11)

add_compile_definitions(_XOPEN_SOURCE=600)

add_compile_options(
    -Wunused-value
    -Werror=return-type
    -Werror
)

# 1. SDL3 Setup
# Ensure SDL3 is installed on your system (via brew, apt, or vcpkg)
find_package(SDL3 REQUIRED)

# 2. VASM / VLINK Integration
# This assumes 'vasmm68k_mot' and 'vlink' are in your PATH.
# The BIOS is assembled to an object file and linked with vlink into a
# raw binary (.bin) for the emulator to load into its RAM buffer.
set(ASM_SRC "${CMAKE_CURRENT_SOURCE_DIR}/jofmodorese/bios/bios.asm")
set(ASM_OBJ "${CMAKE_CURRENT_BINARY_DIR}/bios.o")
set(ASM_BIN "${CMAKE_CURRENT_BINARY_DIR}/bios.bin")
set(ASM_SYM "${CMAKE_CURRENT_BINARY_DIR}/bios.sym")
set(ASM_MAP "${CMAKE_CURRENT_BINARY_DIR}/bios.map")
set(ASM_LD  "${CMAKE_CURRENT_SOURCE_DIR}/jofmodorese/bios/bios.ld")

if(NOT DEFINED GFXENABLED)
    set(GFXENABLED 0)
endif()
message(STATUS "GFXENABLED=${GFXENABLED}")

add_custom_command(
    OUTPUT ${ASM_OBJ}
    COMMAND vasmm68k_mot -ignore-mult-inc -Fvobj -nosym -no-opt -spaces -DGFXENABLED=${GFXENABLED} -Iinclude -Idos -L ${ASM_SYM} ${ASM_SRC} -o ${ASM_OBJ}
    DEPENDS ${ASM_SRC}
    COMMENT "Assembling 68k boot code with vasm"
)

add_custom_command(
    OUTPUT ${ASM_BIN}
    COMMAND vlink -brawbin1 -T ${ASM_LD} -M${ASM_MAP} -o ${ASM_BIN} ${ASM_OBJ}
    DEPENDS ${ASM_OBJ} ${ASM_LD}
    COMMENT "Linking 68k boot code with vlink"
)

# Create a target for the binary so it builds automatically
add_custom_target(generate_boot_code DEPENDS ${ASM_BIN})

set(ROM_BIN ${CMAKE_BINARY_DIR}/bios.bin)
set(ROM_ODD ${CMAKE_BINARY_DIR}/bios_odd.bin)
set(ROM_EVEN ${CMAKE_BINARY_DIR}/bios_even.bin)

add_custom_command(
    OUTPUT ${ROM_EVEN} ${ROM_ODD}
    COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/split_rom.py
            ${ROM_BIN}
            ${ROM_EVEN}
            ${ROM_ODD}
    DEPENDS ${ROM_BIN}
    COMMENT "Splitting ROM into HI/LO images"
)

add_custom_target(split_rom ALL
    DEPENDS ${ROM_EVEN} ${ROM_ODD}
)

# 3. Executable Setup
file(GLOB_RECURSE SOURCES "emu/src/*.c")

list(REMOVE_ITEM SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/emu/src/exetest.c"
)

add_executable(${PROJECT_NAME} ${SOURCES})
add_dependencies(${PROJECT_NAME} generate_boot_code)

# 4. Includes & Linking
target_include_directories(${PROJECT_NAME} PRIVATE 
    "${CMAKE_CURRENT_SOURCE_DIR}/emu/include"
)

target_link_libraries(${PROJECT_NAME} PRIVATE m SDL3::SDL3)

# Define the path to the boot bin so the C code knows where to find it
target_compile_definitions(${PROJECT_NAME} PRIVATE 
    BOOT_BIN_PATH="${ASM_BIN}"
)

# Optimize the emulator, unless a build type (e.g. Debug) is chosen. Only for
# this target: the 68k code is built by vbcc and vasm, with their own flags
if(NOT CMAKE_BUILD_TYPE)
    target_compile_options(${PROJECT_NAME} PRIVATE -O2)
endif()

add_subdirectory(jofmodorese/apps/edit edit)
add_subdirectory(jofmodorese/legacy/edit legacy_edit)
add_subdirectory(jofmodorese/kernel kernel)
add_subdirectory(jofmodorese/apps/hello hello)
add_subdirectory(jofmodorese/apps/basic basic)
add_subdirectory(jofmodorese/apps/zork zork)
add_subdirectory(jofmodorese/apps/rx rx)
add_subdirectory(jofmodorese/apps/screen screen)
add_subdirectory(jofmodorese/apps/snake snake)
add_subdirectory(jofmodorese/apps/view view)
add_subdirectory(jofmodorese/drivers/vga vga)
add_subdirectory(jofmodorese/fonts fonts)
