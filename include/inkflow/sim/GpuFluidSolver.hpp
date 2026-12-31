#pragma once

#include "inkflow/sim/ISimulationBackend.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace inkflow::sim {

/**
 * OpenGL 3.3 Core GPU fluid solver using FBO ping-pong rendering and fragment shaders.
 * Does NOT use compute shaders.
 */
class GpuFluidSolver final : public ISimulationBackend {
public:
    GpuFluidSolver() = default;
    GpuFluidSolver(std::size_t width, std::size_t height);
    ~GpuFluidSolver() override;

    GpuFluidSolver(const GpuFluidSolver&) = delete;
    GpuFluidSolver& operator=(const GpuFluidSolver&) = delete;

    /** Initialize OpenGL shaders, quad VAO/VBO, and FBO ping-pong targets. */
    bool initialize();

    /** Release all owned OpenGL resources. */
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return initialized_; }

    // ISimulationBackend
    [[nodiscard]] std::string_view name() const noexcept override { return "GPU (OpenGL 3.3 FBO)"; }
    [[nodiscard]] std::size_t width() const noexcept override { return width_; }
    [[nodiscard]] std::size_t height() const noexcept override { return height_; }

    void resize(std::size_t width, std::size_t height) override;
    void reset() override;
    void step(const SimulationParams& params) override;

    void addForce(float u, float v, float fx, float fy, float radius) override;
    void addDye(float u, float v, float r, float g, float b, float radius) override;

    // Texture accessors for direct GPU rendering via FluidRenderer::renderTexture
    [[nodiscard]] std::uint32_t dyeTexture() const noexcept { return dye_.readTex(); }
    [[nodiscard]] std::uint32_t velocityTexture() const noexcept { return velocity_.readTex(); }
    [[nodiscard]] std::uint32_t pressureTexture() const noexcept { return pressure_.readTex(); }
    [[nodiscard]] std::uint32_t divergenceTexture() const noexcept { return divergence_.tex; }
    [[nodiscard]] std::uint32_t solidTexture() const noexcept { return solid_.tex; }

private:
    struct RenderTarget {
        std::uint32_t fbo = 0;
        std::uint32_t tex = 0;
    };

    struct PingPong {
        RenderTarget a;
        RenderTarget b;
        bool readA = true;

        [[nodiscard]] std::uint32_t readTex() const noexcept { return readA ? a.tex : b.tex; }
        [[nodiscard]] std::uint32_t writeFbo() const noexcept { return readA ? b.fbo : a.fbo; }
        void swap() noexcept { readA = !readA; }
    };

    bool compileShaders();
    void allocateTargets();
    void releaseTargets();
    void clearTarget(const RenderTarget& target);
    void drawQuad();

    void passAdvect(PingPong& field, float dt, float dissipation);
    void passDivergence();
    void passJacobiPressure(int iterations);
    void passGradientSubtract();
    void passBoundary(PingPong& field, float scale);
    void passSplat(PingPong& field, float u, float v, float r, float g, float b, float radius);

    std::size_t width_ = 256;
    std::size_t height_ = 256;
    bool initialized_ = false;

    std::uint32_t quadVao_ = 0;
    std::uint32_t quadVbo_ = 0;

    // Fragment shader programs
    std::uint32_t advectProgram_ = 0;
    std::uint32_t divergenceProgram_ = 0;
    std::uint32_t jacobiProgram_ = 0;
    std::uint32_t gradSubProgram_ = 0;
    std::uint32_t boundaryProgram_ = 0;
    std::uint32_t splatProgram_ = 0;

    // FBO targets
    PingPong velocity_;
    PingPong dye_;
    PingPong pressure_;
    RenderTarget divergence_;
    RenderTarget solid_;
};

} // namespace inkflow::sim
