cmake_minimum_required(VERSION 3.16)

# Release builds pass the tag (without leading "v") via SG_VERSION.
# Local builds fall back to `git describe`.
if(DEFINED ENV{SG_VERSION})
    set(PROJECT_VER "$ENV{SG_VERSION}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(smartgarden)
