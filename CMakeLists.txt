cmake_minimum_required(VERSION 3.16)
project(eidolon
    VERSION 1.0.0
    DESCRIPTION "Eidolon - Artificial Life and Evolutionary Ecosystem Simulator"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EIDOLON_BUILD_TESTS "Build Eidolon CTest unit/integration executables" OFF)
option(EIDOLON_ENABLE_GUI "Enable OpenGL 4.5 + GLFW + Dear ImGui workstation if available" ON)
option(EIDOLON_ENABLE_SQLITE "Enable live SQLite persistence if sqlite3 is available" ON)

# Core simulation engine: 100% portable C17
add_library(eidolon_core STATIC
    src/core/rng.c
    src/core/allocator.c
    src/core/entity.c
    src/core/timestep.c
    src/core/hash.c
    src/core/thread_pool.c
    src/genetics/genome.c
    src/genetics/speciation.c
    src/behaviour/neural_network.c
    src/behaviour/utility_ai.c
    src/ecology/disturbances.c
    src/ecology/food_web.c
    src/world/world.c
    src/organism/organism.c
    src/spatial/spatial_grid.c
    src/analytics/analytics.c
    src/analytics/lineage.c
    src/rendering/render_state.c
    src/persistence/checkpoint.c
    src/persistence/sqlite_store.c
    src/experiment/batch.c
    src/core/simulation.c
)

target_include_directories(eidolon_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
    target_compile_options(eidolon_core PRIVATE /W4 /WX- $<$<CONFIG:Release>:/O2;/Oi;/Ot;/arch:AVX2>)
    target_compile_definitions(eidolon_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eidolon_core PRIVATE -Wall -Wextra -Wpedantic $<$<CONFIG:Release>:-O3>)
    find_package(Threads REQUIRED)
    target_link_libraries(eidolon_core PUBLIC m Threads::Threads)
endif()

# Optional live SQLite persistence
if(EIDOLON_ENABLE_SQLITE)
    find_package(unofficial-sqlite3 CONFIG QUIET)
    if(unofficial-sqlite3_FOUND)
        target_compile_definitions(eidolon_core PUBLIC EIDOLON_HAS_SQLITE=1)
        target_link_libraries(eidolon_core PUBLIC unofficial::sqlite3::sqlite3)
        message(STATUS "Eidolon: Live SQLite3 persistence ENABLED (vcpkg)")
    else()
        find_package(SQLite3 QUIET)
        if(SQLite3_FOUND)
            target_compile_definitions(eidolon_core PUBLIC EIDOLON_HAS_SQLITE=1)
            target_link_libraries(eidolon_core PUBLIC SQLite::SQLite3)
            message(STATUS "Eidolon: Live SQLite3 persistence ENABLED (system)")
        else()
            message(STATUS "Eidolon: SQLite3 not found; building without live SQLite")
        endif()
    endif()
endif()

# Singular unified executable: GUI (default) + headless CLI + sweep + benchmark
add_executable(eidolon
    src/main.c
    src/ui/gui_app.cpp
    src/ui/gpu_compute.cpp
)
if(WIN32)
    target_sources(eidolon PRIVATE resources/windows/eidolon.rc)
endif()
target_link_libraries(eidolon PRIVATE eidolon_core)

if(EIDOLON_ENABLE_GUI)
    find_package(glfw3 CONFIG QUIET)
    find_package(glad CONFIG QUIET)
    find_package(imgui CONFIG QUIET)
    find_package(OpenGL QUIET)
    if(glfw3_FOUND AND glad_FOUND AND imgui_FOUND AND OpenGL_FOUND)
        target_compile_definitions(eidolon PRIVATE EIDOLON_HAS_GUI=1)
        target_link_libraries(eidolon PRIVATE glfw glad::glad imgui::imgui OpenGL::GL)
        message(STATUS "Eidolon: OpenGL 4.5 + GLFW + Dear ImGui workstation ENABLED")
    else()
        message(STATUS "Eidolon: GUI packages not found; building headless-only eidolon executable")
    endif()
endif()

if(MSVC)
    target_compile_options(eidolon PRIVATE /W4 $<$<CONFIG:Release>:/O2;/Oi;/Ot;/arch:AVX2>)
    target_compile_definitions(eidolon PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(eidolon PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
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
