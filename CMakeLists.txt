cmake_minimum_required(VERSION 3.16)

# esp-adf (MP3/AAC, фаза 3). Подключается только если задан ADF_PATH.
if(DEFINED ENV{ADF_PATH})
    include($ENV{ADF_PATH}/CMakeLists.txt)
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(leha_smart_speaker)
