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
set(NESTALIS_HOMEPAGE "" CACHE STRING "Web page of the project, shown in About (empty: none)")
set(NESTALIS_ISSUES_URL "" CACHE STRING "Page where problems are reported, opened from Help > Report a problem (empty: none)")
target_compile_definitions(nestalis_gui PRIVATE NESTALIS_HOMEPAGE="${NESTALIS_HOMEPAGE}" NESTALIS_ISSUES_URL="${NESTALIS_ISSUES_URL}")
target_link_libraries(nestalis_gui PRIVATE Nestalis::nestalis Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)

if(WIN32)
  target_compile_definitions(nestalis_gui PRIVATE NOMINMAX)
  # Icon and version information of the .exe
  configure_file(nestalis.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nestalis.rc @ONLY)
  target_sources(nestalis_gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nestalis.rc)
  target_link_libraries(nestalis_gui PRIVATE dwmapi) # dark title bar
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
  target_link_libraries(nestalis_gui_checks PRIVATE Nestalis::nestalis Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network)
  if(WIN32)
    target_compile_definitions(nestalis_gui_checks PRIVATE NOMINMAX)
    target_link_libraries(nestalis_gui_checks PRIVATE dwmapi)
  endif()
  if(MSVC)
    target_compile_options(nestalis_gui_checks PRIVATE /utf-8)
  endif()
endif()
