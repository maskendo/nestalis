# Nestalis in a web browser (a first test): the engine and a small window, with Qt for WebAssembly.
#   qt-cmake (of a Qt built for wasm) -S apps/web -B build-web && cmake --build build-web
cmake_minimum_required(VERSION 3.21)
project(NestalisWeb LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

# The engine, as for the desktop (no tests, no desktop window).
set(NESTALIS_BUILD_GUI OFF CACHE BOOL "" FORCE)
set(NESTALIS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(NESTALIS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../.. nestalis-engine EXCLUDE_FROM_ALL)

qt_add_executable(nestalis_web WebMain.cpp main_shim.c)
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/../../examples/cad_parts.dxf PROPERTIES QT_RESOURCE_ALIAS example.dxf)
qt_add_resources(nestalis_web "example" PREFIX "/" FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../examples/cad_parts.dxf)
target_link_libraries(nestalis_web PRIVATE Qt6::Widgets nestalis)
target_link_options(nestalis_web PRIVATE "SHELL:-s ALLOW_MEMORY_GROWTH=1")

# One file that opens with a double click, without a server (the WebAssembly inside the script;
# make-single-page.py then puts the script inside the page).
option(NESTALIS_WEB_SINGLE_FILE "WebAssembly inside the script" OFF)
if(NESTALIS_WEB_SINGLE_FILE)
  target_link_options(nestalis_web PRIVATE "SHELL:-s SINGLE_FILE=1")
endif()
