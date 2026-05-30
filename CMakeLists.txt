cmake_minimum_required(VERSION 3.15)
project(LinkAudioClient CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Set Link SDK path
set(LINK_SDK_PATH "${CMAKE_SOURCE_DIR}/link" CACHE PATH "Path to Ableton Link SDK")

if(NOT EXISTS ${LINK_SDK_PATH})
    message(FATAL_ERROR "Link SDK not found at ${LINK_SDK_PATH}. Please clone it from https://github.com/Ableton/link")
endif()

# Configure Ableton Link
include(${LINK_SDK_PATH}/cmake_include/ConfigureAbletonLink.cmake)
ConfigureAbletonLink(${LINK_SDK_PATH})

# Find PortAudio
find_library(PORTAUDIO_LIBRARY NAMES portaudio REQUIRED)
find_path(PORTAUDIO_INCLUDE_DIR NAMES portaudio.h REQUIRED)

# Include directories
include_directories(
    ${PORTAUDIO_INCLUDE_DIR}
)

# Platform-specific settings
if(APPLE)
    find_library(COREAUDIO_LIBRARY CoreAudio REQUIRED)
    find_library(COREFOUNDATION_LIBRARY CoreFoundation REQUIRED)
    set(PLATFORM_LIBS
        ${COREAUDIO_LIBRARY}
        ${COREFOUNDATION_LIBRARY}
    )
elseif(UNIX)
    set(PLATFORM_LIBS pthread m atomic)
elseif(WIN32)
    set(PLATFORM_LIBS ws2_32 winmm iphlpapi)
endif()

# Add executable
add_executable(link_audio_client
    link_audio_client.cpp
)

# Link libraries
target_link_libraries(link_audio_client
    Ableton::Link
    ${PORTAUDIO_LIBRARY}
    ${PLATFORM_LIBS}
)

# Set output directory
set_target_properties(link_audio_client PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

# Installation
install(TARGETS link_audio_client
    RUNTIME DESTINATION bin
)

message(STATUS "")
message(STATUS "=== Link Audio Client Configuration ===")
message(STATUS "PortAudio Library: ${PORTAUDIO_LIBRARY}")
message(STATUS "PortAudio Include: ${PORTAUDIO_INCLUDE_DIR}")
message(STATUS "Link SDK Path: ${LINK_SDK_PATH}")
message(STATUS "Platform: ${CMAKE_SYSTEM_NAME}")
message(STATUS "======================================")
message(STATUS "")
