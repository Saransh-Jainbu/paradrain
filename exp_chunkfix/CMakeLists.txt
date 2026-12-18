cmake_minimum_required(VERSION 3.16)
project(paradrain CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

find_package(OpenMP REQUIRED)
# PCRE2: system package, or a local build passed via -DCMAKE_PREFIX_PATH=<prefix>.
find_path(PCRE2_INCLUDE_DIR pcre2.h REQUIRED)
find_library(PCRE2_LIB NAMES libpcre2-8.a pcre2-8 REQUIRED)

add_executable(paradrain src/main.cpp src/corpus.cpp src/drain.cpp)
target_include_directories(paradrain PRIVATE ${PCRE2_INCLUDE_DIR})
target_link_libraries(paradrain PRIVATE OpenMP::OpenMP_CXX ${PCRE2_LIB})
target_compile_options(paradrain PRIVATE -Wall -Wextra)
