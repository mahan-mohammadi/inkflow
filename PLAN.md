# INKFLOW — Architecture & Implementation Plan

A high-performance, interactive 2D incompressible Eulerian fluid simulation engine written in C++20 with OpenGL 3.3 Core, GLFW, GLAD, GLM, and Dear ImGui.

## Architecture

The project is split into a reusable static library (`inkflow_core`), a thin executable entry point (`inkflow`), and a CTest unit test suite (`tests/`):

- `core/` — Common math helpers, logging, timing, and configuration types.
- `sim/` — Backend-independent `ISimulationBackend` interface, simulation parameters, CPU reference solver (Stable Fluids), and future GPU FBO ping-pong solver.
- `render/` — OpenGL 3.3 Core shader management, fullscreen quad renderer, colormap visualization, and field overlays.
- `ui/` — Dear ImGui control panels, HUD overlays, and parameter editors.
- `app/` — RAII GLFW windowing, OpenGL context lifecycle, input handling, and main loop (`Application`).
- `bench/` — Headless and GPU-timed benchmarking utilities.

### Rendering & Compute Baseline

- **Graphics API**: OpenGL 3.3 Core Profile (widely supported across desktop Linux/macOS/Windows drivers).
- **Simulation Interface**: `ISimulationBackend` decouples the solver from rendering and UI. A CPU solver lands first for correctness and unit testing, followed by an OpenGL FBO ping-pong GPU backend implementing the same interface.

## Milestones

1. **Project Infrastructure & Minimal Window** — Git repo, CMake/Ninja C++20 build, GLAD/GLFW/GLM/ImGui integration, RAII `Application` window, dark viewport + FPS HUD, `ISimulationBackend` stub, CTest hook.
2. **Core Grid & CPU Stable Fluids Solver** — 2D scalar/vector fields, boundary conditions, advection, diffusion, divergence, Jacobi/Gauss-Seidel pressure projection, and unit tests.
3. **Interactive Fluid Rendering** — Fullscreen quad texture upload, dye/velocity visualization, colormaps, and viewport scaling.
4. **Mouse Interaction & Emitter Tools** — Interactive ink/force splatting, obstacle brushing, reset, and pause/step controls.
5. **UI Controls & Simulation Presets** — Dear ImGui inspector for viscosity, diffusion, solver iterations, vorticity confinement, timestep, and presets.
6. **Visualization Modes & Diagnostics** — Velocity vectors, vorticity, divergence, pressure fields, and live conservation/residual stats.
7. **GPU Backend (FBO Ping-Pong)** — GLSL fragment-shader Stable Fluids solver implementing `ISimulationBackend` with runtime CPU/GPU backend switching.
8. **Benchmarking & Performance Tuning** — Automated CPU vs. GPU throughput benchmarks across grid resolutions, profiling, and optimizations.
9. **Polish, Documentation & Release** — README, screenshots/GIFs, build instructions, packaging, and final test/review pass.
