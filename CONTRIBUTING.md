# Contributing to INKFLOW

Thank you for your interest in contributing to **INKFLOW**! Contributions ranging from bug reports and documentation improvements to new solver backends and visualization modes are welcome.

## Development Setup

### Prerequisites

- C++20 compiler (GCC 11+, Clang 14+, or MSVC 2022)
- CMake 3.20+ and Ninja
- GLFW 3.3+, GLM, and OpenGL 3.3 Core headers/drivers

### Build & Test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Before opening a pull request, please ensure the build succeeds cleanly with strict warnings enabled (`-Wall -Wextra -Wpedantic` on GCC/Clang, `/W4` on MSVC) and that all CTest cases pass.

## Code Conventions

- **Standard**: C++20 (`CMAKE_CXX_EXTENSIONS OFF`).
- **Headers**: Public headers live under `include/`, implementations under `src/`.
- **Architecture**: Keep solver logic decoupled from OpenGL rendering and Dear ImGui behind `ISimulationBackend`.
- **Resource Management**: Prefer RAII wrappers for GLFW, OpenGL, and other native handles.
- **Formatting**: Keep formatting consistent with surrounding files (4-space indentation, clear naming, minimal global state).
- **Numerical Changes**: Any change to advection, diffusion, boundary conditions, or pressure projection must include or update unit tests under `tests/`.

## Commit Messages

Follow Conventional Commits where practical:

- `feat(sim): ...` — new simulation feature
- `feat(render): ...` — rendering or shader work
- `fix(...): ...` — bug fix
- `test(...): ...` — unit or validation tests
- `docs: ...` — documentation updates
- `build: ...` — CMake or dependency changes

## Pull Request Checklist

1. Branch from `main` using a descriptive branch name (e.g., `feat/gpu-fbo-backend`).
2. Keep changes focused and minimal.
3. Verify `cmake --build build -j` compiles with no new warnings.
4. Verify `ctest --test-dir build --output-on-failure` passes.
5. Update `README.md` or `PLAN.md` if public behavior, controls, or build steps changed.
