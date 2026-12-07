# Host unit tests for the hardware independent logic (components/sg_core).
# Runs on the ESP-IDF linux target, no ESP32 needed:
#   idf.py --preview set-target linux && idf.py build && ./build/sg_host_test.elf
cmake_minimum_required(VERSION 3.22)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
set(COMPONENTS main)
project(sg_host_test)
