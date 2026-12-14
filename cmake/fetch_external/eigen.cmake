cmake_minimum_required(VERSION 3.28)

include(FetchContent)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)

set(EIGEN_INSTALL ON CACHE BOOL "" FORCE)
set(EIGEN_BUILD_TESTING OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    eigen3
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG        5.0.1
    GIT_SHALLOW 1
    EXCLUDE_FROM_ALL
)

FetchContent_GetProperties(eigen3)
if(NOT eigen3_POPULATED)
    FetchContent_Populate(eigen3)
endif()

if(NOT TARGET Eigen3::Eigen)
    add_library(Eigen3::Eigen INTERFACE IMPORTED)
    set_target_properties(Eigen3::Eigen PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${eigen3_SOURCE_DIR}"
    )
endif()

set(Eigen3_VERSION_MAJOR 5 CACHE STRING "" FORCE)
set(Eigen3_VERSION_MINOR 0 CACHE STRING "" FORCE)
set(Eigen3_VERSION_PATCH 1 CACHE STRING "" FORCE)