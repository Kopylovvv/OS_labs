cmake_minimum_required(VERSION 3.16)
project(lab678_variant42 LANGUAGES CXX)

find_path(ZMQ_INCLUDE_DIR zmq.h)
find_library(ZMQ_LIBRARY zmq)
if(NOT ZMQ_INCLUDE_DIR OR NOT ZMQ_LIBRARY)
    message(FATAL_ERROR "Install libzmq3-dev (Ubuntu) or zeromq (Homebrew)")
endif()

add_executable(controller controller.cpp worker.cpp queue.cpp tree.cpp)
target_compile_features(controller PRIVATE cxx_std_17)
target_compile_options(controller PRIVATE -Wall -Wextra -Wpedantic)
target_include_directories(controller PRIVATE ${ZMQ_INCLUDE_DIR})
target_link_libraries(controller PRIVATE ${ZMQ_LIBRARY})

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME network COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/test.py $<TARGET_FILE:controller>)
    set_tests_properties(network PROPERTIES TIMEOUT 30)
endif()
