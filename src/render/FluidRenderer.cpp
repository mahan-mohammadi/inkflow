#include "inkflow/render/FluidRenderer.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>

namespace inkflow::render {

namespace {

constexpr const char* kFullscreenVertSrc = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

constexpr const char* kFieldFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uDyeTex;
uniform sampler2D uVelocityTex;
uniform sampler2D uPressureTex;
uniform sampler2D uDivergenceTex;
uniform sampler2D uSolidTex;

uniform int uMode;
uniform int uPalette;
uniform float uExposure;
uniform float uContrast;

vec3 paletteClassic(float t) {
    t = clamp(t, 0.0, 1.0);
    return mix(vec3(0.05, 0.08, 0.16), vec3(0.95, 0.97, 1.0), t);
}

vec3 paletteInferno(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.00, 0.00, 0.02);
    vec3 c1 = vec3(0.34, 0.06, 0.43);
    vec3 c2 = vec3(0.87, 0.32, 0.23);
    vec3 c3 = vec3(0.99, 0.99, 0.64);
    if (t < 0.33) return mix(c0, c1, t / 0.33);
    if (t < 0.66) return mix(c1, c2, (t - 0.33) / 0.33);
    return mix(c2, c3, (t - 0.66) / 0.34);
}

vec3 paletteOcean(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.01, 0.05, 0.15);
    vec3 c1 = vec3(0.00, 0.40, 0.65);
    vec3 c2 = vec3(0.18, 0.80, 0.82);
    vec3 c3 = vec3(0.90, 0.99, 1.00);
    if (t < 0.4) return mix(c0, c1, t / 0.4);
    if (t < 0.75) return mix(c1, c2, (t - 0.4) / 0.35);
    return mix(c2, c3, (t - 0.75) / 0.25);
}

vec3 paletteNeon(float t) {
    t = clamp(t, 0.0, 1.0);
    vec3 c0 = vec3(0.04, 0.02, 0.08);
    vec3 c1 = vec3(0.95, 0.12, 0.65);
    vec3 c2 = vec3(0.10, 0.95, 0.85);
    vec3 c3 = vec3(1.00, 0.95, 0.35);
    if (t < 0.4) return mix(c0, c1, t / 0.4);
    if (t < 0.75) return mix(c1, c2, (t - 0.4) / 0.35);
    return mix(c2, c3, (t - 0.75) / 0.25);
}

vec3 applyPalette(float t, int palette) {
    if (palette == 1) return paletteInferno(t);
    if (palette == 2) return paletteOcean(t);
    if (palette == 3) return paletteNeon(t);
    if (palette == 4) return vec3(clamp(t, 0.0, 1.0));
    return paletteClassic(t);
}

vec3 applyToneMap(vec3 color) {
    color = max(color * uExposure, vec3(0.0));
    color = (color - 0.5) * uContrast + 0.5;
    return clamp(color, 0.0, 1.0);
}

void main() {
    float solid = texture(uSolidTex, vUv).r;
    if (solid > 0.5) {
        // Subtle bevel shading for solid obstacles
        float edge = 0.28 + 0.08 * sin(vUv.x * 120.0 + vUv.y * 120.0);
        FragColor = vec4(vec3(edge, edge * 1.05, edge * 1.15), 1.0);
        return;
    }

    vec3 outColor = vec3(0.0);
    if (uMode == 0) {
        // Dye RGB
        vec3 dye = texture(uDyeTex, vUv).rgb;
        if (uPalette == 4) {
            float luma = dot(dye, vec3(0.299, 0.587, 0.114));
            outColor = vec3(luma);
        } else {
            outColor = dye;
        }
    } else if (uMode == 1) {
        // Density (luminance of dye mapped through palette)
        vec3 dye = texture(uDyeTex, vUv).rgb;
        float density = dot(dye, vec3(0.299, 0.587, 0.114));
        outColor = applyPalette(density, uPalette);
    } else if (uMode == 2) {
        // Velocity magnitude
        vec2 vel = texture(uVelocityTex, vUv).rg;
        float mag = length(vel) * 0.5;
        outColor = applyPalette(mag, uPalette);
    } else if (uMode == 3) {
        // Pressure (signed mapped to [0, 1])
        float p = texture(uPressureTex, vUv).r;
        outColor = applyPalette(p * 2.0 + 0.5, uPalette);
    } else {
        // Divergence (signed mapped to [0, 1])
        float d = texture(uDivergenceTex, vUv).r;
        outColor = applyPalette(d * 4.0 + 0.5, uPalette);
    }

    FragColor = vec4(applyToneMap(outColor), 1.0);
}
)";

constexpr const char* kOverlayVertSrc = R"(#version 330 core
layout(location = 0) in vec2 aPos;
void main() {
    gl_Position = vec4(aPos * 2.0 - 1.0, 0.0, 1.0);
    gl_PointSize = 3.0;
}
)";

constexpr const char* kOverlayFragSrc = R"(#version 330 core
out vec4 FragColor;
uniform vec4 uColor;
void main() {
    FragColor = uColor;
}
)";

std::uint32_t compileShader(GLenum type, const char* source) {
    const std::uint32_t shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(std::max(len, 1)), '\0');
        glGetShaderInfoLog(shader, len, nullptr, log.data());
        std::cerr << "[FluidRenderer] Shader compile error: " << log << '\n';
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

std::uint32_t linkProgram(const char* vertSrc, const char* fragSrc) {
    const std::uint32_t vs = compileShader(GL_VERTEX_SHADER, vertSrc);
    if (!vs) return 0;
    const std::uint32_t fs = compileShader(GL_FRAGMENT_SHADER, fragSrc);
    if (!fs) {
        glDeleteShader(vs);
        return 0;
    }

    const std::uint32_t prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0;
        glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
        std::string log(static_cast<std::size_t>(std::max(len, 1)), '\0');
        glGetProgramInfoLog(prog, len, nullptr, log.data());
        std::cerr << "[FluidRenderer] Program link error: " << log << '\n';
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

std::uint32_t createTexture2D(std::size_t width, std::size_t height, GLint internalFormat, GLenum format, GLenum filter) {
    std::uint32_t tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat,
                 static_cast<GLsizei>(width), static_cast<GLsizei>(height),
                 0, format, GL_FLOAT, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

} // namespace

FluidRenderer::~FluidRenderer() {
    shutdown();
}

FluidRenderer::FluidRenderer(FluidRenderer&& other) noexcept
    : initialized_(std::exchange(other.initialized_, false)),
      texWidth_(std::exchange(other.texWidth_, 0)),
      texHeight_(std::exchange(other.texHeight_, 0)),
      fieldProgram_(std::exchange(other.fieldProgram_, 0)),
      overlayProgram_(std::exchange(other.overlayProgram_, 0)),
      quadVao_(std::exchange(other.quadVao_, 0)),
      quadVbo_(std::exchange(other.quadVbo_, 0)),
      lineVao_(std::exchange(other.lineVao_, 0)),
      lineVbo_(std::exchange(other.lineVbo_, 0)),
      pointVao_(std::exchange(other.pointVao_, 0)),
      pointVbo_(std::exchange(other.pointVbo_, 0)),
      dyeTex_(std::exchange(other.dyeTex_, 0)),
      velocityTex_(std::exchange(other.velocityTex_, 0)),
      pressureTex_(std::exchange(other.pressureTex_, 0)),
      divergenceTex_(std::exchange(other.divergenceTex_, 0)),
      solidTex_(std::exchange(other.solidTex_, 0)),
      dyeBuffer_(std::move(other.dyeBuffer_)),
      velocityBuffer_(std::move(other.velocityBuffer_)),
      solidBuffer_(std::move(other.solidBuffer_)),
      lineVertices_(std::move(other.lineVertices_)) {}

FluidRenderer& FluidRenderer::operator=(FluidRenderer&& other) noexcept {
    if (this != &other) {
        shutdown();
        initialized_ = std::exchange(other.initialized_, false);
        texWidth_ = std::exchange(other.texWidth_, 0);
        texHeight_ = std::exchange(other.texHeight_, 0);
        fieldProgram_ = std::exchange(other.fieldProgram_, 0);
        overlayProgram_ = std::exchange(other.overlayProgram_, 0);
        quadVao_ = std::exchange(other.quadVao_, 0);
        quadVbo_ = std::exchange(other.quadVbo_, 0);
        lineVao_ = std::exchange(other.lineVao_, 0);
        lineVbo_ = std::exchange(other.lineVbo_, 0);
        pointVao_ = std::exchange(other.pointVao_, 0);
        pointVbo_ = std::exchange(other.pointVbo_, 0);
        dyeTex_ = std::exchange(other.dyeTex_, 0);
        velocityTex_ = std::exchange(other.velocityTex_, 0);
        pressureTex_ = std::exchange(other.pressureTex_, 0);
        divergenceTex_ = std::exchange(other.divergenceTex_, 0);
        solidTex_ = std::exchange(other.solidTex_, 0);
        dyeBuffer_ = std::move(other.dyeBuffer_);
        velocityBuffer_ = std::move(other.velocityBuffer_);
        solidBuffer_ = std::move(other.solidBuffer_);
        lineVertices_ = std::move(other.lineVertices_);
    }
    return *this;
}

bool FluidRenderer::initialize() {
    if (initialized_) {
        return true;
    }

    if (!compileShaders()) {
        return false;
    }

    // Fullscreen quad: x, y, u, v
    static constexpr float kQuadVerts[] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };

    glGenVertexArrays(1, &quadVao_);
    glGenBuffers(1, &quadVbo_);
    glBindVertexArray(quadVao_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<const void*>(2 * sizeof(float)));

    glGenVertexArrays(1, &lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glGenVertexArrays(1, &pointVao_);
    glGenBuffers(1, &pointVbo_);
    glBindVertexArray(pointVao_);
    glBindBuffer(GL_ARRAY_BUFFER, pointVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    initialized_ = true;
    return true;
}

void FluidRenderer::shutdown() {
    auto deleteTex = [](std::uint32_t& tex) {
        if (tex) {
            glDeleteTextures(1, &tex);
            tex = 0;
        }
    };
    deleteTex(dyeTex_);
    deleteTex(velocityTex_);
    deleteTex(pressureTex_);
    deleteTex(divergenceTex_);
    deleteTex(solidTex_);

    auto deleteBuf = [](std::uint32_t& buf) {
        if (buf) {
            glDeleteBuffers(1, &buf);
            buf = 0;
        }
    };
    deleteBuf(quadVbo_);
    deleteBuf(lineVbo_);
    deleteBuf(pointVbo_);

    auto deleteVao = [](std::uint32_t& vao) {
        if (vao) {
            glDeleteVertexArrays(1, &vao);
            vao = 0;
        }
    };
    deleteVao(quadVao_);
    deleteVao(lineVao_);
    deleteVao(pointVao_);

    if (fieldProgram_) {
        glDeleteProgram(fieldProgram_);
        fieldProgram_ = 0;
    }
    if (overlayProgram_) {
        glDeleteProgram(overlayProgram_);
        overlayProgram_ = 0;
    }

    texWidth_ = 0;
    texHeight_ = 0;
    initialized_ = false;
}

bool FluidRenderer::compileShaders() {
    fieldProgram_ = linkProgram(kFullscreenVertSrc, kFieldFragSrc);
    if (!fieldProgram_) return false;

    overlayProgram_ = linkProgram(kOverlayVertSrc, kOverlayFragSrc);
    if (!overlayProgram_) {
        glDeleteProgram(fieldProgram_);
        fieldProgram_ = 0;
        return false;
    }
    return true;
}

void FluidRenderer::ensureTextures(std::size_t width, std::size_t height) {
    if (width == 0 || height == 0) return;
    if (width == texWidth_ && height == texHeight_ && dyeTex_ != 0) return;

    auto deleteTex = [](std::uint32_t& tex) {
        if (tex) {
            glDeleteTextures(1, &tex);
            tex = 0;
        }
    };
    deleteTex(dyeTex_);
    deleteTex(velocityTex_);
    deleteTex(pressureTex_);
    deleteTex(divergenceTex_);
    deleteTex(solidTex_);

    dyeTex_ = createTexture2D(width, height, GL_RGBA16F, GL_RGBA, GL_LINEAR);
    velocityTex_ = createTexture2D(width, height, GL_RG16F, GL_RG, GL_LINEAR);
    pressureTex_ = createTexture2D(width, height, GL_R16F, GL_RED, GL_LINEAR);
    divergenceTex_ = createTexture2D(width, height, GL_R16F, GL_RED, GL_LINEAR);
    solidTex_ = createTexture2D(width, height, GL_R16F, GL_RED, GL_NEAREST);

    texWidth_ = width;
    texHeight_ = height;

    const std::size_t count = width * height;
    dyeBuffer_.resize(count * 4);
    velocityBuffer_.resize(count * 2);
    solidBuffer_.resize(count);
}

void FluidRenderer::uploadState(const sim::FluidState& state) {
    const std::size_t w = state.width();
    const std::size_t h = state.height();
    ensureTextures(w, h);
    if (w == 0 || h == 0) return;

    const std::size_t count = w * h;
    for (std::size_t i = 0; i < count; ++i) {
        dyeBuffer_[i * 4 + 0] = state.dyeR.data()[i];
        dyeBuffer_[i * 4 + 1] = state.dyeG.data()[i];
        dyeBuffer_[i * 4 + 2] = state.dyeB.data()[i];
        dyeBuffer_[i * 4 + 3] = 1.0f;

        velocityBuffer_[i * 2 + 0] = state.u.data()[i];
        velocityBuffer_[i * 2 + 1] = state.v.data()[i];

        solidBuffer_[i] = state.solid.data()[i] ? 1.0f : 0.0f;
    }

    const auto gw = static_cast<GLsizei>(w);
    const auto gh = static_cast<GLsizei>(h);

    glBindTexture(GL_TEXTURE_2D, dyeTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, gw, gh, GL_RGBA, GL_FLOAT, dyeBuffer_.data());

    glBindTexture(GL_TEXTURE_2D, velocityTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, gw, gh, GL_RG, GL_FLOAT, velocityBuffer_.data());

    glBindTexture(GL_TEXTURE_2D, pressureTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, gw, gh, GL_RED, GL_FLOAT, state.pressure.data());

    glBindTexture(GL_TEXTURE_2D, divergenceTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, gw, gh, GL_RED, GL_FLOAT, state.divergence.data());

    glBindTexture(GL_TEXTURE_2D, solidTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, gw, gh, GL_RED, GL_FLOAT, solidBuffer_.data());

    glBindTexture(GL_TEXTURE_2D, 0);
}

void FluidRenderer::drawFieldQuad(std::uint32_t dyeTex,
                                  std::uint32_t velocityTex,
                                  std::uint32_t pressureTex,
                                  std::uint32_t divergenceTex,
                                  std::uint32_t solidTex,
                                  const RenderSettings& settings) {
    glUseProgram(fieldProgram_);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, dyeTex);
    glUniform1i(glGetUniformLocation(fieldProgram_, "uDyeTex"), 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, velocityTex);
    glUniform1i(glGetUniformLocation(fieldProgram_, "uVelocityTex"), 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, pressureTex);
    glUniform1i(glGetUniformLocation(fieldProgram_, "uPressureTex"), 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, divergenceTex);
    glUniform1i(glGetUniformLocation(fieldProgram_, "uDivergenceTex"), 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, solidTex);
    glUniform1i(glGetUniformLocation(fieldProgram_, "uSolidTex"), 4);

    glUniform1i(glGetUniformLocation(fieldProgram_, "uMode"), static_cast<int>(settings.mode));
    glUniform1i(glGetUniformLocation(fieldProgram_, "uPalette"), static_cast<int>(settings.palette));
    glUniform1f(glGetUniformLocation(fieldProgram_, "uExposure"), settings.exposure);
    glUniform1f(glGetUniformLocation(fieldProgram_, "uContrast"), settings.contrast);

    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void FluidRenderer::drawVelocityOverlay(const sim::FluidState& state, const RenderSettings& settings) {
    const std::size_t w = state.width();
    const std::size_t h = state.height();
    if (w == 0 || h == 0) return;

    const std::size_t stride = static_cast<std::size_t>(std::max(1, settings.velocityVectorStride));
    lineVertices_.clear();

    for (std::size_t y = stride / 2; y < h; y += stride) {
        for (std::size_t x = stride / 2; x < w; x += stride) {
            if (state.solid.at(x, y)) continue;
            const float u0 = (static_cast<float>(x) + 0.5f) / static_cast<float>(w);
            const float v0 = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
            const float vx = state.u.at(x, y) * settings.velocityVectorScale;
            const float vy = state.v.at(x, y) * settings.velocityVectorScale;
            lineVertices_.push_back(u0);
            lineVertices_.push_back(v0);
            lineVertices_.push_back(u0 + vx);
            lineVertices_.push_back(v0 + vy);
        }
    }

    if (lineVertices_.empty()) return;

    glUseProgram(overlayProgram_);
    glUniform4f(glGetUniformLocation(overlayProgram_, "uColor"), 0.95f, 0.98f, 1.0f, 0.75f);

    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(lineVertices_.size() * sizeof(float)),
                 lineVertices_.data(),
                 GL_DYNAMIC_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVertices_.size() / 2));
    glBindVertexArray(0);
}

void FluidRenderer::drawParticleOverlay(const std::vector<TracerParticle>& particles) {
    if (particles.empty()) return;

    glEnable(GL_PROGRAM_POINT_SIZE);
    glUseProgram(overlayProgram_);
    glUniform4f(glGetUniformLocation(overlayProgram_, "uColor"), 1.0f, 0.95f, 0.55f, 0.9f);

    glBindVertexArray(pointVao_);
    glBindBuffer(GL_ARRAY_BUFFER, pointVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(particles.size() * sizeof(TracerParticle)),
                 particles.data(),
                 GL_DYNAMIC_DRAW);
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(particles.size()));
    glBindVertexArray(0);
}

void FluidRenderer::render(const sim::FluidState& state,
                           int viewportWidth,
                           int viewportHeight,
                           const RenderSettings& settings,
                           const std::vector<TracerParticle>& particles) {
    if (!initialized_ || state.width() == 0 || state.height() == 0) return;

    glViewport(0, 0, viewportWidth, viewportHeight);
    uploadState(state);
    drawFieldQuad(dyeTex_, velocityTex_, pressureTex_, divergenceTex_, solidTex_, settings);

    if (settings.showVelocityVectors || (settings.showParticles && !particles.empty())) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        if (settings.showVelocityVectors) {
            drawVelocityOverlay(state, settings);
        }
        if (settings.showParticles && !particles.empty()) {
            drawParticleOverlay(particles);
        }
        glDisable(GL_BLEND);
    }
}

void FluidRenderer::renderTexture(std::uint32_t dyeTexId,
                                  std::uint32_t velocityTexId,
                                  std::uint32_t pressureTexId,
                                  std::uint32_t divergenceTexId,
                                  std::uint32_t solidTexId,
                                  int viewportWidth,
                                  int viewportHeight,
                                  const RenderSettings& settings) {
    if (!initialized_) return;
    glViewport(0, 0, viewportWidth, viewportHeight);
    drawFieldQuad(dyeTexId, velocityTexId, pressureTexId, divergenceTexId, solidTexId, settings);
}

} // namespace inkflow::render
