cmake_minimum_required(VERSION 3.28)

include(FetchContent)
set(FETCHCONTENT_QUIET off)

include(cmake/fetch_external/fmt.cmake)
include(cmake/fetch_external/spdlog.cmake)
include(cmake/fetch_external/eigen.cmake)
include(cmake/fetch_external/opencv.cmake)
include(cmake/fetch_external/apriltag.cmake)
include(cmake/fetch_external/uWebSockets.cmake)
include(cmake/fetch_external/json.cmake)
include(cmake/fetch_external/miniz.cmake)
include(cmake/fetch_external/nanoid.cmake)