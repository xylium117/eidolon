cmake_minimum_required(VERSION 3.16)
project(eidolon
    VERSION 1.0.0
    DESCRIPTION "Eidolon - Artificial Life and Evolutionary Ecosystem Simulator"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(EIDOLON_BUILD_TESTS "Build Eidolon unit, numerical, and deterministic tests" ON)
option(EIDOLON_BUILD_BENCHMARKS "Build Eidolon performance benchmark executable" ON)
option(EIDOLON_BUILD_VIEWER "Build OpenGL/GLFW/GLAD interactive viewer" OFF)
option(EIDOLON_BUILD_GUI "Build full Dear ImGui + OpenGL Research Workstation GUI" OFF)

add_library(eidolon_core STATIC
    src/core/rng.c
    src/core/allocator.c
    src/core/entity.c
    src/core/timestep.c
    src/core/hash.c
    src/genetics/genome.c
    src/genetics/speciation.c
    src/behaviour/neural_network.c
    src/behaviour/utility_ai.c
    src/ecology/disturbances.c
    src/world/world.c
    src/organism/organism.c
    src/spatial/spatial_grid.c
    src/analytics/analytics.c
    src/rendering/render_state.c
    src/persistence/checkpoint.c
    src/core/simulation.c
)

target_include_directories(eidolon_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
    target_compile_options(eidolon_core PRIVATE /W4 /WX-)
    target_compile_definitions(eidolon_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eidolon_core PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(eidolon_core PUBLIC m)
endif()

add_executable(eidolon src/main.c)
target_link_libraries(eidolon PRIVATE eidolon_core)
if(MSVC)
    target_compile_options(eidolon PRIVATE /W4)
    target_compile_definitions(eidolon PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eidolon PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(EIDOLON_BUILD_BENCHMARKS)
    add_executable(eidolon_bench benchmarks/bench_sim.c)
    target_link_libraries(eidolon_bench PRIVATE eidolon_core)
    if(MSVC)
        target_compile_options(eidolon_bench PRIVATE /W4)
        target_compile_definitions(eidolon_bench PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(eidolon_bench PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(EIDOLON_BUILD_TESTS)
    enable_testing()

    set(EIDOLON_TESTS
        test_rng
        test_memory
        test_genetics
        test_world
        test_spatial
        test_analytics
        test_checkpoint
        test_ecology_ai
        test_simulation
    )

    foreach(test_name IN LISTS EIDOLON_TESTS)
        add_executable(${test_name} tests/${test_name}.c)
        target_link_libraries(${test_name} PRIVATE eidolon_core)
        if(MSVC)
            target_compile_options(${test_name} PRIVATE /W4)
            target_compile_definitions(${test_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        else()
            target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic)
        endif()
        add_test(NAME ${test_name} COMMAND ${test_name})
    endforeach()
endif()

if(EIDOLON_BUILD_VIEWER)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(glad CONFIG REQUIRED)
    add_executable(eidolon_viewer src/rendering/viewer.c)
    target_link_libraries(eidolon_viewer PRIVATE eidolon_core glfw glad::glad)
    if(MSVC)
        target_compile_options(eidolon_viewer PRIVATE /W4)
        target_compile_definitions(eidolon_viewer PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(eidolon_viewer PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(EIDOLON_BUILD_GUI)
    enable_language(CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(glad CONFIG REQUIRED)
    find_package(imgui CONFIG REQUIRED)
    add_executable(eidolon_gui ui/imgui_app.cpp)
    target_link_libraries(eidolon_gui PRIVATE eidolon_core glfw glad::glad imgui::imgui)
    if(MSVC)
        target_compile_options(eidolon_gui PRIVATE /W4)
        target_compile_definitions(eidolon_gui PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(eidolon_gui PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
