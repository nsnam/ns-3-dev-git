build_lib_example(
    NAME roce-sim-bench
    SOURCE_FILES roce-sim-bench.cc
    LIBRARIES_TO_LINK ${libroce}
)

build_lib_example(
    NAME roce-config-check
    SOURCE_FILES roce-config-check.cc
    LIBRARIES_TO_LINK ${libroce}
)

# Event allocation is about a third of the run time with glibc malloc;
# jemalloc removes most of it (PLANS.md decision 6)
find_library(ROCE_JEMALLOC NAMES jemalloc libjemalloc.so.2)
set(roce_run_libs ${libroce})
if(ROCE_JEMALLOC)
    list(APPEND roce_run_libs ${ROCE_JEMALLOC})
endif()

build_lib_example(
    NAME roce-run
    SOURCE_FILES roce-run.cc
    LIBRARIES_TO_LINK ${roce_run_libs}
)

# MPI only in this driver, never in the library
find_package(MPI QUIET COMPONENTS CXX)
if(MPI_CXX_FOUND)
    build_lib_example(
        NAME roce-run-mpi
        SOURCE_FILES roce-run-mpi.cc
        LIBRARIES_TO_LINK
            ${roce_run_libs}
            MPI::MPI_CXX
    )
endif()
