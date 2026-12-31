# INKFLOW — Architecture & Implementation Plan

A high-performance, interactive 2D incompressible Eulerian fluid simulation engine written in C++20 with OpenGL 3.3 Core, GLFW, GLAD, GLM, and Dear ImGui.

## Architecture

The project is split into a reusable static library (`inkflow_core`), a GUI executable (`inkflow`), a headless benchmark CLI (`inkflow_bench`), and a CTest unit test suite (`tests/`):

- `app/` — RAII GLFW windowing, OpenGL context lifecycle, input handling, and main loop (`Application`).
- `sim/` — Backend-independent `ISimulationBackend` interface, `CpuFluidSolver` (Stable Fluids), `GpuFluidSolver` (OpenGL 3.3 FBO ping-pong), and `ParticleSystem`.
- `render/` — OpenGL 3.3 Core shader management, fullscreen quad renderer, colormap visualization, and field overlays (`FluidRenderer`).
- `bench/` — Headless benchmarking utilities, `RollingAverage`, CSV export, and Markdown table formatting.

### Rendering & Compute Baseline

- **Graphics API**: OpenGL 3.3 Core Profile (widely supported across desktop Linux/macOS/Windows drivers).
- **Simulation Interface**: `ISimulationBackend` decouples the solver from rendering and UI. A CPU solver lands first for correctness and unit testing, followed by an OpenGL FBO ping-pong GPU backend implementing the same interface.

## Completed Milestones (M1–M9)

1. **Project Infrastructure & Minimal Window** — Git repo, CMake/Ninja C++20 build, GLAD/GLFW/GLM/ImGui integration, RAII `Application` window, dark viewport + FPS HUD, `ISimulationBackend` stub, CTest hook.
2. **Core Grid & CPU Stable Fluids Solver** — 2D scalar/vector fields, boundary conditions, advection, diffusion, divergence, Jacobi/Gauss-Seidel pressure projection, and unit tests.
3. **Interactive Fluid Rendering** — Fullscreen quad texture upload, dye/velocity visualization, colormaps, and viewport scaling.
4. **Mouse Interaction & Emitter Tools** — Interactive ink/force splatting, obstacle presets, reset, and pause/step controls.
5. **UI Controls & Simulation Presets** — Dear ImGui inspector for viscosity, diffusion, solver iterations, vorticity confinement, exposure, and presets.
6. **Visualization Modes & Diagnostics** — Velocity vectors, tracer particles, dye/density/velocity/pressure/divergence modes, and live telemetry stats.
7. **GPU Backend (FBO Ping-Pong)** — GLSL fragment-shader Stable Fluids solver implementing `ISimulationBackend`.
8. **Benchmarking & Performance Tuning** — Automated headless CPU benchmarks across grid resolutions and iteration counts (`inkflow_bench`).
9. **Polish, Documentation & Release** — Comprehensive `README.md`, `CONTRIBUTING.md`, `docs/ARCHITECTURE.md`, `docs/MATH.md`, and real simulation snapshot media.

## Future Development Milestones (M10–M15)

10. **Multithreaded / SIMD CPU Backend** — Parallelize `CpuFluidSolver` row loops with OpenMP or a lightweight thread pool and optimize inner stencils with AVX2/NEON SIMD intrinsics for higher CPU throughput.
11. **GPU Backend Live Toggle & Runtime Comparison** — Wire runtime CPU/GPU backend switching into `Application`, displaying side-by-side frame times, memory usage, and divergence residuals.
12. **Multigrid / PCG Pressure Solver & Staggered MAC Grid** — Replace/supplement Jacobi relaxation with Geometric Multigrid or Preconditioned Conjugate Gradient (PCG) and optionally migrate to a staggered MAC grid to eliminate checkerboard artifacts and accelerate convergence.
13. **Interactive Obstacle Painting & Preset Scenes** — Add freehand brush/eraser tools for arbitrary obstacle masks, obstacle import/export, and curated preset scenes (Kármán vortex street, lid-driven cavity, twin colliding jets).
14. **Recording / GIF Export & Automated CI Benchmarks** — Add in-app PNG sequence / GIF recording and GitHub Actions workflows to build, run `ctest`, and track `inkflow_bench` performance regressions over time.
15. **3D Extension / WebGL2 Port** — Explore a volumetric 3D Eulerian solver on OpenGL 4.3+ compute shaders or an Emscripten + WebGL2 browser port sharing the core shader pipeline.
