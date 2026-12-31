#include "inkflow/sim/GpuFluidSolver.hpp"

#include <glad/gl.h>

#include <algorithm>
#include <iostream>
#include <string>

namespace inkflow::sim {

namespace {

constexpr const char* kQuadVertSrc = R"(#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUv;
out vec2 vUv;
void main() {
    vUv = aUv;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

constexpr const char* kAdvectFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uVelocity;
uniform sampler2D uSource;
uniform sampler2D uSolid;
uniform vec2 uTexelSize;
uniform float uDt;
uniform float uDissipation;

void main() {
    if (texture(uSolid, vUv).r > 0.5) {
        FragColor = vec4(0.0);
        return;
    }
    vec2 vel = texture(uVelocity, vUv).rg;
    vec2 prevUv = clamp(vUv - uDt * vel * uTexelSize, vec2(0.0), vec2(1.0));
    FragColor = uDissipation * texture(uSource, prevUv);
}
)";

constexpr const char* kDivergenceFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uVelocity;
uniform sampler2D uSolid;
uniform vec2 uTexelSize;

void main() {
    if (texture(uSolid, vUv).r > 0.5) {
        FragColor = vec4(0.0);
        return;
    }
    float L = texture(uVelocity, vUv - vec2(uTexelSize.x, 0.0)).x;
    float R = texture(uVelocity, vUv + vec2(uTexelSize.x, 0.0)).x;
    float B = texture(uVelocity, vUv - vec2(0.0, uTexelSize.y)).y;
    float T = texture(uVelocity, vUv + vec2(0.0, uTexelSize.y)).y;
    float div = 0.5 * ((R - L) + (T - B));
    FragColor = vec4(div, 0.0, 0.0, 1.0);
}
)";

constexpr const char* kJacobiFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uPressure;
uniform sampler2D uDivergence;
uniform sampler2D uSolid;
uniform vec2 uTexelSize;

void main() {
    if (texture(uSolid, vUv).r > 0.5) {
        FragColor = vec4(0.0);
        return;
    }
    float L = texture(uPressure, vUv - vec2(uTexelSize.x, 0.0)).x;
    float R = texture(uPressure, vUv + vec2(uTexelSize.x, 0.0)).x;
    float B = texture(uPressure, vUv - vec2(0.0, uTexelSize.y)).x;
    float T = texture(uPressure, vUv + vec2(0.0, uTexelSize.y)).x;
    float div = texture(uDivergence, vUv).x;
    float p = (L + R + B + T - div) * 0.25;
    FragColor = vec4(p, 0.0, 0.0, 1.0);
}
)";

constexpr const char* kGradSubFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uVelocity;
uniform sampler2D uPressure;
uniform sampler2D uSolid;
uniform vec2 uTexelSize;

void main() {
    if (texture(uSolid, vUv).r > 0.5) {
        FragColor = vec4(0.0);
        return;
    }
    float L = texture(uPressure, vUv - vec2(uTexelSize.x, 0.0)).x;
    float R = texture(uPressure, vUv + vec2(uTexelSize.x, 0.0)).x;
    float B = texture(uPressure, vUv - vec2(0.0, uTexelSize.y)).x;
    float T = texture(uPressure, vUv + vec2(0.0, uTexelSize.y)).x;
    vec2 vel = texture(uVelocity, vUv).rg;
    vel -= 0.5 * vec2(R - L, T - B);
    FragColor = vec4(vel, 0.0, 1.0);
}
)";

constexpr const char* kBoundaryFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uField;
uniform vec2 uTexelSize;
uniform float uScale;

void main() {
    vec2 uv = vUv;
    float s = 1.0;
    if (uv.x < uTexelSize.x) {
        uv.x = uTexelSize.x;
        s = uScale;
    } else if (uv.x > 1.0 - uTexelSize.x) {
        uv.x = 1.0 - uTexelSize.x;
        s = uScale;
    }
    if (uv.y < uTexelSize.y) {
        uv.y = uTexelSize.y;
        s = uScale;
    } else if (uv.y > 1.0 - uTexelSize.y) {
        uv.y = 1.0 - uTexelSize.y;
        s = uScale;
    }
    FragColor = s * texture(uField, uv);
}
)";

constexpr const char* kSplatFragSrc = R"(#version 330 core
in vec2 vUv;
out vec4 FragColor;

uniform sampler2D uTarget;
uniform vec2 uPoint;
uniform vec3 uValue;
uniform float uRadius;

void main() {
    vec2 diff = vUv - uPoint;
    float r = max(uRadius, 1e-5);
    float falloff = exp(-dot(diff, diff) / (r * r));
    vec3 base = texture(uTarget, vUv).rgb;
    FragColor = vec4(base + falloff * uValue, 1.0);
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
        std::cerr << "[GpuFluidSolver] Shader compile error: " << log << '\n';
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
        std::cerr << "[GpuFluidSolver] Program link error: " << log << '\n';
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

void createRenderTarget(std::uint32_t& fbo,
                        std::uint32_t& tex,
                        std::size_t width,
                        std::size_t height,
                        GLint internalFormat,
                        GLenum format,
                        GLenum filter) {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat,
                 static_cast<GLsizei>(width), static_cast<GLsizei>(height),
                 0, format, GL_FLOAT, nullptr);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void destroyRenderTarget(std::uint32_t& fbo, std::uint32_t& tex) {
    if (fbo) {
        glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }
    if (tex) {
        glDeleteTextures(1, &tex);
        tex = 0;
    }
}

} // namespace

GpuFluidSolver::GpuFluidSolver(std::size_t width, std::size_t height)
    : width_(width), height_(height) {}

GpuFluidSolver::~GpuFluidSolver() {
    shutdown();
}

bool GpuFluidSolver::initialize() {
    if (initialized_) return true;

    if (!compileShaders()) return false;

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
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    allocateTargets();
    reset();
    initialized_ = true;
    return true;
}

void GpuFluidSolver::shutdown() {
    releaseTargets();

    auto deleteProg = [](std::uint32_t& p) {
        if (p) {
            glDeleteProgram(p);
            p = 0;
        }
    };
    deleteProg(advectProgram_);
    deleteProg(divergenceProgram_);
    deleteProg(jacobiProgram_);
    deleteProg(gradSubProgram_);
    deleteProg(boundaryProgram_);
    deleteProg(splatProgram_);

    if (quadVbo_) {
        glDeleteBuffers(1, &quadVbo_);
        quadVbo_ = 0;
    }
    if (quadVao_) {
        glDeleteVertexArrays(1, &quadVao_);
        quadVao_ = 0;
    }
    initialized_ = false;
}

bool GpuFluidSolver::compileShaders() {
    advectProgram_ = linkProgram(kQuadVertSrc, kAdvectFragSrc);
    divergenceProgram_ = linkProgram(kQuadVertSrc, kDivergenceFragSrc);
    jacobiProgram_ = linkProgram(kQuadVertSrc, kJacobiFragSrc);
    gradSubProgram_ = linkProgram(kQuadVertSrc, kGradSubFragSrc);
    boundaryProgram_ = linkProgram(kQuadVertSrc, kBoundaryFragSrc);
    splatProgram_ = linkProgram(kQuadVertSrc, kSplatFragSrc);

    return advectProgram_ && divergenceProgram_ && jacobiProgram_ &&
           gradSubProgram_ && boundaryProgram_ && splatProgram_;
}

void GpuFluidSolver::allocateTargets() {
    releaseTargets();
    if (width_ == 0 || height_ == 0) return;

    createRenderTarget(velocity_.a.fbo, velocity_.a.tex, width_, height_, GL_RG16F, GL_RG, GL_LINEAR);
    createRenderTarget(velocity_.b.fbo, velocity_.b.tex, width_, height_, GL_RG16F, GL_RG, GL_LINEAR);
    createRenderTarget(dye_.a.fbo, dye_.a.tex, width_, height_, GL_RGBA16F, GL_RGBA, GL_LINEAR);
    createRenderTarget(dye_.b.fbo, dye_.b.tex, width_, height_, GL_RGBA16F, GL_RGBA, GL_LINEAR);
    createRenderTarget(pressure_.a.fbo, pressure_.a.tex, width_, height_, GL_R16F, GL_RED, GL_LINEAR);
    createRenderTarget(pressure_.b.fbo, pressure_.b.tex, width_, height_, GL_R16F, GL_RED, GL_LINEAR);
    createRenderTarget(divergence_.fbo, divergence_.tex, width_, height_, GL_R16F, GL_RED, GL_NEAREST);
    createRenderTarget(solid_.fbo, solid_.tex, width_, height_, GL_R16F, GL_RED, GL_NEAREST);
}

void GpuFluidSolver::releaseTargets() {
    destroyRenderTarget(velocity_.a.fbo, velocity_.a.tex);
    destroyRenderTarget(velocity_.b.fbo, velocity_.b.tex);
    destroyRenderTarget(dye_.a.fbo, dye_.a.tex);
    destroyRenderTarget(dye_.b.fbo, dye_.b.tex);
    destroyRenderTarget(pressure_.a.fbo, pressure_.a.tex);
    destroyRenderTarget(pressure_.b.fbo, pressure_.b.tex);
    destroyRenderTarget(divergence_.fbo, divergence_.tex);
    destroyRenderTarget(solid_.fbo, solid_.tex);
}

void GpuFluidSolver::clearTarget(const RenderTarget& target) {
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void GpuFluidSolver::drawQuad() {
    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void GpuFluidSolver::resize(std::size_t width, std::size_t height) {
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    if (initialized_) {
        allocateTargets();
        reset();
    }
}

void GpuFluidSolver::reset() {
    if (!initialized_) return;
    clearTarget(velocity_.a);
    clearTarget(velocity_.b);
    clearTarget(dye_.a);
    clearTarget(dye_.b);
    clearTarget(pressure_.a);
    clearTarget(pressure_.b);
    clearTarget(divergence_);
    clearTarget(solid_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GpuFluidSolver::passAdvect(PingPong& field, float dt, float dissipation) {
    glUseProgram(advectProgram_);
    glUniform2f(glGetUniformLocation(advectProgram_, "uTexelSize"),
                1.0f / static_cast<float>(width_),
                1.0f / static_cast<float>(height_));
    glUniform1f(glGetUniformLocation(advectProgram_, "uDt"), dt);
    glUniform1f(glGetUniformLocation(advectProgram_, "uDissipation"), dissipation);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, velocity_.readTex());
    glUniform1i(glGetUniformLocation(advectProgram_, "uVelocity"), 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, field.readTex());
    glUniform1i(glGetUniformLocation(advectProgram_, "uSource"), 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, solid_.tex);
    glUniform1i(glGetUniformLocation(advectProgram_, "uSolid"), 2);

    glBindFramebuffer(GL_FRAMEBUFFER, field.writeFbo());
    drawQuad();
    field.swap();
}

void GpuFluidSolver::passDivergence() {
    glUseProgram(divergenceProgram_);
    glUniform2f(glGetUniformLocation(divergenceProgram_, "uTexelSize"),
                1.0f / static_cast<float>(width_),
                1.0f / static_cast<float>(height_));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, velocity_.readTex());
    glUniform1i(glGetUniformLocation(divergenceProgram_, "uVelocity"), 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, solid_.tex);
    glUniform1i(glGetUniformLocation(divergenceProgram_, "uSolid"), 1);

    glBindFramebuffer(GL_FRAMEBUFFER, divergence_.fbo);
    drawQuad();
}

void GpuFluidSolver::passJacobiPressure(int iterations) {
    clearTarget(pressure_.a);
    clearTarget(pressure_.b);

    glUseProgram(jacobiProgram_);
    glUniform2f(glGetUniformLocation(jacobiProgram_, "uTexelSize"),
                1.0f / static_cast<float>(width_),
                1.0f / static_cast<float>(height_));

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, divergence_.tex);
    glUniform1i(glGetUniformLocation(jacobiProgram_, "uDivergence"), 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, solid_.tex);
    glUniform1i(glGetUniformLocation(jacobiProgram_, "uSolid"), 2);

    for (int i = 0; i < iterations; ++i) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, pressure_.readTex());
        glUniform1i(glGetUniformLocation(jacobiProgram_, "uPressure"), 0);

        glBindFramebuffer(GL_FRAMEBUFFER, pressure_.writeFbo());
        drawQuad();
        pressure_.swap();
    }
}

void GpuFluidSolver::passGradientSubtract() {
    glUseProgram(gradSubProgram_);
    glUniform2f(glGetUniformLocation(gradSubProgram_, "uTexelSize"),
                1.0f / static_cast<float>(width_),
                1.0f / static_cast<float>(height_));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, velocity_.readTex());
    glUniform1i(glGetUniformLocation(gradSubProgram_, "uVelocity"), 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, pressure_.readTex());
    glUniform1i(glGetUniformLocation(gradSubProgram_, "uPressure"), 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, solid_.tex);
    glUniform1i(glGetUniformLocation(gradSubProgram_, "uSolid"), 2);

    glBindFramebuffer(GL_FRAMEBUFFER, velocity_.writeFbo());
    drawQuad();
    velocity_.swap();
}

void GpuFluidSolver::passBoundary(PingPong& field, float scale) {
    glUseProgram(boundaryProgram_);
    glUniform2f(glGetUniformLocation(boundaryProgram_, "uTexelSize"),
                1.0f / static_cast<float>(width_),
                1.0f / static_cast<float>(height_));
    glUniform1f(glGetUniformLocation(boundaryProgram_, "uScale"), scale);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, field.readTex());
    glUniform1i(glGetUniformLocation(boundaryProgram_, "uField"), 0);

    glBindFramebuffer(GL_FRAMEBUFFER, field.writeFbo());
    drawQuad();
    field.swap();
}

void GpuFluidSolver::passSplat(PingPong& field, float u, float v, float r, float g, float b, float radius) {
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glUseProgram(splatProgram_);
    glUniform2f(glGetUniformLocation(splatProgram_, "uPoint"), u, v);
    glUniform3f(glGetUniformLocation(splatProgram_, "uValue"), r, g, b);
    glUniform1f(glGetUniformLocation(splatProgram_, "uRadius"), radius);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, field.readTex());
    glUniform1i(glGetUniformLocation(splatProgram_, "uTarget"), 0);

    glBindFramebuffer(GL_FRAMEBUFFER, field.writeFbo());
    drawQuad();
    field.swap();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GpuFluidSolver::step(const SimulationParams& params) {
    if (!initialized_ || width_ == 0 || height_ == 0) return;

    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));

    passDivergence();
    passJacobiPressure(std::max(1, params.pressureIterations));
    passGradientSubtract();
    passBoundary(velocity_, -1.0f);

    const float velDissipation = std::max(0.0f, 1.0f - params.viscosity * params.dt * 100.0f);
    const float dyeDissipation = std::max(0.0f, 1.0f - params.diffusion * params.dt * 100.0f);
    passAdvect(velocity_, params.dt, velDissipation);
    passBoundary(velocity_, -1.0f);
    passAdvect(dye_, params.dt, dyeDissipation);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GpuFluidSolver::addForce(float u, float v, float fx, float fy, float radius) {
    if (!initialized_) return;
    passSplat(velocity_, u, v, fx, fy, 0.0f, radius);
}

void GpuFluidSolver::addDye(float u, float v, float r, float g, float b, float radius) {
    if (!initialized_) return;
    passSplat(dye_, u, v, r, g, b, radius);
}

} // namespace inkflow::sim
