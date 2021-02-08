cmake_minimum_required (VERSION 3.1)

aux_source_directory(${PROJECT_SOURCE_DIR}/service SRC_FILES)

option(WITH_APTX_HD "service is configured with aptx hd codec support" OFF)
if(WITH_APTX_HD)
    add_definitions(-DAPTX_HD)
endif()

add_executable(
  ${PROJECT_NAME}
  ${SRC_FILES}
)

target_link_libraries(
   ${PROJECT_NAME}
   bttypes
   ${LE_GATT_UTILS_LIBRARIES}
   ${LE_GATT_SERVICE_LIBRARIES}
   ${LE_FRAMEWORK_LIBRARIES}
   ${GATT_FRAMEWORK_LIBRARIES}
   ${LIBCHROME_LIBRARIES}
)

target_include_directories(
  ${PROJECT_NAME}  PUBLIC
   ${PROJECT_SOURCE_DIR}/
   ${PROJECT_SOURCE_DIR}/service
   ${GATT_FRAMEWORK_INCLUDE_DIRS}
   ${LE_FRAMEWORK_INCLUDE_DIRS}
   ${LE_GATT_UTILS_INCLUDE_DIRS}
   ${LE_GATT_SERVICE_INCLUDE_DIRS}
   ${LIBCHROME_INCLUDE_DIRS}
   ${INCLUDES_SYSROOT}/fluoride
   ${INCLUDES_SYSROOT}/fluoride/types
  )

install(
  TARGETS ${PROJECT_NAME} RUNTIME
  DESTINATION ${CMAKE_INSTALL_BINDIR}
)
