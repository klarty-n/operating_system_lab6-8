cmake_minimum_required(VERSION 3.10)
project(lab6_8 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic)

find_path(ZMQ_INCLUDE_DIR zmq.h)
find_library(ZMQ_LIBRARY zmq)
if(NOT ZMQ_INCLUDE_DIR OR NOT ZMQ_LIBRARY)
    message(FATAL_ERROR "ZeroMQ not found. Install libzmq3-dev")
endif()

add_library(common STATIC common.cpp process.cpp messaging.cpp)
target_include_directories(common PUBLIC ${ZMQ_INCLUDE_DIR})
target_link_libraries(common PUBLIC ${ZMQ_LIBRARY})
add_executable(controller
    main.cpp controller.cpp commands.cpp replies.cpp tree.cpp)
target_link_libraries(controller PRIVATE common)
add_executable(worker worker.cpp)
target_link_libraries(worker PRIVATE common)
add_dependencies(controller worker)

enable_testing()
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME variant18 COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/test.py $<TARGET_FILE:controller>)
    set_tests_properties(variant18 PROPERTIES TIMEOUT 90)
endif()
