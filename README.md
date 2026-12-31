# INKFLOW

A high-performance, interactive 2D incompressible Eulerian fluid simulation engine written in **C++20** with **OpenGL 3.3 Core**, **GLFW**, **GLAD**, **GLM**, and **Dear ImGui**.

![INKFLOW Demo](docs/media/inkflow-demo.gif)
<!-- Replace placeholders above/below with real captures once rendered -->
| Dye & Vorticity | Velocity Field | Obstacles |
| :---: | :---: | :---: |
| ![Dye placeholder](docs/media/dye-vorticity.png) | ![Velocity placeholder](docs/media/velocity-field.png) | ![Obstacles placeholder](docs/media/obstacles.png) |

---

## Features

- **Dual Simulation Backends** (behind a common `ISimulationBackend` interface):
  - **CPU Reference Solver**: Deterministic Stable Fluids solver in C++20 for correctness, headless testing, and numerical validation.
  - **GPU FBO Ping-Pong Solver** *(planned / Milestone 7)*: GLSL fragment-shader solver on OpenGL 3.3 Core with runtime CPU/GPU backend switching.
- **Visualization Modes**: Dye density, velocity magnitude, velocity vector glyphs, vorticity (curl), divergence, and pressure fields with configurable colormaps.
- **Interactive Obstacles**: Real-time obstacle brushing with proper solid-wall boundary enforcement.
- **Vorticity Confinement**: Restores small-scale swirling detail dissipated by numerical diffusion.
- **Particle Tracing** *(roadmap / extended diagnostics)*: Advected Lagrangian tracer particles over the Eulerian velocity field.
- **Benchmarking Suite** *(Milestone 8)*: Automated CPU vs. GPU throughput benchmarks across grid resolutions with timing instrumentation.
- **Unit-Tested Core**: CTest suite verifying advection stability, divergence reduction, mass conservation, and boundary conditions.

---

## Architecture

```mermaid
flowchart TD
    Main["src/main.cpp"] --> App["Application (RAII GLFW + OpenGL 3.3)"]
    App --> UI["Dear ImGui UI & HUD"]
    App --> Render["Renderer (Fullscreen Quad + Colormaps)"]
    App --> Sim["ISimulationBackend"]

    Sim --> CPU["CpuFluidSolver (Stable Fluids)"]
    Sim --> GPU["GpuFluidSolver (OpenGL 3.3 FBO Ping-Pong)"]

    CPU --> Grid["Grid2D / FluidState"]
    Tests["CTest Unit Tests"] --> CPU
    Bench["Benchmark Harness"] --> Sim
```

### Repository Layout

| Path | Purpose |
| :--- | :--- |
| `include/` | Public headers (`app/`, `sim/`, etc.) |
| `src/app/` | RAII GLFW windowing, OpenGL context lifecycle, input handling, and main loop |
| `src/sim/` | `ISimulationBackend`, `CpuFluidSolver`, and future GPU backend |
| `third_party/` | Vendored `glad` (OpenGL 3.3 Core) and `imgui` (v1.91.9) |
| `tests/` | CTest numerical validation and regression tests |
| `CMakeLists.txt` | C++20 CMake build (`inkflow_core`, `inkflow`, tests) |
| `PLAN.md` | Milestone roadmap and architectural baseline |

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
| **Left Mouse Drag (LMB)** | Inject dye / ink into the fluid field |
| **Right Mouse Drag (RMB)** | Apply directional velocity force (momentum splat) |
| **Obstacle Brush** *(UI mode)* | Paint/erase solid no-slip obstacle cells |
| **ImGui Inspector Panel** | Tune viscosity, diffusion, solver iterations, vorticity confinement, timestep (`dt`), colormap, visualization mode, and presets |
| **Pause / Step / Reset** | Pause simulation, advance a single timestep, or clear all fields |

---

## Mathematical Formulation

INKFLOW solves the 2D **incompressible Navier-Stokes equations** on an Eulerian grid:

**Momentum Conservation**

$$\frac{\partial \mathbf{u}}{\partial t} + (\mathbf{u} \cdot \nabla)\mathbf{u} = -\frac{1}{\rho}\nabla p + \nu \nabla^2 \mathbf{u} + \mathbf{f}$$

**Incompressibility (Divergence-Free Constraint)**

$$\nabla \cdot \mathbf{u} = 0$$

**Passive Scalar (Dye) Transport**

$$\frac{\partial c}{\partial t} + (\mathbf{u} \cdot \nabla)c = \kappa \nabla^2 c + s$$

Where:
- $\mathbf{u} = (u, v)$ is the 2D velocity field,
- $p$ is the pressure field,
- $\rho$ is the constant fluid density,
- $\nu$ is the kinematic viscosity,
- $\mathbf{f}$ represents external forces (user input, vorticity confinement),
- $c$ is dye concentration, $\kappa$ is dye diffusivity, and $s$ is dye source injection.

---

## Numerical Algorithm

Each simulation step follows Jos Stam's **Stable Fluids** fractional-step method:

1. **External Forces & Sources**: Add mouse force impulses $\mathbf{f}$ and dye splats $s$ into the velocity and density fields.
2. **Vorticity Confinement** *(optional)*: Compute scalar curl $\omega = \nabla \times \mathbf{u}$, derive the normalized vorticity gradient $\mathbf{N} = \frac{\nabla |\omega|}{\|\nabla |\omega|\|}$, and inject $\mathbf{f}_{\text{conf}} = \varepsilon \, h \, (\mathbf{N} \times \omega)$ to counteract numerical dissipation.
3. **Implicit Diffusion**: Solve $(I - \nu \Delta t \nabla^2)\mathbf{u}^* = \mathbf{u}^n$ (and similarly for dye with $\kappa$) using iterative relaxation (Jacobi / Gauss-Seidel), ensuring unconditional stability even for large $\nu$ or $\Delta t$.
4. **Projection (Pressure Solve)**:
   - Compute divergence $d = \nabla \cdot \mathbf{u}^*$.
   - Solve the Poisson equation $\nabla^2 p = d$ iteratively with Jacobi relaxation:
     $$p_{i,j}^{(k+1)} = \frac{p_{i-1,j}^{(k)} + p_{i+1,j}^{(k)} + p_{i,j-1}^{(k)} + p_{i,j+1}^{(k)} - h^2 d_{i,j}}{4}$$
   - Subtract the pressure gradient to enforce incompressibility: $\mathbf{u}^{n+1} = \mathbf{u}^* - \nabla p$.
5. **Semi-Lagrangian Advection**: For each cell center $\mathbf{x}$, trace backward along the velocity field $\mathbf{x}_{\text{prev}} = \mathbf{x} - \Delta t \, \mathbf{u}(\mathbf{x})$ and bilinearly interpolate the previous field value. This is unconditionally stable regardless of CFL number.
6. **Boundary Conditions**: Enforce no-slip / zero-normal-velocity walls at the domain borders and interior obstacle cells, and Neumann ($\frac{\partial p}{\partial n} = 0$) pressure boundary conditions during projection.

---

## Benchmarking

Benchmarks measure per-step simulation throughput (ms/step and steps/sec) across grid resolutions (e.g., `64×64`, `128×128`, `256×256`, `512×512`) and Jacobi iteration counts in a `Release` build:

- **Warm-up**: Discard initial warmup frames to eliminate cold-cache and driver JIT noise.
- **Timing**: Use steady monotonic CPU timers (`std::chrono::steady_clock`) for the CPU backend and GPU timer queries / explicit sync for the GPU backend.
- **Metrics**: Report mean, median, and p95 step time alongside residual divergence $\|\nabla \cdot \mathbf{u}\|_\infty$.

Reproduce the current test and benchmark build:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure --verbose
```

---

## Known Limitations

- **Numerical Diffusion**: First-order semi-Lagrangian advection with bilinear interpolation introduces noticeable damping of fine eddies over time. Vorticity confinement mitigates this visually but is non-conservative.
- **Jacobi Iteration Count Trade-Off**: Low Jacobi iteration counts leave residual divergence (making the fluid slightly compressible), while high counts improve incompressibility at a direct linear performance cost.
- **OpenGL 3.3 FBO vs. Compute Shaders**: Targeting OpenGL 3.3 Core maximizes cross-platform driver compatibility (including macOS), but requires fragment-shader FBO ping-pong passes instead of OpenGL 4.3+ compute shaders with shared memory.

---

## Roadmap

- [x] **Milestone 1**: Project infrastructure, CMake/Ninja C++20 build, vendored GLAD & Dear ImGui, RAII `Application` window
- [x] **Milestone 2**: `Grid2D`, `FluidState`, `CpuFluidSolver` (Stable Fluids), and numerical validation unit tests
- [ ] **Milestone 3**: Interactive fullscreen quad rendering & colormaps
- [ ] **Milestone 4**: Mouse dye/force splatting, obstacle brush, pause/step/reset
- [ ] **Milestone 5**: ImGui simulation inspector & presets
- [ ] **Milestone 6**: Visualization modes & live diagnostics (divergence, vorticity, pressure)
- [ ] **Milestone 7**: OpenGL 3.3 FBO ping-pong GPU backend & runtime CPU/GPU switching
- [ ] **Milestone 8**: Automated CPU vs. GPU benchmarks & profiling
- [ ] **Milestone 9**: Media captures, release packaging, and final polish

---

## License

This project is licensed under the **MIT License** — see [LICENSE](LICENSE) for details.
