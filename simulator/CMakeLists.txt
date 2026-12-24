# Flight Radar simulator: the firmware UI on a PC (SDL2) or in the browser
# (Emscripten). See simulator/README.md.

cmake_minimum_required(VERSION 3.16)
project(flight_radar_sim C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(FIRMWARE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware)

# LVGL, same version as the firmware (lib_deps in firmware/platformio.ini).
include(FetchContent)
FetchContent_Declare(lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG v8.4.0
  GIT_SHALLOW TRUE)
FetchContent_GetProperties(lvgl)
if(NOT lvgl_POPULATED)
  FetchContent_Populate(lvgl)
endif()

# ArduinoJson for the aircraft parser, same major version as the firmware.
# Header only, no Arduino needed.
FetchContent_Declare(arduinojson
  GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git
  GIT_TAG v7.4.3
  GIT_SHALLOW TRUE)
FetchContent_GetProperties(arduinojson)
if(NOT arduinojson_POPULATED)
  FetchContent_Populate(arduinojson)
endif()

file(GLOB_RECURSE LVGL_SOURCES ${lvgl_SOURCE_DIR}/src/*.c)
file(GLOB FONT_SOURCES ${FIRMWARE_DIR}/src/ui/fonts/*.c)

# UI files that run in the simulator. They must not use Arduino.
set(UI_SOURCES
  ${FIRMWARE_DIR}/src/ui/clock_screen.cpp
  ${FIRMWARE_DIR}/src/ui/detail_card.cpp
  ${FIRMWARE_DIR}/src/ui/icons.cpp
  ${FIRMWARE_DIR}/src/ui/list_screen.cpp
  ${FIRMWARE_DIR}/src/ui/navigation.cpp
  ${FIRMWARE_DIR}/src/ui/profile_qr.cpp
  ${FIRMWARE_DIR}/src/ui/radar_notice.cpp
  ${FIRMWARE_DIR}/src/ui/radar_screen.cpp
  ${FIRMWARE_DIR}/src/ui/settings_screen.cpp
  ${FIRMWARE_DIR}/src/ui/setup_screen.cpp
  ${FIRMWARE_DIR}/src/ui/status_screen.cpp
  ${FIRMWARE_DIR}/src/ui/version_page.cpp
  ${FIRMWARE_DIR}/src/ui/weather_screen.cpp)

# Data files without Arduino that the simulator uses: the aircraft parser
# for the fake aircraft source (recording of real data, issue #13) and the
# Wi-Fi manager with a simulated router for the status screens (#79).
set(DATA_SOURCES
  ${FIRMWARE_DIR}/src/data/aircraft_parser.cpp
  ${FIRMWARE_DIR}/src/data/wifi_manager.cpp)

add_executable(simulator main.cpp ${UI_SOURCES} ${DATA_SOURCES} ${FONT_SOURCES} ${LVGL_SOURCES})

target_include_directories(simulator PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}      # lv_conf.h for the simulator
  ${FIRMWARE_DIR}/src
  ${arduinojson_SOURCE_DIR}/src
  ${lvgl_SOURCE_DIR}
  ${lvgl_SOURCE_DIR}/..)
target_compile_definitions(simulator PRIVATE LV_CONF_INCLUDE_SIMPLE LV_LVGL_H_INCLUDE_SIMPLE)

if(EMSCRIPTEN)
  set(SDL_FLAGS "-sUSE_SDL=2")
  target_compile_options(simulator PRIVATE ${SDL_FLAGS})
  target_link_options(simulator PRIVATE ${SDL_FLAGS}
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=33554432
    # shell.html passes live aircraft data to sim_live_data() (#127).
    -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_sim_live_data,_sim_use_recording,_sim_router,_sim_setup_done,_sim_update,_sim_no_aircraft,_sim_location_estimated,_sim_data,_sim_time
    -sEXPORTED_RUNTIME_METHODS=stringToUTF8,lengthBytesUTF8
    --shell-file ${CMAKE_CURRENT_SOURCE_DIR}/shell.html)
  set_target_properties(simulator PROPERTIES OUTPUT_NAME index SUFFIX ".html")
else()
  find_package(SDL2 REQUIRED)
  target_link_libraries(simulator PRIVATE SDL2::SDL2)
endif()
