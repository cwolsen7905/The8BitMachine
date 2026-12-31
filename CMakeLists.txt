cmake_minimum_required(VERSION 3.20)
project(the-8-bit-machine VERSION 0.36.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# SDL2  (install via: brew install sdl2)
# ---------------------------------------------------------------------------
if(APPLE)
    # Support both Apple Silicon (/opt/homebrew) and Intel (/usr/local) Macs
    execute_process(
        COMMAND brew --prefix sdl2
        OUTPUT_VARIABLE SDL2_BREW_PREFIX
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(SDL2_BREW_PREFIX)
        list(APPEND CMAKE_PREFIX_PATH "${SDL2_BREW_PREFIX}")
    endif()
endif()

find_package(SDL2 REQUIRED)

# ---------------------------------------------------------------------------
# SDL2_image  (install via: brew install sdl2_image)
# ---------------------------------------------------------------------------
if(APPLE)
    execute_process(
        COMMAND brew --prefix sdl2_image
        OUTPUT_VARIABLE SDL2_IMAGE_BREW_PREFIX
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(SDL2_IMAGE_BREW_PREFIX)
        list(APPEND CMAKE_PREFIX_PATH "${SDL2_IMAGE_BREW_PREFIX}")
    endif()
endif()
find_package(SDL2_image REQUIRED)

# ---------------------------------------------------------------------------
# OpenGL
# ---------------------------------------------------------------------------
find_package(OpenGL REQUIRED)

# ---------------------------------------------------------------------------
# Dear ImGui  (fetched at configure time)
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.6-docking
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

# ---------------------------------------------------------------------------
# nlohmann/json  (header-only; fetched at configure time)
# ---------------------------------------------------------------------------
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# ---------------------------------------------------------------------------
# nativefiledialog-extended  (cross-platform file dialogs; fetched at configure time)
# ---------------------------------------------------------------------------
FetchContent_Declare(
    nfd
    GIT_REPOSITORY https://github.com/btzy/nativefiledialog-extended.git
    GIT_TAG        v1.2.1
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nfd)

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_lib PUBLIC SDL2::SDL2 OpenGL::GL)

if(APPLE)
    target_compile_definitions(imgui_lib PUBLIC GL_SILENCE_DEPRECATION)
endif()

# ---------------------------------------------------------------------------
# Main executable
# ---------------------------------------------------------------------------
set(SOURCES
    src/main.cpp
    src/gui/Application.cpp
    src/gui/ui/Theme.cpp
    src/gui/Application_Shell.cpp
    src/gui/Application_Machines.cpp
    src/gui/Application_Desk.cpp
    src/gui/Application_CommandCenter.cpp
    src/gui/Application_Debugger.cpp
    src/gui/Application_Designer.cpp
    src/gui/Application_Presets.cpp
    src/emulator/core/Bus.cpp
    src/emulator/core/Machine.cpp
    src/emulator/cpu/CPU6502Base.cpp
    src/emulator/cpu/CPU6510.cpp
    src/emulator/cpu/CPU8502.cpp
    src/emulator/cpu/CPU65C02.cpp
    src/emulator/cpu/CPUZ80.cpp
    src/emulator/cpu/Disassembler.cpp
    src/emulator/devices/BankedMemory.cpp
    src/emulator/devices/BankController.cpp
    src/emulator/devices/C64IOSpace.cpp
    src/emulator/devices/BankSelectPort.cpp
    src/emulator/devices/SwitchableRegion.cpp
    src/emulator/devices/MatrixKeyMapper.cpp
    src/emulator/devices/VIC6560.cpp
    src/emulator/devices/VIA6522.cpp
    src/emulator/devices/PIA6520.cpp
    src/emulator/devices/PETVideo.cpp
    src/emulator/devices/AppleIIMemory.cpp
    src/emulator/devices/CIA6526.cpp
    src/emulator/devices/D64Image.cpp
    src/emulator/devices/EpyxFastLoad.cpp
    src/emulator/devices/T64Image.cpp
    src/emulator/devices/Drive1541.cpp
    src/emulator/devices/ULA.cpp
    src/emulator/devices/AppleIIVideo.cpp
    src/emulator/devices/AppleIIIO.cpp
    src/emulator/devices/DiskII.cpp
    src/emulator/devices/Memory.cpp
    src/emulator/devices/ROM.cpp
    src/emulator/devices/SID6581.cpp
    src/emulator/devices/VIC6566.cpp
)

list(APPEND SOURCES src/gui/FileDialog.cpp src/gui/RomFinder.cpp)

if(APPLE)
    add_executable(${PROJECT_NAME} MACOSX_BUNDLE ${SOURCES})
    set_target_properties(${PROJECT_NAME} PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST           "${CMAKE_SOURCE_DIR}/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME          "The 8-Bit Machine"
        MACOSX_BUNDLE_GUI_IDENTIFIER       "com.the8bitmachine.app"
        MACOSX_BUNDLE_BUNDLE_VERSION       "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
elseif(WIN32)
    add_executable(${PROJECT_NAME} WIN32 ${SOURCES})
else()
    add_executable(${PROJECT_NAME} ${SOURCES})
endif()
target_include_directories(${PROJECT_NAME} PRIVATE src)
target_compile_definitions(${PROJECT_NAME} PRIVATE T8BM_VERSION="v${PROJECT_VERSION}")
target_link_libraries(${PROJECT_NAME} PRIVATE imgui_lib SDL2::SDL2main SDL2::SDL2 SDL2_image::SDL2_image OpenGL::GL nlohmann_json::nlohmann_json nfd)

# Enable a useful warning set on our own sources only (vendored imgui/nfd build
# with their upstream defaults).
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4)
else()
    # -Wno-missing-field-initializers: several result structs intentionally rely
    # on default member initializers (e.g. MachineConfigResult), so partial
    # brace-init is by design rather than an oversight.
    target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -Wno-missing-field-initializers)
endif()

if(APPLE)
    target_compile_definitions(${PROJECT_NAME} PRIVATE GL_SILENCE_DEPRECATION)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        "-framework Cocoa"
        "-framework IOKit"
        "-framework CoreVideo"
    )
endif()

# ---------------------------------------------------------------------------
# ROM assembly target  (requires cc65: brew install cc65)
#   cmake --build build --target roms
# ---------------------------------------------------------------------------
find_program(CA65_EXE ca65)
find_program(LD65_EXE ld65)

# ---------------------------------------------------------------------------
# Copy runtime resources next to the executable (or into the bundle on macOS)
# ---------------------------------------------------------------------------
if(APPLE)
    set(RESOURCE_DIR "$<TARGET_BUNDLE_CONTENT_DIR:${PROJECT_NAME}>/Resources")
else()
    set(RESOURCE_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
endif()

add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/presets" "${RESOURCE_DIR}/presets"
    COMMENT "Copying presets/ to resources"
)
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets" "${RESOURCE_DIR}/assets"
    COMMENT "Copying assets/ to resources"
)

set(ROM_PRGS)

# ---------------------------------------------------------------------------
# 6502 ROMs  (ca65 + ld65)
# ---------------------------------------------------------------------------
if(CA65_EXE AND LD65_EXE)
    file(GLOB ROM_SOURCES_6502 "${CMAKE_SOURCE_DIR}/roms/6502/*.s")

    foreach(ASM_SRC ${ROM_SOURCES_6502})
        get_filename_component(BASE ${ASM_SRC} NAME_WE)
        set(ROM_CFG "${CMAKE_SOURCE_DIR}/roms/6502/${BASE}.cfg")

        if(NOT EXISTS "${ROM_CFG}")
            continue()
        endif()

        set(ROM_OBJ "${CMAKE_BINARY_DIR}/roms/6502/${BASE}.o")
        set(ROM_RAW "${CMAKE_BINARY_DIR}/roms/6502/${BASE}.raw")
        set(ROM_PRG "${CMAKE_SOURCE_DIR}/roms/6502/${BASE}.prg")

        add_custom_command(
            OUTPUT  "${ROM_PRG}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/roms/6502"
            COMMAND ${CA65_EXE} -o "${ROM_OBJ}" "${ASM_SRC}"
            COMMAND ${LD65_EXE} -C "${ROM_CFG}" -o "${ROM_RAW}" "${ROM_OBJ}"
            COMMAND python3 "${CMAKE_SOURCE_DIR}/cmake/prepend_prg.py" "00" "02" "${ROM_RAW}" "${ROM_PRG}"
            DEPENDS "${ASM_SRC}" "${ROM_CFG}"
            COMMENT "Assembling 6502/${BASE}.s"
        )

        list(APPEND ROM_PRGS "${ROM_PRG}")
    endforeach()
else()
    message(STATUS "ca65/ld65 not found — 6502 ROMs will not be assembled (brew install cc65)")
endif()

# ---------------------------------------------------------------------------
# Z80 ROMs  (z80asm)
# ---------------------------------------------------------------------------
find_program(Z80ASM_EXE z80asm)

if(Z80ASM_EXE)
    file(GLOB ROM_SOURCES_Z80 "${CMAKE_SOURCE_DIR}/roms/z80/*.s")

    foreach(ASM_SRC ${ROM_SOURCES_Z80})
        get_filename_component(BASE ${ASM_SRC} NAME_WE)
        set(ROM_BIN "${CMAKE_BINARY_DIR}/roms/z80/${BASE}.bin")
        set(ROM_PRG "${CMAKE_SOURCE_DIR}/roms/z80/${BASE}.prg")

        add_custom_command(
            OUTPUT  "${ROM_PRG}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/roms/z80"
            COMMAND ${Z80ASM_EXE} -o "${ROM_BIN}" "${ASM_SRC}"
            COMMAND python3 "${CMAKE_SOURCE_DIR}/cmake/prepend_prg.py" "00" "00" "${ROM_BIN}" "${ROM_PRG}"
            DEPENDS "${ASM_SRC}"
            COMMENT "Assembling z80/${BASE}.s"
        )

        list(APPEND ROM_PRGS "${ROM_PRG}")
    endforeach()
else()
    message(STATUS "z80asm not found — Z80 ROMs will not be assembled (brew install z80asm)")
endif()

add_custom_target(roms DEPENDS ${ROM_PRGS}
    COMMENT "All ROMs assembled"
)

# ---------------------------------------------------------------------------
# macOS: carry SDL and everything it needs inside the .app
# ---------------------------------------------------------------------------
if(APPLE)
    option(T8BM_BUNDLE_LIBS "Copy the libraries the app uses into the .app" ON)
    if(T8BM_BUNDLE_LIBS)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                -DAPP=$<TARGET_BUNDLE_DIR:${PROJECT_NAME}>
                -DSDL2_LIB=$<TARGET_FILE:SDL2::SDL2>
                -P ${CMAKE_SOURCE_DIR}/cmake/BundleMacLibs.cmake
            COMMENT "Bundling libraries"
            VERBATIM)
    endif()
endif()

# ---------------------------------------------------------------------------
# Headless tools and tests  (cmake -DT8BM_BUILD_TESTS=ON)
# ---------------------------------------------------------------------------
option(T8BM_BUILD_TESTS "Build the headless boot harness and unit tests" OFF)
if(T8BM_BUILD_TESTS)
    enable_testing()
    set(CORE_SOURCES ${SOURCES})
    list(FILTER CORE_SOURCES INCLUDE REGEX "src/emulator/|src/gui/ui/")
    add_library(t8bm_core STATIC ${CORE_SOURCES})
    target_include_directories(t8bm_core PUBLIC src)
    target_link_libraries(t8bm_core PUBLIC imgui_lib SDL2::SDL2 OpenGL::GL nlohmann_json::nlohmann_json)
    add_executable(boot_shot tests/boot_shot.cpp)
    target_link_libraries(boot_shot PRIVATE t8bm_core)
    add_executable(unit_tests tests/unit_tests.cpp)
    target_link_libraries(unit_tests PRIVATE t8bm_core)
    # These have a plain main(); without this, SDL.h renames it on Windows.
    target_compile_definitions(boot_shot  PRIVATE SDL_MAIN_HANDLED)
    target_compile_definitions(unit_tests PRIVATE SDL_MAIN_HANDLED)
    add_test(NAME unit_tests COMMAND unit_tests)
endif()
