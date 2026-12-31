# PocketGage: Neo Geo Pocket / Color emulator for the Nokia N-Gage (RACE! core)
#
# Build with the N-Gage toolchain (https://github.com/ngagesdk/ngage-toolchain):
#   cmake -S . -B build -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=<ngage-toolchain>/cmake/ngage-toolchain.cmake \
#     -DSDL3_DIR=<ngage-toolchain>/sdk/extras/lib/cmake/SDL3 \
#     -DCMAKE_BUILD_TYPE=Release
#   cmake --build build
#
# Compiler notes (GCC 4.6, arm-epoc-pe):
#  -fno-reorder-functions is required: without it GCC puts "unlikely" functions
#  in .text.unlikely, which never reaches the E32 .exe (KERN-EXEC 3 on start).
cmake_minimum_required(VERSION 3.21)
project(PocketGage C CXX)

set(SDL_LIB "" CACHE FILEPATH "Optional: static SDL3 library to link instead of the one in the SDK")

# The sound driver (src/np_ngageaudio.cpp) is a corrected copy of the one in SDL3 and is compiled with
# SDL's internal headers: it needs SDL's source tree and the folder where SDL was built for the N-Gage.
set(SDL_TREE "" CACHE PATH "SDL3 source tree (with src/SDL_internal.h)")
set(SDL_BUILD "" CACHE PATH "Folder where that SDL3 was built for the N-Gage (with SDL_build_config.h)")
if(NOT EXISTS "${SDL_TREE}/src/SDL_internal.h")
  message(FATAL_ERROR "Set SDL_TREE to the SDL3 source tree (see README)")
endif()
file(GLOB_RECURSE _cfg "${SDL_BUILD}/*SDL_build_config.h")
if(NOT _cfg)
  message(FATAL_ERROR "Set SDL_BUILD to the folder where SDL3 was built for the N-Gage (see README)")
endif()
list(GET _cfg 0 _cfg)
get_filename_component(_cfg_dir "${_cfg}" DIRECTORY)

find_package(SDL3 REQUIRED)
if(SDL_LIB)
  foreach(_candidate IN ITEMS SDL3::SDL3-static SDL3::SDL3)
    if(TARGET "${_candidate}")
      get_target_property(_alias "${_candidate}" ALIASED_TARGET)
      if(_alias)
        set(_effective "${_alias}")
      else()
        set(_effective "${_candidate}")
      endif()
      get_target_property(_kind "${_effective}" TYPE)
      if(_kind STREQUAL "STATIC_LIBRARY")
        set_target_properties("${_effective}" PROPERTIES IMPORTED_LOCATION "${SDL_LIB}" IMPORTED_LOCATION_RELEASE "${SDL_LIB}")
      endif()
    endif()
  endforeach()
endif()

add_executable(PocketGage
  src/np_main.c src/np_sys.cpp src/main.c src/flash.c src/graphics.c src/ngpBios.c
  src/race-memory.c src/sound.c src/neopopsound.c src/neopop_blip.c src/state.c
  src/tlcs900h.c src/DrZ80_support.c src/np_drz80.c src/Blip_Buffer.c
  src/np_tile_asm.c src/np_scale.c src/np_ngageaudio.cpp)
set_property(TARGET PocketGage PROPERTY C_STANDARD 99)
target_compile_definitions(PocketGage PRIVATE NP_NGAGE=1 DRZ80=1 _MAX_PATH=256)
target_compile_options(PocketGage PRIVATE
  $<$<COMPILE_LANGUAGE:C>:-std=gnu99> $<$<COMPILE_LANGUAGE:C>:-O2> $<$<COMPILE_LANGUAGE:C>:-fno-strict-aliasing>
  $<$<COMPILE_LANGUAGE:C>:-fomit-frame-pointer> $<$<COMPILE_LANGUAGE:C>:-fno-reorder-functions>
  $<$<COMPILE_LANGUAGE:C>:-Wp,-march=armv4> $<$<COMPILE_LANGUAGE:C>:-mtune=arm920t> $<$<COMPILE_LANGUAGE:C>:-fno-common> $<$<COMPILE_LANGUAGE:C>:-fsection-anchors>)
# The CPU core keeps some variables in registers and its busiest functions together, in the order of
# the file (np_main.c with NP_DIAG=1 checks that order when it starts).
set_source_files_properties(src/tlcs900h.c PROPERTIES COMPILE_FLAGS "-fno-section-anchors -fno-toplevel-reorder")
target_include_directories(PocketGage BEFORE PRIVATE "${SDL_TREE}/include" "${SDL_BUILD}/include")
target_include_directories(PocketGage PRIVATE src)

# the options SDL itself used for its N-Gage sound driver, read from its build.ninja
set(_aud_defs USING_GENERATED_CONFIG_H)
set(_aud_incs "${_cfg_dir}" "${SDL_TREE}/src")
if(EXISTS "${SDL_BUILD}/build.ninja")
  file(READ "${SDL_BUILD}/build.ninja" _nin)
  string(REPLACE ";" "" _nin "${_nin}")
  string(FIND "${_nin}" "SDL_ngageaudio.cpp.obj:" _pos)
  if(_pos EQUAL -1)
    string(FIND "${_nin}" "SDL_ngageaudio.cpp.o:" _pos)
  endif()
  if(NOT _pos EQUAL -1)
    string(SUBSTRING "${_nin}" ${_pos} 8000 _nin)
    if(_nin MATCHES "\n  DEFINES = ([^\r\n]*)")
      string(REGEX MATCHALL "-D[A-Za-z_][A-Za-z0-9_]*(=[^\"$ ]*)?" _toks "${CMAKE_MATCH_1}")
      foreach(_t IN LISTS _toks)
        string(SUBSTRING "${_t}" 2 -1 _t)
        list(APPEND _aud_defs "${_t}")
      endforeach()
    endif()
    if(_nin MATCHES "\n  INCLUDES = ([^\r\n]*)")
      string(REPLACE "$:" ":" _line "${CMAKE_MATCH_1}")
      string(REGEX MATCHALL "-I[^ ]+" _toks "${_line}")
      foreach(_t IN LISTS _toks)
        string(SUBSTRING "${_t}" 2 -1 _t)
        if(NOT _t MATCHES "include/build_config$")
          list(APPEND _aud_incs "${_t}")
        endif()
      endforeach()
    endif()
  endif()
endif()
list(REMOVE_DUPLICATES _aud_defs)
list(REMOVE_DUPLICATES _aud_incs)
set_source_files_properties(src/np_ngageaudio.cpp PROPERTIES
  INCLUDE_DIRECTORIES "${_aud_incs}" COMPILE_DEFINITIONS "${_aud_defs}")

target_link_libraries(PocketGage PRIVATE SDL3::SDL3 hal)

if(NGAGESDK)
  # UID3 of the .exe 0xE124C601 (the menu launcher PocketGage.app uses 0xE124C600)
  target_link_options(PocketGage PRIVATE
    "SHELL:-s UID1=0x1000007a" "SHELL:-s UID2=0x100039ce" "SHELL:-s UID3=0xE124C601")
endif()
