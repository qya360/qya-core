cmake_minimum_required(VERSION 3.24)
project(qya_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(MSVC)
    add_compile_options(/utf-8 /W4 /permissive- /Zc:__cplusplus /external:anglebrackets /external:W0)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
endif()

function(qya_add_core_dll target output_name)
    add_library(${target} SHARED ${ARGN})
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${output_name}")
    target_include_directories(${target} PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )
    target_compile_features(${target} PUBLIC cxx_std_17)
endfunction()

file(GLOB QYA_CORE_BASE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/base/*.cpp")
qya_add_core_dll(qya_core_base "QYaCore.Base" ${QYA_CORE_BASE_SOURCES})

file(GLOB QYA_CORE_SETTINGS_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/settings/*.cpp")
qya_add_core_dll(qya_core_settings "QYaCore.Settings" ${QYA_CORE_SETTINGS_SOURCES})
target_link_libraries(qya_core_settings PUBLIC qya_core_base)

file(GLOB QYA_CORE_DESKTOP_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/desktop/*.cpp")
qya_add_core_dll(qya_core_desktop "QYaCore.Desktop" ${QYA_CORE_DESKTOP_SOURCES})
target_link_libraries(qya_core_desktop PUBLIC qya_core_base qya_core_settings)

file(GLOB QYA_CORE_CATEGORY_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/category/*.cpp")
qya_add_core_dll(qya_core_category "QYaCore.Category" ${QYA_CORE_CATEGORY_SOURCES})
target_link_libraries(qya_core_category PUBLIC qya_core_base qya_core_desktop)

file(GLOB QYA_CORE_SEARCH_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/search/*.cpp")
qya_add_core_dll(qya_core_search "QYaCore.Search" ${QYA_CORE_SEARCH_SOURCES})
target_link_libraries(qya_core_search PUBLIC qya_core_base qya_core_desktop)

file(GLOB QYA_CORE_NOTES_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/notes/*.cpp")
qya_add_core_dll(qya_core_notes "QYaCore.Notes" ${QYA_CORE_NOTES_SOURCES})
target_link_libraries(qya_core_notes PUBLIC qya_core_base)

file(GLOB QYA_CORE_PRIVACY_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/privacy/*.cpp")
qya_add_core_dll(qya_core_privacy "QYaCore.Privacy" ${QYA_CORE_PRIVACY_SOURCES})
target_link_libraries(qya_core_privacy PUBLIC qya_core_base)

file(GLOB QYA_CORE_INPUT_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/input/*.cpp")
qya_add_core_dll(qya_core_input "QYaCore.Input" ${QYA_CORE_INPUT_SOURCES})
target_link_libraries(qya_core_input PUBLIC qya_core_base)

add_executable(qya_core_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/core_tests.cpp")
target_link_libraries(qya_core_tests PRIVATE
    qya_core_base qya_core_settings qya_core_desktop qya_core_category
    qya_core_search qya_core_notes qya_core_privacy qya_core_input)

enable_testing()
add_test(NAME qya_core_tests COMMAND qya_core_tests)