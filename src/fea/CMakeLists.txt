# Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
# Stress simulation (decision record 0004): CGAL meshes the part into tetrahedra, MFEM solves it, in-process.
# Kept apart from libslic3r so that neither library reaches the slicer's headers.
cmake_minimum_required(VERSION 3.13)
project(fea)

# Dependency trees built before MFEM was added do not have it. Nothing in the app needs it yet, so build without.
find_package(MFEM QUIET)
if (NOT MFEM_FOUND)
    message(STATUS "MFEM not found: building without the stress simulation. Build it with: build_win.bat -d --deps-target dep_MFEM")
    return()
endif()
find_package(CGAL REQUIRED)

add_library(fea STATIC
    Material.cpp
    Material.hpp
    Mesher.cpp
    Mesher.hpp
    Solver.cpp
    Solver.hpp
)
target_include_directories(fea PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(fea PUBLIC admesh Eigen3::Eigen PRIVATE CGAL::CGAL mfem boost_libs)
if (MSVC)
    target_compile_options(fea PRIVATE /bigobj)
endif()
