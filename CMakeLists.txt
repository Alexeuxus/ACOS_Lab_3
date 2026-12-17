cmake_minimum_required(VERSION 3.28.3)
project(image_pixel_shuffle LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
)
FetchContent_MakeAvailable(stb)

if(NOT EXISTS "${stb_SOURCE_DIR}/stb_image.h" OR
   NOT EXISTS "${stb_SOURCE_DIR}/stb_image_write.h")
    message(FATAL_ERROR "Could not find stb_image headers in the fetched dependency")
endif()

find_package(Threads REQUIRED)

add_executable(pixel_shuffle
    src/image.cpp
    src/main.cpp
    src/shuffle.cpp
)

target_include_directories(pixel_shuffle PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(pixel_shuffle SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(pixel_shuffle PRIVATE Threads::Threads)

enable_testing()

add_executable(integration_test
    tests/integration_test.cpp
    src/image.cpp
    src/shuffle.cpp
)

target_include_directories(integration_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(integration_test SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(integration_test PRIVATE Threads::Threads)

add_test(NAME IntegrationTest COMMAND integration_test)
