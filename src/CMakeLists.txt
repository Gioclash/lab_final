cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND DEFINED ENV{VCPKG_ROOT})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake")
endif()
project(Mycelium LANGUAGES CXX)
add_executable(TP main.cpp
    ../imgui/imgui.cpp ../imgui/imgui_draw.cpp ../imgui/imgui_impl_opengl3.cpp
    ../imgui/imgui_tables.cpp ../imgui/imgui_widgets.cpp)
target_compile_features(TP PRIVATE cxx_std_20)
target_include_directories(TP PRIVATE ..)
target_compile_definitions(TP PRIVATE MYCELIUM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
if(MSVC)
    target_compile_options(TP PRIVATE /W3 /permissive- /utf-8)
    target_compile_definitions(TP PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(TP PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()
find_package(glm CONFIG REQUIRED)
find_package(SFML 3 COMPONENTS System Window Graphics CONFIG REQUIRED)
find_package(glbinding CONFIG REQUIRED)
target_link_libraries(TP PRIVATE glm::glm SFML::System SFML::Graphics SFML::Window
    glbinding::glbinding glbinding::glbinding-aux)
# Assets beside the executable allow moving the build away from the source tree.
add_custom_target(copy_assets ALL
    DEPENDS TP
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/shaders" "$<TARGET_FILE_DIR:TP>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/../models" "$<TARGET_FILE_DIR:TP>/models"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/../textures" "$<TARGET_FILE_DIR:TP>/textures")
