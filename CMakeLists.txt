cmake_minimum_required(VERSION 3.20)
project(Nestalis VERSION 0.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Opciones
# Without a build type the code is built unoptimised, and nesting is many times slower: Release
# unless asked otherwise (single-configuration generators; Visual Studio picks it when building).
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Release, Debug, RelWithDebInfo)" FORCE)
endif()
option(NESTALIS_BUILD_TESTS "Build unit tests" ON)
option(NESTALIS_BUILD_SHARED "Build nestalis as a shared library (DLL). OFF = static library" ON)
option(NESTALIS_BUILD_GUI "Build the Qt desktop application (needs Qt 6 or Qt 5 Widgets)" ON)
option(NESTALIS_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(NESTALIS_THREADS "Enable multithreading support" ON)
option(NESTALIS_PROFILING "Enable lightweight profiling" OFF)

# Warnings razonables
if(MSVC)
  add_compile_options(/W4)
  if(NESTALIS_WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
  endif()
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
  if(NESTALIS_WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
  endif()
endif()

include(FetchContent)

# --- Clipper2
FetchContent_Declare(
  clipper2
  GIT_REPOSITORY https://github.com/AngusJohnson/Clipper2.git
  GIT_TAG        Clipper2_1.5.4
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(clipper2)

# Add the include directory by hand (header-only)
set(CLIPPER2_INCLUDE_DIR ${clipper2_SOURCE_DIR}/CPP/Clipper2Lib/include)
set(CLIPPER2_SOURCE_DIR  ${clipper2_SOURCE_DIR}/CPP/Clipper2Lib/src)

file(GLOB CLIPPER2_SOURCES "${CLIPPER2_SOURCE_DIR}/*.cpp")

add_library(clipper2 STATIC ${CLIPPER2_SOURCES})
target_include_directories(clipper2 PUBLIC ${CLIPPER2_INCLUDE_DIR})

# --- pugixml
FetchContent_Declare(
  pugixml
  GIT_REPOSITORY https://github.com/zeux/pugixml.git
  GIT_TAG        v1.15
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(pugixml)

# --- ImageMagick
find_package(ImageMagick COMPONENTS Magick++ MagickWand MagickCore)

if(ImageMagick_FOUND)
  message(STATUS "Magick++ detected: enabling GIF export")
  set(NESTALIS_HAS_MAGICK 1)
else()
  message(WARNING "Magick++ not found; GIF export disabled")
  set(NESTALIS_HAS_MAGICK 0)
endif()

# Public and private files
set(NESTALIS_PUBLIC_HEADERS
  include/nestalis/Export.hpp
  include/nestalis/Types.hpp
  include/nestalis/Config.hpp
  include/nestalis/CutPlan.hpp
  include/nestalis/Geometry.hpp
  include/nestalis/Polygon.hpp
  include/nestalis/NfpEngine.hpp
  include/nestalis/Placement.hpp
  include/nestalis/Model3D.hpp
  include/nestalis/SheetMetal.hpp
  include/nestalis/Part.hpp
  include/nestalis/RotationPolicy.hpp
  include/nestalis/GaEngine.hpp
  include/nestalis/NestingSolver.hpp
  include/nestalis/CommonLine.hpp
  include/nestalis/ToolpathOrder.hpp
  include/nestalis/ThreadPool.hpp
  include/nestalis/LruCache.hpp
  include/nestalis/Hashers.hpp
  include/nestalis/Outline.hpp
  include/nestalis/PostProcessor.hpp
  include/nestalis/PostLearner.hpp
  include/nestalis/ManualAssistant.hpp
  include/nestalis/CutTable.hpp
  include/nestalis/ProgramReader.hpp
  include/nestalis/Outline.hpp
  include/nestalis/io/DxfEntity.hpp
  include/nestalis/io/DxfParser.hpp
  include/nestalis/io/DxfReader.hpp
  include/nestalis/PartCheck.hpp
  include/nestalis/HeadShield.hpp
  include/nestalis/io/DxfImport.hpp
  #include/nestalis/io/DxfToSvgConverter.hpp
  include/nestalis/io/GifExporter.hpp
  include/nestalis/io/SvgExporter.hpp
  include/nestalis/io/SvgParser.hpp
  include/nestalis/io/SvgWriter.hpp

)

set(NESTALIS_SOURCES
  src/Geometry.cpp
  src/Polygon.cpp
  src/NfpEngine.cpp
  src/Placement.cpp
  src/Model3D.cpp
  src/SheetMetal.cpp
  src/GaEngine.cpp
  src/NestingSolver.cpp
  src/CommonLine.cpp
  src/CutPlan.cpp
  src/PartCheck.cpp
  src/HeadShield.cpp
  src/Outline.cpp
  src/PostProcessor.cpp
  src/PostLearner.cpp
  src/ManualAssistant.cpp
  src/CutTable.cpp
  src/ProgramReader.cpp
  src/Outline.cpp
  src/ToolpathOrder.cpp
  src/ThreadPool.cpp
  src/io/DxfParser.cpp
  src/io/DxfReader.cpp
  src/io/DxfImport.cpp
  #src/io/DxfToSvgConverter.cpp
  src/io/GifExporter.cpp
  src/io/SvgExporter.cpp
  src/io/SvgParser.cpp
  src/io/SvgWriter.cpp
)

if(NESTALIS_BUILD_SHARED)
  add_library(nestalis SHARED ${NESTALIS_PUBLIC_HEADERS} ${NESTALIS_SOURCES})
else()
  add_library(nestalis STATIC ${NESTALIS_PUBLIC_HEADERS} ${NESTALIS_SOURCES})
  target_compile_definitions(nestalis PUBLIC NESTALIS_STATIC)
endif()
add_library(Nestalis::nestalis ALIAS nestalis)

target_include_directories(nestalis
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# Enlazar dependencias
target_link_libraries(nestalis
  PUBLIC
    pugixml
  PRIVATE
    clipper2
)

if(NESTALIS_HAS_MAGICK)
  target_include_directories(nestalis PUBLIC ${ImageMagick_INCLUDE_DIRS})
  target_link_libraries(nestalis PUBLIC ${ImageMagick_LIBRARIES})
endif()

# Pass the macro on to whoever uses the library (apps, tests)
target_compile_definitions(nestalis PUBLIC NESTALIS_HAS_MAGICK=${NESTALIS_HAS_MAGICK})

# Definitions for export and version
target_compile_definitions(nestalis
  PRIVATE NESTALIS_BUILD
)

# Version information for *nix
set_target_properties(nestalis PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
  OUTPUT_NAME nestalis
)

# Installation
include(GNUInstallDirs)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

if(NESTALIS_BUILD_SHARED)
  install(TARGETS nestalis
    EXPORT nestalisTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  )
  install(EXPORT nestalisTargets
    FILE nestalisTargets.cmake
    NAMESPACE Nestalis::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Nestalis
  )
else()
  # The static library is meant to be linked into the applications of this project; its
  # private dependencies (clipper2) are not exported as a CMake package.
  install(TARGETS nestalis ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()

include(CMakePackageConfigHelpers)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/NestalisConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NestalisConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/NestalisConfig.cmake"
  @ONLY
)

install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/NestalisConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/NestalisConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Nestalis
)

# --- Mini CLI: svginfo ---
add_executable(svginfo apps/svginfo.cpp)
target_link_libraries(svginfo PRIVATE nestalis)
set_target_properties(svginfo PROPERTIES OUTPUT_NAME svginfo)

# --- CLI Pro: svgdebug ---
add_executable(svgdebug apps/svgdebug.cpp)
target_link_libraries(svgdebug PRIVATE nestalis)

# --- nestbench: one nesting run, to compare the desktop with WebAssembly ---
add_executable(nestbench apps/web/nestbench.cpp)
target_link_libraries(nestbench PRIVATE nestalis)
if(EMSCRIPTEN)
  enable_language(C)
  # Run with node: the files of the computer are reached directly.
  target_sources(nestbench PRIVATE apps/web/main_shim.c)
  target_link_options(nestbench PRIVATE "SHELL:-s NODERAWFS=1" "SHELL:-s ALLOW_MEMORY_GROWTH=1")
endif()

# --- Desktop application (Qt) ---
if(NESTALIS_BUILD_GUI)
  add_subdirectory(apps/gui)
endif()

# Tests
if(NESTALIS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# --- Documentation ---
add_subdirectory(docs)