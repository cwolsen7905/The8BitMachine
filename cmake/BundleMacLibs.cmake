# Copies every non-system library the app needs into its bundle, so it runs on
# a Mac without Homebrew. Run after linking:
#   cmake -DAPP=<path to .app> -DSDL2_LIB=<libSDL2 dylib> -P BundleMacLibs.cmake
include(BundleUtilities)
set(BU_CHMOD_BUNDLE_ITEMS ON)

set(frameworks "${APP}/Contents/Frameworks")
file(MAKE_DIRECTORY "${frameworks}")
set(extra "")

# Homebrew's SDL2 is sdl2-compat, which opens SDL3 by name when it starts. No
# tool can see that dependency, so it is copied by hand. sdl2-compat looks for
# libSDL3.dylib beside itself.
file(STRINGS "${SDL2_LIB}" wants_sdl3 REGEX "Failed loading SDL3" LIMIT_COUNT 1)
if(wants_sdl3)
    find_library(SDL3_LIB NAMES SDL3 HINTS /opt/homebrew/opt/sdl3/lib /usr/local/opt/sdl3/lib)
    if(NOT SDL3_LIB)
        message(FATAL_ERROR "This SDL2 needs SDL3, which was not found. Try: brew install sdl3")
    endif()
    file(REAL_PATH "${SDL3_LIB}" sdl3_real)
    configure_file("${sdl3_real}" "${frameworks}/libSDL3.dylib" COPYONLY)
    file(CHMOD "${frameworks}/libSDL3.dylib" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ WORLD_READ)
    list(APPEND extra "${frameworks}/libSDL3.dylib")
endif()

get_filename_component(sdl2_dir "${SDL2_LIB}" DIRECTORY)
fixup_bundle("${APP}" "${extra}" "${sdl2_dir};/opt/homebrew/lib;/usr/local/lib")

# Changing a library's paths breaks its signature, and macOS won't load it
# without one.
file(GLOB libs "${frameworks}/*.dylib")
execute_process(COMMAND codesign --force --sign - ${libs} COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET)
execute_process(COMMAND codesign --force --sign - "${APP}" COMMAND_ERROR_IS_FATAL ANY ERROR_QUIET)
