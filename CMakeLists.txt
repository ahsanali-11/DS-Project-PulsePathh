cmake_minimum_required(VERSION 3.16)
project(PulsePath LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SFML_ROOT "D:/tools/SFML-2.5.1" CACHE PATH "SFML 2.5.1 installation folder")
get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
get_filename_component(MINGW_PREFIX "${MINGW_BIN_DIR}" DIRECTORY)
list(APPEND CMAKE_PREFIX_PATH "${SFML_ROOT}" "${MINGW_PREFIX}")

find_package(SFML 2.5.1 EXACT REQUIRED COMPONENTS graphics window system)

if(NOT EXISTS "${CMAKE_CURRENT_BINARY_DIR}/data/map.txt")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/data"
         DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
endif()

add_executable(pulsepath_gui
    main.cpp
    DataStructures.h
    Models.h
    System.h
    FileManager.h
    ui/PulsePathApp.h
)
target_link_libraries(pulsepath_gui PRIVATE
    sfml-graphics
    sfml-window
    sfml-system
)

if(WIN32 AND MINGW)
    set(RUNTIME_DLLS
        "${SFML_ROOT}/bin/sfml-graphics-2.dll"
        "${SFML_ROOT}/bin/sfml-window-2.dll"
        "${SFML_ROOT}/bin/sfml-system-2.dll"
        "${MINGW_BIN_DIR}/libfreetype-6.dll"
        "${MINGW_BIN_DIR}/libbrotlidec.dll"
        "${MINGW_BIN_DIR}/libbrotlicommon.dll"
        "${MINGW_BIN_DIR}/libbz2-1.dll"
        "${MINGW_BIN_DIR}/libharfbuzz-0.dll"
        "${MINGW_BIN_DIR}/libgraphite2.dll"
        "${MINGW_BIN_DIR}/libglib-2.0-0.dll"
        "${MINGW_BIN_DIR}/libiconv-2.dll"
        "${MINGW_BIN_DIR}/libintl-8.dll"
        "${MINGW_BIN_DIR}/libpcre2-8-0.dll"
        "${MINGW_BIN_DIR}/libpng16-16.dll"
        "${MINGW_BIN_DIR}/zlib1.dll"
        "${MINGW_BIN_DIR}/libstdc++-6.dll"
        "${MINGW_BIN_DIR}/libgcc_s_seh-1.dll"
        "${MINGW_BIN_DIR}/libwinpthread-1.dll"
    )
    foreach(RUNTIME_DLL ${RUNTIME_DLLS})
        if(EXISTS "${RUNTIME_DLL}")
            add_custom_command(TARGET pulsepath_gui POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${RUNTIME_DLL}" "$<TARGET_FILE_DIR:pulsepath_gui>"
            )
        endif()
    endforeach()
endif()

enable_testing()
add_executable(pulsepath_tests tests.cpp)
add_test(NAME pulsepath_backend_tests COMMAND pulsepath_tests)
