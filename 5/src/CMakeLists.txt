cmake_minimum_required(VERSION 3.16)
project(lab5_variant28 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)

add_library(variant1 SHARED leibniz.c translation.c)
add_library(variant2 SHARED wallis.c translation.c)
target_compile_definitions(variant1 PRIVATE TRANSLATION_BASE=2)
target_compile_definitions(variant2 PRIVATE TRANSLATION_BASE=3)

add_executable(program1 program1.c commands.c)
target_link_libraries(program1 PRIVATE variant1)

add_executable(program2 program2.c commands.c)
target_link_libraries(program2 PRIVATE ${CMAKE_DL_LIBS})
target_compile_definitions(program2 PRIVATE
    VARIANT1_NAME="$<TARGET_FILE_NAME:variant1>"
    VARIANT2_NAME="$<TARGET_FILE_NAME:variant2>")
add_dependencies(program2 variant1 variant2)

foreach(target variant1 variant2 program1 program2)
    target_compile_options(${target} PRIVATE -Wall -Wextra)
endforeach()
