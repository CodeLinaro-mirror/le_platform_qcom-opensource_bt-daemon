cmake_minimum_required (VERSION 3.1)

project(btdaemon)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} \
  -g \
  -Wall \
  -Wextra \
  -Wundef \
  -Wno-trigraphs \
  -Wl,--no-as-needed \
  -Wno-missing-field-initializers \
  -lpthread \
  -lrt \
  -pthread \
  -llog \
  -lsystemdq \
  -lm \
  -ldl \
  -lbtvendorhal"
  )

set(INCLUDES_SYSROOT "" CACHE STRING "Path to the includes sysroot")

include(GNUInstallDirs)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCHROME libchrome REQUIRED)
pkg_check_modules(LE_GATT_SERVICE le-gatt-service REQUIRED)
pkg_check_modules(LE_GATT_UTILS le-gatt-utils REQUIRED)
pkg_check_modules(LE_FRAMEWORK le-framework REQUIRED)
pkg_check_modules(GATT_FRAMEWORK gatt-framework REQUIRED)

add_subdirectory(service)
