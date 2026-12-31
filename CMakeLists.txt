cmake_minimum_required(VERSION 3.20)
project(inkflow VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(INKFLOW_BUILD_TESTS "Build INKFLOW unit tests" ON)

# --- System Dependencies ---
find_package(OpenGL REQUIRED)
find_package(glfw3 3.3 REQUIRED)

find_package(glm QUIET)
if(NOT glm_FOUND)
    find_path(GLM_INCLUDE_DIR glm/glm.hpp PATHS /usr/include /usr/local/include)
    if(NOT GLM_INCLUDE_DIR)
        message(FATAL_ERROR "GLM headers not found. Install libglm-dev or glm.")
    endif()
    add_library(glm::glm INTERFACE IMPORTED)
    set_target_properties(glm::glm PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${GLM_INCLUDE_DIR}")
endif()

# --- Vendored: GLAD (OpenGL 3.3 Core) ---
add_library(glad STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/src/gl.c"
)
target_include_directories(glad SYSTEM PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/glad/include"
)

# --- Vendored: Dear ImGui (GLFW + OpenGL3 backends) ---
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
add_library(imgui STATIC
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_glfw.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp"
)
target_include_directories(imgui SYSTEM PUBLIC
    "${IMGUI_DIR}"
    "${IMGUI_DIR}/backends"
)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(imgui PRIVATE -w)
endif()

# --- Core Static Library ---
add_library(inkflow_core STATIC
    src/app/Application.cpp
    src/sim/CpuFluidSolver.cpp
    src/sim/ParticleSystem.cpp
    src/sim/GpuFluidSolver.cpp
    src/render/FluidRenderer.cpp
    src/bench/Benchmark.cpp
)
target_include_directories(inkflow_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(inkflow_core PUBLIC
    glad
    imgui
    glfw
    glm::glm
    OpenGL::GL
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(inkflow_core PRIVATE -Wall -Wextra -Wpedantic)
elseif(MSVC)
    target_compile_options(inkflow_core PRIVATE /W4)
endif()

# --- Executables ---
add_executable(inkflow src/main.cpp)
target_link_libraries(inkflow PRIVATE inkflow_core)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(inkflow PRIVATE -Wall -Wextra -Wpedantic)
elseif(MSVC)
    target_compile_options(inkflow PRIVATE /W4)
endif()

add_executable(inkflow_bench src/bench_main.cpp)
target_link_libraries(inkflow_bench PRIVATE inkflow_core)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(inkflow_bench PRIVATE -Wall -Wextra -Wpedantic)
elseif(MSVC)
    target_compile_options(inkflow_bench PRIVATE /W4)
endif()

# --- Tests ---
if(INKFLOW_BUILD_TESTS)
    include(CTest)
    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()
