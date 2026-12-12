# HomeDeck firmware for the Guition JC1060F570C (ESP32-S31, 7" 1024x600 RGB, GT911, ES8389).
# Needs ESP-IDF 6.1 with the esp32s31 target. First time:
#   idf.py set-target esp32s31
#   idf.py bmgr -b jc1060f570c        (generates the board code from guition/guition_boards)
#   idf.py menuconfig                 (HomeDeck: Wi-Fi, location, calendar, Home Assistant)
#   idf.py build flash monitor
cmake_minimum_required(VERSION 3.22)
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/components/gen_bmgr_codes/board_manager.defaults")
    list(APPEND SDKCONFIG_DEFAULTS "components/gen_bmgr_codes/board_manager.defaults")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(homedeck)
