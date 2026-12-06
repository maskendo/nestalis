# ==== GoogleTest ====
include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        v1.15.2
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(googletest)

# ==== Test executable ====
add_executable(nestalis_tests
  test_geometry.cpp
  test_svgparser.cpp
  test_commonline_toolpath.cpp
  test_rotation_policy.cpp 
  test_dxfparser.cpp
  test_nfpengine.cpp
  test_nfp_oracle.cpp
  test_nesting_solver.cpp
  test_manual_placement.cpp
  test_cut_plan.cpp
  test_dxf_import.cpp
  test_outline.cpp
  test_postprocessor.cpp
  test_program_reader.cpp
  test_robustness.cpp
  test_part_check.cpp
  test_model3d.cpp
  test_sheet_metal.cpp
  test_head_shield.cpp
  test_post_formats.cpp
  test_post_learner.cpp
  test_manual_assistant.cpp
  test_cut_table.cpp
)

# Example files of the program, read by the robustness tests
target_compile_definitions(nestalis_tests PRIVATE NESTALIS_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/apps/gui/examples")

target_link_libraries(nestalis_tests
  PRIVATE
    Nestalis::nestalis
    clipper2   # only for the brute-force oracle used by the tests
    gtest
    gtest_main
)

# ==== IMPORTANT for multi-config Visual Studio ====
# Put the tests in the right folder for each configuration
set_target_properties(nestalis_tests PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/tests/Release"
  RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_BINARY_DIR}/tests/Debug"
  RUNTIME_OUTPUT_DIRECTORY         "${CMAKE_BINARY_DIR}/tests"
)

# ==== Copy the DLL automatically ====
add_custom_command(TARGET nestalis_tests POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    $<TARGET_FILE:nestalis>
    $<TARGET_FILE_DIR:nestalis_tests>
)

# ==== Register the test ====
add_test(
  NAME NestalisTests
  COMMAND $<TARGET_FILE:nestalis_tests>
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" # what the tests write stays out of the sources
)