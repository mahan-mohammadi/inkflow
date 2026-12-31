#include "inkflow/app/Application.hpp"

#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace inkflow::app {

namespace {

constexpr int kResolutions[] = {64, 128, 192};
constexpr const char* kResolutionLabels[] = {"64 x 64", "128 x 128", "192 x 192"};
constexpr const char* kVizModes[] = {"Dye", "Density", "Velocity Magnitude", "Pressure", "Divergence"};
constexpr const char* kPalettes[] = {"Classic", "Inferno", "Ocean", "Neon", "Grayscale"};

void glfwErrorCallback(int error, const char* description) {
    std::fprintf(stderr, "[GLFW Error %d] %s\n", error, description);
}

void framebufferSizeCallback(GLFWwindow* /*window*/, int width, int height) {
    glViewport(0, 0, width, height);
}

} // namespace

Application::Application(AppConfig config)
    : m_config(std::move(config)) {
    initWindow();
    initImGui();
    initSimulation();
}

Application::~Application() {
    m_renderer.shutdown();
    shutdownImGui();
    shutdownWindow();
}

void Application::initWindow() {
    glfwSetErrorCallback(glfwErrorCallback);

    if (glfwInit() != GLFW_TRUE) {
        throw std::runtime_error("Failed to initialize GLFW");
    }
    m_glfwInitialized = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif

    m_window = glfwCreateWindow(
        m_config.width,
        m_config.height,
        m_config.title.c_str(),
        nullptr,
        nullptr
    );
    if (!m_window) {
        shutdownWindow();
        throw std::runtime_error("Failed to create GLFW window (OpenGL 3.3 Core)");
    }

    glfwMakeContextCurrent(m_window);
    glfwSwapInterval(m_config.vsync ? 1 : 0);
    glfwSetFramebufferSizeCallback(m_window, framebufferSizeCallback);

    const int glVersion = gladLoadGL(glfwGetProcAddress);
    if (glVersion == 0) {
        shutdownWindow();
        throw std::runtime_error("Failed to initialize GLAD OpenGL loader");
    }

    int fbWidth = 0;
    int fbHeight = 0;
    glfwGetFramebufferSize(m_window, &fbWidth, &fbHeight);
    glViewport(0, 0, fbWidth, fbHeight);
}

void Application::initImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.WindowBorderSize = 1.0f;

    ImGui_ImplGlfw_InitForOpenGL(m_window, true);
    ImGui_ImplOpenGL3_Init("#version 330 core");

    m_imguiInitialized = true;
}

void Application::initSimulation() {
    if (!m_renderer.initialize()) {
        throw std::runtime_error("Failed to initialize FluidRenderer");
    }
    m_particles.reset(&m_solver.state());
    m_metrics.width = m_solver.width();
    m_metrics.height = m_solver.height();
    m_metrics.pressureIterations = m_params.pressureIterations;
    m_metrics.estimatedMemoryBytes = bench::estimateSolverMemoryBytes(m_solver.width(), m_solver.height());
}

void Application::shutdownImGui() noexcept {
    if (!m_imguiInitialized) {
        return;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    m_imguiInitialized = false;
}

void Application::shutdownWindow() noexcept {
    if (m_window) {
        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }
    if (m_glfwInitialized) {
        glfwTerminate();
        m_glfwInitialized = false;
    }
}

void Application::applyObstaclePreset(ObstaclePreset preset) {
    m_obstaclePreset = preset;
    m_solver.clearObstacles();
    if (preset == ObstaclePreset::Circle) {
        m_solver.setCircleObstacle(0.5f, 0.5f, 0.12f);
    } else if (preset == ObstaclePreset::Box) {
        m_solver.setBoxObstacle(0.4f, 0.4f, 0.6f, 0.6f);
    }
}

void Application::handleInput() {
    if (ImGui::GetIO().WantCaptureMouse) {
        m_hasPrevCursor = false;
        return;
    }

    int winW = 0;
    int winH = 0;
    glfwGetWindowSize(m_window, &winW, &winH);
    if (winW <= 0 || winH <= 0) {
        return;
    }

    double cx = 0.0;
    double cy = 0.0;
    glfwGetCursorPos(m_window, &cx, &cy);

    const bool lmbDown = glfwGetMouseButton(m_window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    const bool rmbDown = glfwGetMouseButton(m_window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;

    const float u = std::clamp(static_cast<float>(cx / winW), 0.0f, 1.0f);
    const float v = std::clamp(1.0f - static_cast<float>(cy / winH), 0.0f, 1.0f);

    if (lmbDown) {
        m_solver.injectDye(u, v, m_dyeColor[0], m_dyeColor[1], m_dyeColor[2], m_injectionRadius);
    }

    if (rmbDown && m_hasPrevCursor) {
        const float dx = static_cast<float>((cx - m_prevCursorX) / winW);
        const float dy = static_cast<float>(-(cy - m_prevCursorY) / winH);
        m_solver.injectForce(u, v, dx * m_forceStrength, dy * m_forceStrength, m_injectionRadius);
    }

    m_prevCursorX = cx;
    m_prevCursorY = cy;
    m_hasPrevCursor = true;
}

void Application::renderControls() {
    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.86f);

    if (!ImGui::Begin("INKFLOW Controls")) {
        ImGui::End();
        return;
    }

    // Playback controls
    if (ImGui::Button(m_paused ? "Play" : "Pause", ImVec2(64.0f, 0.0f))) {
        m_paused = !m_paused;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step", ImVec2(60.0f, 0.0f))) {
        m_singleStep = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset", ImVec2(64.0f, 0.0f))) {
        m_solver.reset();
        applyObstaclePreset(m_obstaclePreset);
        m_particles.reset(&m_solver.state());
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Dye")) {
        m_solver.clearDye();
    }

    ImGui::Separator();
    ImGui::Text("Visualization");
    int modeIdx = static_cast<int>(m_renderSettings.mode);
    if (ImGui::Combo("Mode", &modeIdx, kVizModes, IM_ARRAYSIZE(kVizModes))) {
        m_renderSettings.mode = static_cast<render::VisualizationMode>(modeIdx);
    }
    int paletteIdx = static_cast<int>(m_renderSettings.palette);
    if (ImGui::Combo("Palette", &paletteIdx, kPalettes, IM_ARRAYSIZE(kPalettes))) {
        m_renderSettings.palette = static_cast<render::ColorPalette>(paletteIdx);
    }
    ImGui::SliderFloat("Exposure", &m_renderSettings.exposure, 0.1f, 4.0f, "%.2f");
    ImGui::Checkbox("Velocity Vectors", &m_renderSettings.showVelocityVectors);
    ImGui::SameLine();
    ImGui::Checkbox("Particles", &m_renderSettings.showParticles);

    ImGui::Separator();
    ImGui::Text("Obstacles");
    if (ImGui::Button("None", ImVec2(72.0f, 0.0f))) {
        applyObstaclePreset(ObstaclePreset::None);
    }
    ImGui::SameLine();
    if (ImGui::Button("Circle", ImVec2(72.0f, 0.0f))) {
        applyObstaclePreset(ObstaclePreset::Circle);
    }
    ImGui::SameLine();
    if (ImGui::Button("Box", ImVec2(72.0f, 0.0f))) {
        applyObstaclePreset(ObstaclePreset::Box);
    }

    ImGui::Separator();
    ImGui::Text("Simulation");
    if (ImGui::Combo("Resolution", &m_resolutionIndex, kResolutionLabels, IM_ARRAYSIZE(kResolutionLabels))) {
        const auto res = static_cast<std::size_t>(kResolutions[m_resolutionIndex]);
        m_solver.resize(res, res);
        applyObstaclePreset(m_obstaclePreset);
        m_particles.reset(&m_solver.state());
        m_metrics.width = res;
        m_metrics.height = res;
        m_metrics.estimatedMemoryBytes = bench::estimateSolverMemoryBytes(res, res);
    }
    if (ImGui::SliderInt("Pressure Iters", &m_params.pressureIterations, 10, 120)) {
        m_metrics.pressureIterations = m_params.pressureIterations;
    }
    ImGui::SliderFloat("Viscosity", &m_params.viscosity, 0.0f, 0.01f, "%.5f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Diffusion", &m_params.diffusion, 0.0f, 0.01f, "%.5f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Vorticity", &m_params.vorticityConfinement, 0.0f, 30.0f, "%.1f");

    ImGui::Separator();
    ImGui::Text("Brush (LMB: Dye, RMB: Force)");
    ImGui::ColorEdit3("Dye Color", m_dyeColor);
    ImGui::SliderFloat("Radius", &m_injectionRadius, 0.01f, 0.15f, "%.3f");
    ImGui::SliderFloat("Force", &m_forceStrength, 10.0f, 500.0f, "%.0f");

    ImGui::Separator();
    ImGui::Text("Telemetry");
    ImGui::Text("FPS: %.1f", m_fpsAvg.average());
    ImGui::Text("Sim: %.2f ms | Render: %.2f ms", m_simTimeAvg.average(), m_renderTimeAvg.average());
    const double memKb = static_cast<double>(m_metrics.estimatedMemoryBytes) / 1024.0;
    if (memKb >= 1024.0) {
        ImGui::Text("Grid: %zux%zu | Mem: %.2f MB", m_metrics.width, m_metrics.height, memKb / 1024.0);
    } else {
        ImGui::Text("Grid: %zux%zu | Mem: %.1f KB", m_metrics.width, m_metrics.height, memKb);
    }
    ImGui::Text("Div mean: %.5f | max: %.5f", m_divStats.meanAbs, m_divStats.maxAbs);

    ImGui::End();
}

int Application::run() {
    using Clock = std::chrono::steady_clock;

    while (!glfwWindowShouldClose(m_window)) {
        const auto frameStart = Clock::now();
        glfwPollEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        handleInput();

        // Simulation step
        const auto simStart = Clock::now();
        if (!m_paused || m_singleStep) {
            m_solver.step(m_params);
            if (m_renderSettings.showParticles) {
                m_particles.update(m_solver.state(), m_params.dt);
            }
            m_divStats = m_solver.computeDivergenceStats();
            m_singleStep = false;
        }
        const auto simEnd = Clock::now();
        const double simMs = std::chrono::duration<double, std::milli>(simEnd - simStart).count();
        m_simTimeAvg.push(simMs);

        // Prepare tracer particle overlay positions if enabled
        m_renderParticles.clear();
        if (m_renderSettings.showParticles) {
            const auto& pts = m_particles.particles();
            m_renderParticles.reserve(pts.size());
            for (const auto& p : pts) {
                m_renderParticles.push_back({p.x, p.y});
            }
        }

        // Render fluid field
        int fbWidth = 0;
        int fbHeight = 0;
        glfwGetFramebufferSize(m_window, &fbWidth, &fbHeight);

        const auto renderStart = Clock::now();
        glClearColor(0.05f, 0.06f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        m_renderer.render(m_solver.state(), fbWidth, fbHeight, m_renderSettings, m_renderParticles);

        renderControls();
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        const auto renderEnd = Clock::now();
        const double renderMs = std::chrono::duration<double, std::milli>(renderEnd - renderStart).count();
        m_renderTimeAvg.push(renderMs);

        glfwSwapBuffers(m_window);

        const auto frameEnd = Clock::now();
        const double frameSec = std::chrono::duration<double>(frameEnd - frameStart).count();
        if (frameSec > 0.0) {
            m_fpsAvg.push(1.0 / frameSec);
        }
    }

    return 0;
}

} // namespace inkflow::app
