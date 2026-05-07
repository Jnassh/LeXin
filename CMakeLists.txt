# For more information about build system see
# https://docs.espressif.com/projects/esp-idf/en/latest/api-guides/build-system.html
# The following five lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.10)

# ESP-IDF 6.0 with the bundled CMake 4.0.3 can require this utility target
# marker to exist before esptool_py registers gen_project_binary.
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/CMakeFiles")
file(WRITE "${CMAKE_BINARY_DIR}/CMakeFiles/gen_project_binary" "")

if(DEFINED ENV{ECHOMATE_ESP_WHO_PATH})
    file(TO_CMAKE_PATH "$ENV{ECHOMATE_ESP_WHO_PATH}" ECHOMATE_ESP_WHO_PATH)
    if(EXISTS "${ECHOMATE_ESP_WHO_PATH}/components")
        list(APPEND EXTRA_COMPONENT_DIRS "${ECHOMATE_ESP_WHO_PATH}/components")
        message(STATUS "EchoMate: ESP-WHO components enabled from ${ECHOMATE_ESP_WHO_PATH}/components")
    else()
        message(WARNING "EchoMate: ECHOMATE_ESP_WHO_PATH is set but components directory was not found: ${ECHOMATE_ESP_WHO_PATH}")
    endif()
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(EchoMate)
