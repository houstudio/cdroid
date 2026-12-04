cmake_minimum_required (VERSION 3.8)
project(navdemo_transition C CXX)
set(CMAKE_CXX_STANDARD 14)
include_directories(
   ./
   ${CDROID_INCLUDE_DIRS}
   ${CDROID_DEPINCLUDES}
   ${CMAKE_BINARY_DIR}/include
   ${CMAKE_BINARY_DIR}/include/gui
   ${CMAKE_BINARY_DIR}/include/porting
)
aux_source_directory(./ DEMO_SRCS)
link_directories(${CMAKE_BINARY_DIR}/lib)
add_executable(navdemo_transition ${DEMO_SRCS})
CreatePAK(navdemo_transition ${PROJECT_SOURCE_DIR}/assets ${PROJECT_BINARY_DIR}/navdemo_transition.pak ${PROJECT_SOURCE_DIR}/R.h)
target_link_libraries(navdemo_transition PRIVATE cdroid)
install(TARGETS navdemo_transition DESTINATION bin)
