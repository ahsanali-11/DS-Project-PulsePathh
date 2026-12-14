cmake_minimum_required(VERSION 3.16)
project(PulsePath LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/data"
     DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")

find_package(SFML 3 QUIET COMPONENTS Graphics Window System)
if(NOT SFML_FOUND)
    message(FATAL_ERROR
        "SFML 3 was not found. Install it and ensure CMake can locate SFMLConfig.cmake.")
endif()

add_executable(pulsepath_gui
    main_gui.cpp
    DataStructures.h
    Helpers.h
    Models.h
    Dispatcher.h
    FileManager.h
    ui/PulsePathApp.h
)
target_link_libraries(pulsepath_gui PRIVATE
    SFML::Graphics
    SFML::Window
    SFML::System
)
