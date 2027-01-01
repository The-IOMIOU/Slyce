# Slyce: finite-element library for the stress simulation (docs/decisions/0004-fea-solver.md). BSD-3-Clause.
# Serial, no optional libraries. Errors must be exceptions: by default MFEM aborts the process, here the whole app.
orcaslicer_add_cmake_project(MFEM
    URL      https://github.com/mfem/mfem/archive/refs/tags/v4.10.tar.gz
    URL_HASH SHA256=d5aabe991b8b5569aa26e2b5d4b59ac617ee10ebac3d45fd6ff9c74b2c1a47dd
    CMAKE_ARGS
        -DMFEM_USE_EXCEPTIONS:BOOL=ON
        -DMFEM_THREAD_SAFE:BOOL=ON
        -DMFEM_ENABLE_TESTING:BOOL=OFF
        -DMFEM_ENABLE_EXAMPLES:BOOL=OFF
        -DMFEM_ENABLE_MINIAPPS:BOOL=OFF
)

if (MSVC)
    add_debug_dep(dep_MFEM)
endif ()
