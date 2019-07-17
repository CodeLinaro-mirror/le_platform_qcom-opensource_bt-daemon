cmake_minimum_required (VERSION 3.1)

project(btdaemon)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} \
  -g \
  -Wall \
  -Wextra \
  -Wundef \
  -Wstrict-prototypes \
  -Wno-trigraphs \
  -Wl,--no-as-needed \
  -lpthread \
  -lrt \
  -pthread \
  -llog \
  -lsystemdq \
  -lm \
  -ldl \
  -lbtvendorhal "
  )

set(INCLUDES_SYSROOT "" CACHE STRING "Path to the includes sysroot")


include(GNUInstallDirs)

find_package(PkgConfig REQUIRED)

add_subdirectory(service)
