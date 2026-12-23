# Nestalis desktop application (Qt Widgets). Works with Qt 6 and Qt 5.15.
#
#   cmake -B build -S . -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64"
#
# If Qt is not found the application is skipped and the rest of the project still builds.

find_package(QT NAMES Qt6 Qt5 QUIET COMPONENTS Widgets)
if(NOT QT_FOUND)
  message(STATUS "Qt (Widgets) not found: the desktop application 'Nestalis' will not be built. "
                 "Set CMAKE_PREFIX_PATH to your Qt installation to enable it.")
  return()
endif()
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)
message(STATUS "Building the desktop application with Qt ${QT_VERSION}")

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_executable(nestalis_gui WIN32
  main.cpp
  MainWindow.hpp
  MainWindow.cpp
  NestView.hpp
  NestView.cpp
  NestJob.hpp
  PartCanvas.hpp
  PartCanvas.cpp
  PartEditor.hpp
  PartEditor.cpp
  PartGeometry.hpp
  PartGeometry.cpp
  PartIo.hpp
  PartIo.cpp
  Theme.hpp
  Theme.cpp
  ToggleSwitch.hpp
  ToggleSwitch.cpp
  ManualLayout.hpp
  ManualLayout.cpp
  DecimalSpinBox.hpp
  MachineDialog.hpp
  MachineDialog.cpp
  Project.hpp
  Project.cpp
  WorkSheet.hpp
  WorkSheet.cpp
  CommandPalette.hpp
  CommandPalette.cpp
  ShapeImport.hpp
  ShapeImport.cpp
  TimeChart.hpp
  TimeChart.cpp
  Labels.hpp
  Labels.cpp
  PartLibrary.hpp
  PartLibrary.cpp
  MachineCompare.hpp
  MachineCompare.cpp
  SheetCompare.hpp
  SheetCompare.cpp
  SheetZones.hpp
  SheetZones.cpp
  BentPart.hpp
  BentPart.cpp
  PressBrake.hpp
  PressBrake.cpp
  BendSheet.hpp
  BendSheet.cpp
  PartDrawings.hpp
  PartDrawings.cpp
  Community.hpp
  Community.cpp
  View3D.hpp
  View3D.cpp
  FileDialogs.hpp
  FileDialogs.cpp
  CornerTools.hpp
  CornerTools.cpp
  FlowLayout.hpp
  FlowLayout.cpp
  PartInfo.hpp
  PartInfo.cpp
  PartCheckDialog.hpp
  PartCheckDialog.cpp
  ShieldDialog.hpp
  ShieldDialog.cpp
  PostDialog.hpp
  PostDialog.cpp
  MachineFinder.hpp
  ManualText.hpp
  ManualText.cpp
  ManualDialog.hpp
  ManualDialog.cpp
  CutTables.hpp
  CutTables.cpp
  HelpDialog.hpp
  HelpDialog.cpp
  LocalAi.hpp
  LocalAi.cpp
  AiModels.hpp
  AiModels.cpp
  MachineFinder.cpp
  ProgramViewer.cpp
  JobLog.cpp
  JobDialog.cpp
  Stock.cpp
  I18n.cpp
  Batch.cpp
  MachineLink.hpp
  MachineLink.cpp
  ConnectionDialog.hpp
  ConnectionDialog.cpp
  PartLabel.hpp
  PartLabel.cpp
  QuoteDialog.hpp
  QuoteDialog.cpp
  Ribbon.hpp
  Ribbon.cpp
  resources.qrc
)

set_target_properties(nestalis_gui PROPERTIES OUTPUT_NAME "Nestalis")

target_compile_definitions(nestalis_gui PRIVATE NESTALIS_VERSION="${PROJECT_VERSION}")
# Where the project lives, for About and Help › Report a problem (empty: not shown; the report is copied).
set(NESTALIS_HOMEPAGE "https://github.com/maskendo/nestalis" CACHE STRING "Web page of the project, shown in About (empty: none)")
set(NESTALIS_ISSUES_URL "https://github.com/maskendo/nestalis/issues/new/choose" CACHE STRING "Page where problems are reported, opened from Help > Report a problem (empty: none)")
set(NESTALIS_DONATE_URL "" CACHE STRING "Page where people can support the project, opened from Help > Support Nestalis (empty: none)")
target_compile_definitions(nestalis_gui PRIVATE NESTALIS_HOMEPAGE="${NESTALIS_HOMEPAGE}" NESTALIS_ISSUES_URL="${NESTALIS_ISSUES_URL}"
                                                NESTALIS_DONATE_URL="${NESTALIS_DONATE_URL}")
target_link_libraries(nestalis_gui PRIVATE Nestalis::nestalis Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)

# ---- Local AI (llama.cpp, MIT): reads a machine's manual and proposes its postprocessor.
# The model itself is not part of the program: the user downloads the one they choose.
if(EMSCRIPTEN)
  # In a web browser a model of several GB is not practical: an AI server can still be connected.
  option(NESTALIS_AI "Read machine manuals with a local AI model (llama.cpp, CPU)" OFF)
else()
  option(NESTALIS_AI "Read machine manuals with a local AI model (llama.cpp, CPU)" ON)
endif()
set(NESTALIS_LLAMA_SOURCE "" CACHE PATH "A llama.cpp source tree (empty: version NESTALIS_LLAMA_TAG from GitHub)")
set(NESTALIS_LLAMA_TAG "v1.1.1" CACHE STRING "llama.cpp version downloaded when NESTALIS_LLAMA_SOURCE is empty")
if(NESTALIS_AI)
  include(FetchContent)
  # Only the library, statically, for the CPU (no GPU, no network, no tools); x86-64 with AVX2
  # (the program checks the processor before loading a model).
  set(_nestalis_shared ${BUILD_SHARED_LIBS})
  set(BUILD_SHARED_LIBS OFF)
  foreach(_off LLAMA_BUILD_TESTS LLAMA_BUILD_TOOLS LLAMA_BUILD_EXAMPLES LLAMA_BUILD_SERVER LLAMA_BUILD_APP LLAMA_BUILD_COMMON
               LLAMA_BUILD_UI LLAMA_USE_PREBUILT_UI LLAMA_CURL LLAMA_ALL_WARNINGS LLAMA_BUILD_IS_DEV GGML_NATIVE GGML_OPENMP
               GGML_BACKEND_DL GGML_CUDA GGML_VULKAN GGML_METAL GGML_BLAS)
    set(${_off} OFF CACHE BOOL "" FORCE)
  endforeach()
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" OR MINGW)
    foreach(_on GGML_SSE42 GGML_AVX GGML_AVX2 GGML_FMA GGML_F16C GGML_BMI2)
      set(${_on} ON CACHE BOOL "" FORCE)
    endforeach()
  endif()
  if(NESTALIS_LLAMA_SOURCE)
    FetchContent_Declare(llama SOURCE_DIR "${NESTALIS_LLAMA_SOURCE}")
  else()
    FetchContent_Declare(llama GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git GIT_TAG ${NESTALIS_LLAMA_TAG} GIT_SHALLOW TRUE)
  endif()
  FetchContent_MakeAvailable(llama)
  set(BUILD_SHARED_LIBS ${_nestalis_shared})
  if(MSVC)
    # llama.cpp is C++17: u8"…" there is plain char, not C++20's char8_t.
    target_compile_options(llama PRIVATE /Zc:char8_t-)
  endif()
  if(MINGW)
    # Older MinGW-w64 headers lack a Windows 8 structure that ggml uses.
    set_source_files_properties(${llama_SOURCE_DIR}/ggml/src/ggml-cpu/ggml-cpu.c TARGET_DIRECTORY ggml-cpu
                                PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_SOURCE_DIR}/cmake/mingw-ggml-compat.h")
  endif()
  message(STATUS "Local AI (llama.cpp ${NESTALIS_LLAMA_TAG}): on")
endif()
# zlib for the PDF manuals: the system's (Linux), or the one inside a static Qt (Windows, web).
if(NOT WIN32 AND NOT EMSCRIPTEN)
  find_package(ZLIB REQUIRED)
endif()
function(nestalis_use_zlib target)
  if(EMSCRIPTEN)
    target_link_libraries(${target} PRIVATE Qt6::ZlibPrivate)
  elseif(NOT WIN32)
    target_link_libraries(${target} PRIVATE ZLIB::ZLIB)
  endif()
endfunction()
nestalis_use_zlib(nestalis_gui)

# In a web browser (Qt for WebAssembly, see apps/web/README.md): the memory grows as needed, the
# windows that wait for an answer have room to wait (asyncify), and the files persist (IndexedDB).
if(EMSCRIPTEN)
  target_link_options(nestalis_gui PRIVATE "SHELL:-s ALLOW_MEMORY_GROWTH=1" "SHELL:-s ASYNCIFY_STACK_SIZE=1048576" -lidbfs.js)
  # The desktop's rcc may pack the resources with zstd, which the web Qt cannot unpack.
  set_target_properties(nestalis_gui PROPERTIES AUTORCC_OPTIONS "--compress-algo;zlib")
  if(COMMAND _qt_internal_finalize_wasm_app)
    # Qt 6.5 and later (the official packages): asyncify is chosen when linking.
    target_link_options(nestalis_gui PRIVATE -sASYNCIFY -Os)
    # The nesting then lets the page breathe now and then (NestJob.hpp): without it, the browser
    # froze until the nesting ended in the build without threads.
    target_compile_definitions(nestalis_gui PRIVATE NESTALIS_WASM_ASYNCIFY)
    if(QT_FEATURE_thread)
      # The nesting uses every core: as many workers ready as the computer has (and some more).
      set_target_properties(nestalis_gui PROPERTIES QT_WASM_PTHREAD_POOL_SIZE "navigator.hardwareConcurrency+4")
    endif()
    _qt_internal_finalize_wasm_app(nestalis_gui)
  else()
    # Qt 6.4 built for asyncify (apps/web/qt): the page calls "main" (see apps/web/main_shim.c).
    enable_language(C)
    target_sources(nestalis_gui PRIVATE ${CMAKE_SOURCE_DIR}/apps/web/main_shim.c)
    if(COMMAND _qt_internal_wasm_add_target_helpers)
      _qt_internal_wasm_add_target_helpers(nestalis_gui)
      _qt_internal_add_wasm_extra_exported_methods(nestalis_gui)
    endif()
    # Its start page (Qt 6.4's loader), with Nestalis's colours, logo and texts.
    set(APPNAME Nestalis)
    configure_file(${CMAKE_SOURCE_DIR}/apps/web/nestalis.html ${CMAKE_CURRENT_BINARY_DIR}/Nestalis.html @ONLY)
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/theme/logo.png ${CMAKE_CURRENT_BINARY_DIR}/nestalis-logo.png COPYONLY)
  endif()
  # Chinese characters: no system fonts in a browser (see Theme::apply).
  qt_add_resources(nestalis_gui "webfonts" PREFIX "/web" BASE ${CMAKE_SOURCE_DIR}/apps/web/fonts
                   FILES ${CMAKE_SOURCE_DIR}/apps/web/fonts/NotoSansSC-Nestalis.otf OPTIONS --no-compress)
  # The single page that opens with a double click: the program inside it (apps/web/build-web.sh).
  option(NESTALIS_WEB_SINGLE_FILE "Web: the program inside the JavaScript file (for the single page)" OFF)
  if(NESTALIS_WEB_SINGLE_FILE)
    target_link_options(nestalis_gui PRIVATE -sSINGLE_FILE=1)
  endif()
  # Nestalis's own site (its page, both builds, the installable app, working without the
  # internet) is put together by apps/web/make-site.py.
endif()

function(nestalis_use_ai target)
  if(NESTALIS_AI)
    target_link_libraries(${target} PRIVATE llama)
    target_compile_definitions(${target} PRIVATE NESTALIS_AI=1)
  endif()
endfunction()
nestalis_use_ai(nestalis_gui)

if(WIN32)
  target_compile_definitions(nestalis_gui PRIVATE NOMINMAX)
  # Icon and version information of the .exe
  configure_file(nestalis.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nestalis.rc @ONLY)
  target_sources(nestalis_gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nestalis.rc)
  target_link_libraries(nestalis_gui PRIVATE dwmapi winhttp) # dark title bar; downloads of AI models
endif()

if(MSVC)
  # Sources are UTF-8 (Spanish UI strings).
  target_compile_options(nestalis_gui PRIVATE /utf-8)
endif()

if(MINGW)
  # Self-contained executable: no libstdc++ / libgcc / winpthread DLLs needed next to it.
  target_link_options(nestalis_gui PRIVATE -static)
endif()

if(WIN32 AND NESTALIS_BUILD_SHARED)
  # Put nestalis.dll next to the executable so it can be started from the build tree.
  add_custom_command(TARGET nestalis_gui POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:nestalis>
      $<TARGET_FILE_DIR:nestalis_gui>
  )
endif()

if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
  # Copy the Qt DLLs and plugins next to the executable (shared Qt builds).
  get_target_property(_qmake_path Qt${QT_VERSION_MAJOR}::qmake IMPORTED_LOCATION)
  if(_qmake_path)
    get_filename_component(_qt_bin_dir "${_qmake_path}" DIRECTORY)
    find_program(NESTALIS_WINDEPLOYQT windeployqt HINTS "${_qt_bin_dir}")
  endif()
  if(NESTALIS_WINDEPLOYQT)
    add_custom_command(TARGET nestalis_gui POST_BUILD
      COMMAND "${NESTALIS_WINDEPLOYQT}" --no-translations --no-compiler-runtime $<TARGET_FILE:nestalis_gui>
      COMMENT "Running windeployqt"
    )
  endif()
endif()

install(TARGETS nestalis_gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Linux: "cmake --install" puts the program, its desktop entry and its icon where the desktop
# finds them (packaging/linux/make-appimage.sh makes a single-file AppImage instead).
if(UNIX AND NOT APPLE)
  include(GNUInstallDirs)
  install(TARGETS nestalis_gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/../../packaging/linux/nestalis.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/theme/logo.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME nestalis.png)
endif()

# Automated checks of the application (tests/gui/check.cpp): the program driven from code, with
# screenshots of every step. Off by default; see the comment at the top of check.cpp.
option(NESTALIS_GUI_CHECKS "Build nestalis_gui_checks, the automated checks of the desktop application" OFF)
if(NESTALIS_GUI_CHECKS)
  get_target_property(NESTALIS_GUI_SOURCES nestalis_gui SOURCES)
  list(FILTER NESTALIS_GUI_SOURCES EXCLUDE REGEX "(main\\.cpp|nestalis\\.rc)$")
  add_executable(nestalis_gui_checks ${CMAKE_SOURCE_DIR}/tests/gui/check.cpp ${NESTALIS_GUI_SOURCES})
  target_include_directories(nestalis_gui_checks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(nestalis_gui_checks PRIVATE NESTALIS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(nestalis_gui_checks PRIVATE Nestalis::nestalis Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)
  nestalis_use_ai(nestalis_gui_checks)
  nestalis_use_zlib(nestalis_gui_checks)
  if(WIN32)
    target_compile_definitions(nestalis_gui_checks PRIVATE NOMINMAX)
    target_link_libraries(nestalis_gui_checks PRIVATE dwmapi winhttp)
  endif()
  if(MSVC)
    target_compile_options(nestalis_gui_checks PRIVATE /utf-8)
  endif()
endif()
