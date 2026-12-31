# INKFLOW

A high-performance, interactive 2D incompressible Eulerian fluid simulation engine written in **C++20** with **OpenGL 3.3 Core**, **GLFW**, **GLAD**, **GLM**, and **Dear ImGui**.

![INKFLOW Demo](docs/media/inkflow-demo.gif)

| Dye & Vorticity | Velocity Field | Obstacles |
| :---: | :---: | :---: |
| ![Dye & Vorticity](docs/media/dye-vorticity.png) | ![Velocity Field](docs/media/velocity-field.png) | ![Obstacles](docs/media/obstacles.png) |

---

## Documentation Index

- **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** — Module breakdown, dependency graph, RAII resource ownership, CPU vs. OpenGL 3.3 FBO GPU backend design, and extension guide.
- **[docs/MATH.md](docs/MATH.md)** — Approachable derivation and discretization of 2D incompressible Navier–Stokes, Helmholtz–Hodge projection, Jacobi vs. Gauss–Seidel, vorticity confinement, CFL condition, and numerical limitations.
- **[PLAN.md](PLAN.md)** — Full milestone roadmap (M1–M9 completed baseline + M10–M15 future development).
- **[CONTRIBUTING.md](CONTRIBUTING.md)** — Development setup, code conventions, commit format, and PR checklist.

---

## Features

- **Dual Simulation Backends** (behind a common `ISimulationBackend` interface):
  - **CPU Reference Solver (`CpuFluidSolver`)**: Deterministic Stable Fluids solver in C++20 for correctness, headless benchmarking, and numerical validation.
  - **GPU FBO Ping-Pong Solver (`GpuFluidSolver`)**: GLSL fragment-shader solver on OpenGL 3.3 Core implementing the same `ISimulationBackend` interface.
- **Visualization Modes**: `Dye`, `Density`, `VelocityMagnitude`, `Pressure`, and `Divergence` with configurable colormaps (`Classic`, `Inferno`, `Ocean`, `Neon`, `Grayscale`), exposure/contrast tone mapping, and optional velocity vector (`GL_LINES`) and tracer particle (`GL_POINTS`) overlays.
- **Interactive Obstacles**: Real-time obstacle presets (`None`, `Circle`, `Box`) with solid-wall boundary enforcement.
- **Vorticity Confinement**: Restores small-scale swirling detail dissipated by numerical diffusion.
- **Lagrangian Particle Tracing**: Passive tracer particles (`ParticleSystem`) advected via bilinear velocity sampling with staggered lifetimes and automatic respawn.
- **Benchmarking Suite (`inkflow_bench`)**: Automated headless CPU throughput benchmarks across grid resolutions and pressure iteration counts, with Markdown table output and CSV export.
- **Unit-Tested Core**: CTest suite verifying advection stability, divergence reduction, mass conservation, and boundary conditions.

---

## Architecture

```mermaid
flowchart TD
    Main["src/main.cpp"] --> App["Application (RAII GLFW + OpenGL 3.3)"]
    App --> UI["Dear ImGui UI & Telemetry HUD"]
    App --> Render["FluidRenderer (Fullscreen Quad + Colormaps)"]
    App --> Particles["ParticleSystem (Lagrangian Tracers)"]
    App --> Sim["ISimulationBackend"]

    Sim --> CPU["CpuFluidSolver (Stable Fluids)"]
    Sim --> GPU["GpuFluidSolver (OpenGL 3.3 FBO Ping-Pong)"]

    CPU --> Grid["Grid2D / FluidState"]
    Tests["CTest (test_solver)"] --> CPU
    Bench["inkflow_bench"] --> CPU
```

See **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** for the full design breakdown.

### Repository Layout

| Path | Purpose |
| :--- | :--- |
| `include/inkflow/` | Public headers (`app/`, `sim/`, `render/`, `bench/`) |
| `src/app/` | RAII GLFW windowing, OpenGL context lifecycle, input handling, and main loop |
| `src/sim/` | `ISimulationBackend`, `CpuFluidSolver`, `GpuFluidSolver`, `ParticleSystem` |
| `src/render/` | `FluidRenderer` (shaders, fullscreen quad, float textures, overlays) |
| `src/bench/` | Headless benchmark runner, `RollingAverage`, CSV & Markdown formatters |
| `third_party/` | Vendored `glad` (OpenGL 3.3 Core) and `imgui` (v1.91.9) |
| `tests/` | CTest numerical validation and regression tests |
| `docs/` | Deep-dive documentation and generated simulation snapshots |
| `CMakeLists.txt` | C++20 CMake build (`inkflow_core`, `inkflow`, `inkflow_bench`, `test_solver`) |

---

## Build Instructions

### Prerequisites

- **C++20 compiler** (GCC 11+, Clang 14+, or MSVC 2022)
- **CMake 3.20+**
- **Ninja** (recommended)
- **GLFW 3.3+**
- **GLM**
- **OpenGL 3.3 Core** driver/headers

> **Note:** GLAD and Dear ImGui (GLFW + OpenGL3 backends) are vendored under `third_party/`.

### Linux (Ubuntu / Debian)

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build libglfw3-dev libglm-dev libgl1-mesa-dev

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/inkflow
```

### Windows (PowerShell + vcpkg + Ninja)

```powershell
# Install dependencies via vcpkg
vcpkg install glfw3 glm

cmake -S . -B build -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
ctest --test-dir build --output-on-failure
.\build\inkflow.exe
```

### CMake Options

| Option | Default | Description |
| :--- | :---: | :--- |
| `INKFLOW_BUILD_TESTS` | `ON` | Build the CTest unit test suite under `tests/` |

---

## Interactive Controls

| Input | Action |
| :--- | :--- |
| **Left Mouse Drag (LMB)** | Inject colored dye into the fluid field |
| **Right Mouse Drag (RMB)** | Apply directional velocity force (momentum splat) |
| **Play / Pause / Single Step** | Pause simulation or advance a single timestep |
| **Reset / Clear Dye** | Reset velocity & pressure or clear dye concentration |
| **Visualization Mode** | Switch between `Dye`, `Density`, `VelocityMagnitude`, `Pressure`, `Divergence` |
| **Color Palette** | Choose `Classic`, `Inferno`, `Ocean`, `Neon`, or `Grayscale` |
| **Obstacle Presets** | Toggle `None`, `Circle`, or `Box` interior obstacles |
| **Overlays** | Toggle velocity vector glyphs and Lagrangian tracer particles |
| **Simulation Sliders** | Grid resolution (`64`/`128`/`192`), pressure iterations, viscosity, diffusion, vorticity confinement, injection radius, force strength, exposure |

---

## Mathematical Overview

INKFLOW solves the 2D **incompressible Navier–Stokes equations** on an Eulerian grid using Jos Stam's **Stable Fluids** fractional-step method:

$$\frac{\partial \mathbf{u}}{\partial t} + (\mathbf{u} \cdot \nabla)\mathbf{u} = -\frac{1}{\rho}\nabla p + \nu \nabla^2 \mathbf{u} + \mathbf{f}, \qquad \nabla \cdot \mathbf{u} = 0$$

$$\frac{\partial c}{\partial t} + (\mathbf{u} \cdot \nabla)c = \kappa \nabla^2 c + s$$

Each timestep applies external forces, optional vorticity confinement, implicit diffusion, pressure projection (divergence + Jacobi Poisson solve + gradient subtraction), semi-Lagrangian advection, and solid-wall boundary enforcement. For the complete derivation, discretization stencils, CFL discussion, and stability analysis, see **[docs/MATH.md](docs/MATH.md)**.

---

## Benchmark Results

Measured with `./build/inkflow_bench` in a `Release` build (`CpuFluidSolver`, 30 steps per configuration with warmup):

| Resolution | Iters | Steps | Mean (ms) | Min (ms) | Max (ms) | FPS | Mean Div | Max Div | Mem (KB) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 64×64 | 20 | 30 | 3.526 | 2.999 | 4.435 | 283.6 | 2.07e+01 | 1.24e+03 | 224.0 |
| 64×64 | 40 | 30 | 4.253 | 3.961 | 4.850 | 235.1 | 2.13e+01 | 1.14e+03 | 224.0 |
| 64×64 | 80 | 30 | 6.447 | 5.907 | 7.145 | 155.1 | 2.41e+01 | 1.05e+03 | 224.0 |
| 128×128 | 20 | 30 | 13.713 | 13.095 | 13.951 | 72.9 | 3.12e+01 | 1.83e+03 | 896.0 |
| 128×128 | 40 | 30 | 17.522 | 16.901 | 19.230 | 57.1 | 3.13e+01 | 1.95e+03 | 896.0 |
| 128×128 | 80 | 30 | 27.573 | 25.715 | 32.230 | 36.3 | 3.08e+01 | 2.72e+03 | 896.0 |
| 256×256 | 20 | 30 | 56.721 | 51.651 | 77.751 | 17.6 | 3.81e+01 | 3.74e+03 | 3584.0 |
| 256×256 | 40 | 30 | 85.290 | 74.434 | 96.423 | 11.7 | 4.29e+01 | 3.90e+03 | 3584.0 |
| 256×256 | 80 | 30 | 137.140 | 123.949 | 148.610 | 7.3 | 4.35e+01 | 3.54e+03 | 3584.0 |

### Reproduce

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/inkflow_bench
```

Running `inkflow_bench` prints the Markdown table above and writes raw results to `benchmark_results.csv`.

---

## Troubleshooting / FAQ

- **Running over SSH or in a headless environment**
  - `inkflow` requires an OpenGL 3.3 Core context. Over SSH, use X11 forwarding or a virtual framebuffer (`xvfb-run -a ./build/inkflow`), or run the headless targets directly: `ctest --test-dir build --output-on-failure` and `./build/inkflow_bench`.
- **Wayland / X11 issues on Linux**
  - If GLFW fails to initialize under Wayland, force XWayland with `XDG_SESSION_TYPE=x11 ./build/inkflow` (or install `libwayland-dev` and `libxkbcommon-dev` when building GLFW from source).
- **OpenGL 3.3 Core fallback on software renderers**
  - Under Mesa llvmpipe (e.g., containers/VMs), ensure `libgl1-mesa-dri` is installed and set `MESA_GL_VERSION_OVERRIDE=3.3` if your driver advertises a lower default core profile.
- **GLM not found during CMake configure**
  - On Ubuntu/Debian install `libglm-dev`. On Windows with vcpkg, pass `-DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"`.

---

## Known Limitations

- **Numerical Diffusion**: First-order semi-Lagrangian advection with bilinear interpolation introduces damping of fine eddies over time. Vorticity confinement mitigates this visually but is non-conservative.
- **Jacobi Iteration Count Trade-Off**: Low Jacobi iteration counts leave residual divergence, while high counts improve incompressibility at a linear performance cost.
- **OpenGL 3.3 FBO vs. Compute Shaders**: Targeting OpenGL 3.3 Core maximizes cross-platform driver compatibility, but uses fragment-shader FBO ping-pong passes instead of OpenGL 4.3+ compute shaders with shared memory.

---

## Future Development Roadmap

Completed baseline milestones (**M1–M9**) are tracked in **[PLAN.md](PLAN.md)**. Planned future milestones include:

- **M10 — Multithreaded / SIMD CPU Backend**: OpenMP or thread-pool row partitioning and AVX2/NEON vectorization for `CpuFluidSolver`.
- **M11 — GPU Backend Live Toggle & Runtime Comparison**: Seamless runtime switching between `CpuFluidSolver` and `GpuFluidSolver` with side-by-side timing/divergence comparison.
- **M12 — Multigrid / PCG Pressure Solver & Staggered MAC Grid**: Faster convergence for the Poisson solve and reduced checkerboard pressure artifacts.
- **M13 — Interactive Obstacle Painting & Preset Scenes**: Freehand brush/eraser for arbitrary obstacle masks plus built-in flow scenes (Kármán vortex street, lid-driven cavity, twin jets).
- **M14 — Recording / GIF Export & Automated CI Benchmarks**: In-app frame capture to PNG/GIF and GitHub Actions regression tracking for `inkflow_bench`.
- **M15 — 3D Extension / WebGL2 Port**: Volumetric 3D Eulerian solver or Emscripten + WebGL2 browser build.

---

## License

This project is licensed under the **MIT License** — see [LICENSE](LICENSE) for details.
