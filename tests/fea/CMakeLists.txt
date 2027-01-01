# Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
get_filename_component(_TEST_NAME ${CMAKE_CURRENT_LIST_DIR} NAME)
add_executable(${_TEST_NAME}_tests
    fea_test_utils.hpp
    test_material.cpp
    test_mesher.cpp
    test_solver.cpp
)
target_link_libraries(${_TEST_NAME}_tests fea Catch2::Catch2WithMain)
set_property(TARGET ${_TEST_NAME}_tests PROPERTY FOLDER "tests")

orcaslicer_copy_test_dlls()

orcaslicer_discover_tests(${_TEST_NAME}_tests)
