cmake_minimum_required(VERSION 3.20)

include(FetchContent)
set(FETCHCONTENT_QUIET off)

include(cmake/fetch_external/eigen.cmake)
include(cmake/fetch_external/opencv.cmake)
include(cmake/fetch_external/apriltag.cmake)
include(cmake/fetch_external/uWebSockets.cmake)