project(haltest C CXX)
find_package(GTEST REQUIRED)
set(SRCS_NORMAL
   graph_unittest.cc
   testmain.cc
   input_unittests.cc
   )

set(SRCS_HAL ${SRCS_NORMAL})

include_directories(
   ./
   ${GTEST_INCLUDE_DIRS}
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/porting
   ${CMAKE_SOURCE_DIR}/src/porting/include
)

link_directories(${CMAKE_BINARY_DIR}/lib)

add_executable(hal_tests ${SRCS_HAL}) 

target_link_libraries(hal_tests tvhal ${PTHREAD_LIBRARIES} ${GTEST_LIBRARIES})

install (TARGETS hal_tests  DESTINATION bin/tests)
