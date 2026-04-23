cmake_minimum_required(VERSION 3.15)

project(deadlock-safe-mutex)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(PLATFORM_LINUX OFF)
    set(PLATFORM_WINDOWS ON)
    message(STATUS "Configuring for Windows")
else()
    message(WARNING "Unsupported platform")
endif()

file(GLOB_RECURSE SOURCES 
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} PREFIX sources FILES ${SOURCES})

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_executable(${PROJECT_NAME}
    ${SOURCES}
)

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ${PROJECT_NAME})

