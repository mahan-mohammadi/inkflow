#pragma once

#include <string>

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
 * GLAD function loader, and Dear ImGui lifecycle.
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
    void initWindow();
    void initImGui();
    void shutdownImGui() noexcept;
    void shutdownWindow() noexcept;

    void renderHud();

    AppConfig m_config;
    GLFWwindow* m_window = nullptr;
    bool m_imguiInitialized = false;
    bool m_glfwInitialized = false;
};

} // namespace inkflow::app
