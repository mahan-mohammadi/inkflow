#pragma once

#include "inkflow/bench/Benchmark.hpp"
#include "inkflow/render/FluidRenderer.hpp"
#include "inkflow/sim/CpuFluidSolver.hpp"
#include "inkflow/sim/ISimulationBackend.hpp"
#include "inkflow/sim/ParticleSystem.hpp"

#include <string>
#include <vector>

struct GLFWwindow;

namespace inkflow::app {

struct AppConfig {
    std::string title = "INKFLOW — 2D Fluid Simulation";
    int width = 1280;
    int height = 720;
    bool vsync = true;
};

/**
 * RAII application wrapper owning the GLFW window, OpenGL 3.3 Core context,
 * GLAD function loader, Dear ImGui lifecycle, CPU fluid solver, tracer particles,
 * and FluidRenderer.
 */
class Application {
public:
    explicit Application(AppConfig config = {});
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    /// Runs the main loop and returns a process exit code.
    int run();

private:
    enum class ObstaclePreset {
        None = 0,
        Circle = 1,
        Box = 2
    };

    void initWindow();
    void initImGui();
    void initSimulation();
    void shutdownImGui() noexcept;
    void shutdownWindow() noexcept;

    void handleInput();
    void applyObstaclePreset(ObstaclePreset preset);
    void renderControls();

    AppConfig m_config;
    GLFWwindow* m_window = nullptr;
    bool m_imguiInitialized = false;
    bool m_glfwInitialized = false;

    sim::CpuFluidSolver m_solver{128, 128};
    sim::SimulationParams m_params{};
    sim::ParticleSystem m_particles{1024};
    render::FluidRenderer m_renderer{};
    render::RenderSettings m_renderSettings{};
    std::vector<render::TracerParticle> m_renderParticles{};

    bench::RollingAverage m_simTimeAvg{60};
    bench::RollingAverage m_renderTimeAvg{60};
    bench::RollingAverage m_fpsAvg{60};
    bench::FrameMetrics m_metrics{};
    sim::DivergenceStats m_divStats{};

    bool m_paused = false;
    bool m_singleStep = false;
    int m_resolutionIndex = 1; // 0: 64, 1: 128, 2: 192
    ObstaclePreset m_obstaclePreset = ObstaclePreset::None;
    float m_injectionRadius = 0.035f;
    float m_forceStrength = 180.0f;
    float m_dyeColor[3] = {0.25f, 0.78f, 1.0f};

    bool m_hasPrevCursor = false;
    double m_prevCursorX = 0.0;
    double m_prevCursorY = 0.0;
};

} // namespace inkflow::app
