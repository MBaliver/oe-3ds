# oe-3ds: Open Elysium for the New Nintendo 3DS, the console's own game as a mod of it (README.md).
# Builds Open Elysium's 3DS program with src/ compiled into its client and GameUI, and puts the folder for the SD card
# beside it: out/open-elysium.cia, out/open-elysium.cci and out/sdcard/open-elysium/n3ds/.
cmake_minimum_required(VERSION 3.28)
project(oe-3ds NONE)

set(OPEN_ELYSIUM "${CMAKE_SOURCE_DIR}/external/open-elysium" CACHE PATH "Open Elysium's source, a checkout")
set(OPEN_ELYSIUM_BUILD "${CMAKE_BINARY_DIR}/open-elysium" CACHE PATH "Where Open Elysium is built")
set(ELYSIUM_MAKEROM "" CACHE FILEPATH "makerom (github.com/3DSGuy/Project_CTR), when it is not on the PATH")
if(NOT EXISTS "${OPEN_ELYSIUM}/cmake/toolchains/clang-n3ds.cmake")
  message(FATAL_ERROR "No Open Elysium with the 3DS platform in '${OPEN_ELYSIUM}' (its source is not public): set OPEN_ELYSIUM to a checkout")
endif()

set(_game n3ds)   # mod/ on the card, sdmc:/open-elysium/n3ds: the folder the program starts (-game)
set(_args "-DCMAKE_TOOLCHAIN_FILE=${OPEN_ELYSIUM}/cmake/toolchains/clang-n3ds.cmake" -DCMAKE_BUILD_TYPE=Release
  "-DELYSIUM_MOD=${CMAKE_SOURCE_DIR}" -DELYSIUM_N3DS_GAME=${_game})
if(ELYSIUM_MAKEROM)
  list(APPEND _args "-DELYSIUM_MAKEROM=${ELYSIUM_MAKEROM}")
endif()

# Open Elysium's CMake takes itself for the top project (CMAKE_SOURCE_DIR), so it is configured as a project of its own
include(ExternalProject)
set(_out "${CMAKE_BINARY_DIR}/out")
ExternalProject_Add(open-elysium
  SOURCE_DIR "${OPEN_ELYSIUM}"
  BINARY_DIR "${OPEN_ELYSIUM_BUILD}"
  CMAKE_GENERATOR Ninja
  CMAKE_ARGS ${_args}
  BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target n3ds
  BUILD_ALWAYS ON
  USES_TERMINAL_BUILD ON
  INSTALL_COMMAND "${CMAKE_COMMAND}" -E make_directory "${_out}"
  COMMAND "${CMAKE_COMMAND}" -E copy <BINARY_DIR>/n3ds/open-elysium.cia <BINARY_DIR>/n3ds/open-elysium.cci "${_out}"
  COMMAND "${CMAKE_COMMAND}" -E rm -rf "${_out}/sdcard/open-elysium/${_game}"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_SOURCE_DIR}/mod" "${_out}/sdcard/open-elysium/${_game}")
