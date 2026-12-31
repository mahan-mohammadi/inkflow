# Architecture

INKFLOW is designed as a modular **C++20** fluid simulation engine built around a reusable static library (`inkflow_core`), thin executable entry points (`inkflow`, `inkflow_bench`), and a headless CTest suite (`test_solver`).

---

## Module Breakdown

| Module | Location | Responsibility |
| :--- | :--- | :--- |
| **Application** | `include/inkflow/app/`, `src/app/` | RAII GLFW window lifecycle, OpenGL 3.3 Core context, input handling (LMB dye / RMB force), Dear ImGui control panel, main loop orchestration. |
| **Simulation** | `include/inkflow/sim/`, `src/sim/` | `ISimulationBackend` interface, `Grid2D`/`FluidState` data structures, `CpuFluidSolver` (Stable Fluids reference), `GpuFluidSolver` (OpenGL 3.3 FBO ping-pong), and `ParticleSystem` (Lagrangian tracers). |
| **Rendering** | `include/inkflow/render/`, `src/render/` | `FluidRenderer`: RAII shader programs, fullscreen quad VAO/VBO, floating-point field textures (`GL_RGBA16F`, `GL_RG16F`, `GL_R16F`), colormaps, tone mapping, solid obstacle shading, velocity vector (`GL_LINES`) and particle (`GL_POINTS`) overlays. |
| **Benchmarking** | `include/inkflow/bench/`, `src/bench/` | `FrameMetrics`, `RollingAverage`, `BenchmarkResult`, `runHeadlessBenchmark`, CSV export, and Markdown table formatting. |
| **Tests** | `tests/` | CTest numerical validation tests (`test_solver`) linked directly against `inkflow_core`. |

---

## Dependency Graph

```mermaid
flowchart LR
    subgraph Targets["CMake Targets"]
        inkflow["inkflow (GUI app)"]
        bench["inkflow_bench (CLI)"]
        tests["test_solver (CTest)"]
    end

    subgraph Core["inkflow_core (static library)"]
        app["app/Application"]
        render["render/FluidRenderer"]
        sim_cpu["sim/CpuFluidSolver"]
        sim_gpu["sim/GpuFluidSolver"]
        particles["sim/ParticleSystem"]
        bench_lib["bench/Benchmark"]
    end

    subgraph Vendor["Third-Party / System"]
        glad["GLAD (OpenGL 3.3 Core)"]
        imgui["Dear ImGui v1.91.9"]
        glfw["GLFW 3.3+"]
        glm["GLM"]
    end

    inkflow --> app
    bench --> bench_lib
    tests --> sim_cpu

    app --> render
    app --> sim_cpu
    app --> particles
    app --> bench_lib
    bench_lib --> sim_cpu
    particles --> sim_cpu

    app --> imgui
    app --> glfw
    render --> glad
    render --> glm
    sim_gpu --> glad
```

The simulation layer has **no dependency on Dear ImGui or GLFW**. This allows `CpuFluidSolver` and `Benchmark` to run cleanly in headless environments (CI, SSH, unit tests).

---

## RAII Resource Ownership

Native OS and OpenGL resources are encapsulated with deterministic lifetimes:

- **Window & Context (`Application`)**: Owns the `GLFWwindow*` and Dear ImGui context; destroys ImGui backends, context, and window in reverse initialization order on exit.
- **GPU Rendering (`FluidRenderer`)**: Owns shader program handles, fullscreen quad VAO/VBO, field texture IDs, and overlay buffers; releases them in its destructor and guards against double-free.
- **GPU Simulation (`GpuFluidSolver`)**: Owns ping-pong framebuffer objects (FBOs), floating-point simulation textures, and GLSL fragment shader programs.

---

## CPU vs. OpenGL 3.3 FBO GPU Backend

Both backends implement `ISimulationBackend`:

| Aspect | `CpuFluidSolver` | `GpuFluidSolver` |
| :--- | :--- | :--- |
| **Execution** | Single-threaded C++20 over `std::vector` grids (`Grid2D`) | Fragment shaders on OpenGL 3.3 Core via FBO ping-pong |
| **Precision** | 32-bit `float` | Half-float textures (`GL_RGBA16F`, `GL_RG16F`, `GL_R16F`) |
| **Headless Support** | Yes (unit tests, `inkflow_bench`) | Requires an OpenGL 3.3 Core context |
| **Strengths** | Deterministic, easy to debug/validate, no GPU readback | High parallelism across large grids, direct texture rendering via `FluidRenderer::renderTexture()` |

### Why FBO Ping-Pong Instead of Compute Shaders?

Targeting **OpenGL 3.3 Core** ensures broad desktop compatibility across Linux, Windows, and macOS drivers. Because compute shaders require OpenGL 4.3+, each solver stage (advection, divergence, Jacobi pressure, gradient subtraction, boundary enforcement, splatting) is written as a fullscreen-quad fragment shader reading from texture A and rendering into framebuffer-attached texture B, swapping handles each pass.

---

## Extension Guide

### Adding a New Simulation Backend

1. Create a header in `include/inkflow/sim/` inheriting from `ISimulationBackend`.
2. Implement `step()`, `reset()`, splatting/obstacle hooks, and field accessors.
3. Add the source file to `inkflow_core` in `CMakeLists.txt`.
4. Add unit tests in `tests/` validating divergence reduction and boundary handling.

### Adding a New Visualization Mode or Colormap

1. Extend `VisualizationMode` or `ColorPalette` in `include/inkflow/render/FluidRenderer.hpp`.
2. Update the fragment shader branch in `src/render/FluidRenderer.cpp`.
3. Expose the new enum entry in the Dear ImGui combo box in `src/app/Application.cpp`.
