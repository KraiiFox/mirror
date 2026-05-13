cmake_minimum_required(VERSION 3.14)
project(ANCSMirror CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

include(FetchContent)

# Fetch SimpleBLE
FetchContent_Declare(
    SimpleBLE
    GIT_REPOSITORY https://github.com/OpenBluetoothToolbox/SimpleBLE.git
    GIT_TAG        main
    SOURCE_SUBDIR  simpleble
)
FetchContent_MakeAvailable(SimpleBLE)

# Fetch sdbus-c++
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_CODE_GEN OFF CACHE BOOL "" FORCE)
set(BUILD_DOC OFF CACHE BOOL "" FORCE)
set(SDBUSCPP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    sdbus-c++
    GIT_REPOSITORY https://github.com/Kistler-Group/sdbus-cpp.git
    GIT_TAG        v1.6.0
)
FetchContent_MakeAvailable(sdbus-c++)

# Find libnotify and GTK3
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBNOTIFY REQUIRED libnotify)
pkg_check_modules(GTK3 REQUIRED gtk+-3.0)

add_executable(ancs_mirror 
    src/main.cpp 
    src/advertiser.cpp
)

target_link_libraries(ancs_mirror
    PRIVATE
    simpleble::simpleble
    sdbus-c++
    ${LIBNOTIFY_LIBRARIES}
    ${GTK3_LIBRARIES}
)

target_include_directories(ancs_mirror
    PRIVATE
    ${LIBNOTIFY_INCLUDE_DIRS}
    ${GTK3_INCLUDE_DIRS}
    src
)

target_compile_options(ancs_mirror
    PRIVATE
    ${LIBNOTIFY_CFLAGS_OTHER}
    ${GTK3_CFLAGS_OTHER}
)
