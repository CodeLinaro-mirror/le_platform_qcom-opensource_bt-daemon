cmake_minimum_required (VERSION 3.1)


aux_source_directory(${PROJECT_SOURCE_DIR}/service SRC_FILES)

add_executable(
  ${PROJECT_NAME}
  ${SRC_FILES}
)
target_link_libraries(
   ${PROJECT_NAME}
   bttypes
)

target_include_directories(
  ${PROJECT_NAME}  PUBLIC
   ${PROJECT_SOURCE_DIR}/
   ${PROJECT_SOURCE_DIR}/service
   ${INCLUDES_SYSROOT}/fluoride
   ${INCLUDES_SYSROOT}/fluoride/types
  )

install(
  TARGETS ${PROJECT_NAME} RUNTIME
  DESTINATION ${CMAKE_INSTALL_BINDIR}
)
