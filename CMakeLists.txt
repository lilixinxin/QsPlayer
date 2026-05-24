cmake_minimum_required(VERSION 3.20)

project(QtFfmpegPlayer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(FFMPEG QUIET IMPORTED_TARGET
        libavformat
        libavcodec
        libavutil
        libswscale
        libswresample
    )
endif()

if(NOT FFMPEG_FOUND)
    find_path(AVFORMAT_INCLUDE_DIR libavformat/avformat.h)
    find_library(AVFORMAT_LIBRARY avformat)
    find_library(AVCODEC_LIBRARY avcodec)
    find_library(AVUTIL_LIBRARY avutil)
    find_library(SWSCALE_LIBRARY swscale)
    find_library(SWRESAMPLE_LIBRARY swresample)

    if(NOT AVFORMAT_INCLUDE_DIR OR NOT AVFORMAT_LIBRARY OR NOT AVCODEC_LIBRARY OR
       NOT AVUTIL_LIBRARY OR NOT SWSCALE_LIBRARY OR NOT SWRESAMPLE_LIBRARY)
        message(FATAL_ERROR
            "FFmpeg libraries were not found. Install FFmpeg development files, "
            "or set CMAKE_PREFIX_PATH / CMAKE_INCLUDE_PATH / CMAKE_LIBRARY_PATH.")
    endif()
endif()

add_executable(QtFfmpegPlayer
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/ffmpegdecoder.cpp
    src/ffmpegdecoder.h
)

target_link_libraries(QtFfmpegPlayer PRIVATE
    Qt6::Widgets
    Qt6::Multimedia
)

if(FFMPEG_FOUND)
    target_link_libraries(QtFfmpegPlayer PRIVATE PkgConfig::FFMPEG)
else()
    target_include_directories(QtFfmpegPlayer PRIVATE ${AVFORMAT_INCLUDE_DIR})
    target_link_libraries(QtFfmpegPlayer PRIVATE
        ${AVFORMAT_LIBRARY}
        ${AVCODEC_LIBRARY}
        ${AVUTIL_LIBRARY}
        ${SWSCALE_LIBRARY}
        ${SWRESAMPLE_LIBRARY}
    )
endif()

install(TARGETS QtFfmpegPlayer
    RUNTIME DESTINATION bin
)
