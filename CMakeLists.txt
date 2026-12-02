cmake_minimum_required(VERSION 3.21)
project(MC_b173_Renderer VERSION 1.0.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(rn_apply_strict_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()

add_library(mc_b173_renderer STATIC
    src/math.cpp
    src/gl_loader.cpp
    src/mesher_blocks.cpp
    src/mesher_chunk.cpp
    src/gpu_world.cpp
    src/sky_fx.cpp
    src/boxes_hand.cpp
    src/ui_hud.cpp
    src/api.cpp
)
target_include_directories(mc_b173_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
rn_apply_strict_warnings(mc_b173_renderer)

enable_testing()

add_executable(test_c_abi tests/test_c_abi.c)
target_link_libraries(test_c_abi PRIVATE mc_b173_renderer)
rn_apply_strict_warnings(test_c_abi)
add_test(NAME c_abi_boundary COMMAND test_c_abi)

add_executable(test_mesher tests/test_mesher.cpp)
target_link_libraries(test_mesher PRIVATE mc_b173_renderer)
rn_apply_strict_warnings(test_mesher)
add_test(NAME cpu_chunk_mesher COMMAND test_mesher)

add_executable(test_inspect tests/test_inspect.cpp)
target_link_libraries(test_inspect PRIVATE mc_b173_renderer)
if(WIN32)
    target_link_libraries(test_inspect PRIVATE opengl32 gdi32 user32)
endif()
target_compile_definitions(test_inspect PRIVATE RN_TEST_TMP_DIR="${CMAKE_BINARY_DIR}/test_tmp")
rn_apply_strict_warnings(test_inspect)
add_test(NAME visual_gpu_inspector COMMAND test_inspect --auto)
