FetchContent_Declare(
    miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 3.1.2
    GIT_SHALLOW 1
)
FetchContent_MakeAvailable(miniz)
add_library(goatvision_miniz ALIAS miniz)
