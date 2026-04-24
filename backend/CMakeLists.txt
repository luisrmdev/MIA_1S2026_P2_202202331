cmake_minimum_required(VERSION 3.15)
project(ExtreamFS_Backend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Add threading support required by cpp-httplib
find_package(Threads REQUIRED)

file(GLOB SOURCES "src/*.cpp")
add_executable(diskfs ${SOURCES})

target_include_directories(diskfs PRIVATE include)
target_link_libraries(diskfs PRIVATE Threads::Threads)
