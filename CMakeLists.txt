cmake_minimum_required(VERSION 3.16)
# PlatformIO treats src/ as the main component on its own. A plain idf.py
# build -- the only way the ESP32-P4 (CrowPanel Advanced 5" P4) is built --
# has to be told; S3 PlatformIO builds never reach this branch.
if("${IDF_TARGET}" STREQUAL "esp32p4" OR "$ENV{IDF_TARGET}" STREQUAL "esp32p4")
    set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/src")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(dune-weaver-touch)
