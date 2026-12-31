#pragma once

#include "inkflow/sim/FluidState.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace inkflow::render {

enum class VisualizationMode {
    Dye,
    Density,
    VelocityMagnitude,
    Pressure,
    Divergence
};

enum class ColorPalette {
    Classic,
    Inferno,
    Ocean,
    Neon,
    Grayscale
};

struct RenderSettings {
    VisualizationMode mode = VisualizationMode::Dye;
    ColorPalette palette = ColorPalette::Classic;
    float exposure = 1.0f;
    float contrast = 1.0f;
    bool showVelocityVectors = false;
    int velocityVectorStride = 8;
    float velocityVectorScale = 0.04f;
    bool showParticles = false;
};

struct TracerParticle {
    float x = 0.0f;
    float y = 0.0f;
};

/**
 * OpenGL 3.3 Core fluid field renderer.
 * Manages RAII shader programs, fullscreen quad geometry, floating-point/RGBA
 * field textures, and optional velocity vector / tracer particle overlays.
 */
class FluidRenderer {
public:
    FluidRenderer() = default;
    ~FluidRenderer();

    FluidRenderer(const FluidRenderer&) = delete;
    FluidRenderer& operator=(const FluidRenderer&) = delete;
    FluidRenderer(FluidRenderer&& other) noexcept;
    FluidRenderer& operator=(FluidRenderer&& other) noexcept;

    /** Initialize OpenGL shaders, VAOs, VBOs, and textures. Requires an active GL 3.3 Core context. */
    bool initialize();

    /** Release all owned OpenGL resources. */
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return initialized_; }

    /**
     * Render a FluidState to the currently bound framebuffer.
     * @param state Fluid simulation grids to visualize.
     * @param viewportWidth Viewport width in pixels.
     * @param viewportHeight Viewport height in pixels.
     * @param settings Visualization mode, palette, exposure, contrast, overlays.
     * @param particles Optional tracer particles in normalized [0, 1] UV space.
     */
    void render(const sim::FluidState& state,
                int viewportWidth,
                int viewportHeight,
                const RenderSettings& settings = {},
                const std::vector<TracerParticle>& particles = {});

    /**
     * Convenience overload for rendering a GPU texture directly (e.g. from GpuFluidSolver).
     */
    void renderTexture(std::uint32_t dyeTexId,
                       std::uint32_t velocityTexId,
                       std::uint32_t pressureTexId,
                       std::uint32_t divergenceTexId,
                       std::uint32_t solidTexId,
                       int viewportWidth,
                       int viewportHeight,
                       const RenderSettings& settings = {});

private:
    bool compileShaders();
    void ensureTextures(std::size_t width, std::size_t height);
    void uploadState(const sim::FluidState& state);
    void drawFieldQuad(std::uint32_t dyeTex,
                       std::uint32_t velocityTex,
                       std::uint32_t pressureTex,
                       std::uint32_t divergenceTex,
                       std::uint32_t solidTex,
                       const RenderSettings& settings);
    void drawVelocityOverlay(const sim::FluidState& state, const RenderSettings& settings);
    void drawParticleOverlay(const std::vector<TracerParticle>& particles);

    bool initialized_ = false;
    std::size_t texWidth_ = 0;
    std::size_t texHeight_ = 0;

    // Shader programs
    std::uint32_t fieldProgram_ = 0;
    std::uint32_t overlayProgram_ = 0;

    // Fullscreen quad
    std::uint32_t quadVao_ = 0;
    std::uint32_t quadVbo_ = 0;

    // Dynamic overlay geometry
    std::uint32_t lineVao_ = 0;
    std::uint32_t lineVbo_ = 0;
    std::uint32_t pointVao_ = 0;
    std::uint32_t pointVbo_ = 0;

    // Uploaded simulation textures
    std::uint32_t dyeTex_ = 0;
    std::uint32_t velocityTex_ = 0;
    std::uint32_t pressureTex_ = 0;
    std::uint32_t divergenceTex_ = 0;
    std::uint32_t solidTex_ = 0;

    // CPU staging buffers to avoid per-frame allocations
    std::vector<float> dyeBuffer_;
    std::vector<float> velocityBuffer_;
    std::vector<float> solidBuffer_;
    std::vector<float> lineVertices_;
};

} // namespace inkflow::render
