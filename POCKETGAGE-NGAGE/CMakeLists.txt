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
  src/tlcs900h.c src/DrZ80_support.c src/np_drz80.c src/Blip_Buffer.c)
set_property(TARGET PocketGage PROPERTY C_STANDARD 99)
target_compile_definitions(PocketGage PRIVATE NP_NGAGE=1 DRZ80=1 _MAX_PATH=256)
target_compile_options(PocketGage PRIVATE
  $<$<COMPILE_LANGUAGE:C>:-std=gnu99> $<$<COMPILE_LANGUAGE:C>:-O2> $<$<COMPILE_LANGUAGE:C>:-fno-strict-aliasing>
  $<$<COMPILE_LANGUAGE:C>:-fomit-frame-pointer> $<$<COMPILE_LANGUAGE:C>:-fno-reorder-functions>
  $<$<COMPILE_LANGUAGE:C>:-mtune=arm920t> $<$<COMPILE_LANGUAGE:C>:-fno-common> $<$<COMPILE_LANGUAGE:C>:-fsection-anchors>)
target_include_directories(PocketGage PRIVATE src)
target_link_libraries(PocketGage PRIVATE SDL3::SDL3 hal)

if(NGAGESDK)
  # UID3 of the .exe 0xE124C601 (the menu launcher PocketGage.app uses 0xE124C600)
  target_link_options(PocketGage PRIVATE
    "SHELL:-s UID1=0x1000007a" "SHELL:-s UID2=0x100039ce" "SHELL:-s UID3=0xE124C601")
endif()
