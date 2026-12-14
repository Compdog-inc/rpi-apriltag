cmake_minimum_required(VERSION 3.28)

if(NOT DEFINED PATCH_FILES OR PATCH_FILES STREQUAL "")
  message(FATAL_ERROR "PATCH_FILES must be defined")
endif()

execute_process(
  COMMAND git checkout -- .
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  RESULT_VARIABLE git_reset_res
)
if(NOT git_reset_res EQUAL 0)
  message(FATAL_ERROR "Failed to reset working tree before applying patches")
endif()

string(REPLACE "|" ";" PATCH_FILE_LIST "${PATCH_FILES}")

foreach(patch_file IN LISTS PATCH_FILE_LIST)
  message(STATUS "Applying patch: ${patch_file}")
  execute_process(
    COMMAND git apply --whitespace=fix "${patch_file}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    RESULT_VARIABLE patch_res
  )
  if(NOT patch_res EQUAL 0)
    message(FATAL_ERROR "Failed to apply patch: ${patch_file}")
  endif()
endforeach()