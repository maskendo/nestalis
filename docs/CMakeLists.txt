cmake_minimum_required(VERSION 3.16)
project(NestalisDocs)

find_package(Doxygen)
if(NOT DOXYGEN_FOUND)
  message(STATUS "Doxygen not found: 'doc' target disabled")
  return()
endif()
find_program(GRAPHVIZ_DOT_EXECUTABLE dot)

if(GRAPHVIZ_DOT_EXECUTABLE)
    message(STATUS "Graphviz encontrado: ${GRAPHVIZ_DOT_EXECUTABLE}")
    set(HAVE_DOT YES)
else()
    message(WARNING "Graphviz no encontrado. Los diagramas no se generarán.")
    set(HAVE_DOT NO)
endif()

set(DOXYGEN_INPUT_DIRS
    "${CMAKE_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/apps"
    "${CMAKE_SOURCE_DIR}/tests"
)

# Join the paths with spaces
string(REPLACE ";" " " DOXYGEN_INPUT_DIRS_STR "${DOXYGEN_INPUT_DIRS}")

# Output folder
set(DOXYGEN_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/docs/documentation")

set(DOXYGEN_IN ${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile.in)
set(DOXYGEN_OUT ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile)

configure_file(${DOXYGEN_IN} ${DOXYGEN_OUT} @ONLY)

add_custom_target(doc
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DOXYGEN_OUTPUT_DIR}"
    COMMAND ${DOXYGEN_EXECUTABLE} "${DOXYGEN_OUT}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    COMMENT " Generando documentación con Doxygen..."
    VERBATIM
)