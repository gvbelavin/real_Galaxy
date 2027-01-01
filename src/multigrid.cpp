#include "multigrid.h"

#include <cstddef>
#include <vector>

namespace rg {
namespace {

constexpr int smoothingPasses = 2;
constexpr int coarsestIterations = 16;
constexpr int cyclesPerStep = 4;
constexpr float relaxation = 0.8f;

const char* prepareRhsShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32f, binding = 0) writeonly uniform image3D rhsMap;
layout(r32ui, binding = 1) readonly uniform uimage3D densityMap;
layout(location = 0) uniform ivec3 gridSize;
layout(location = 1) uniform float poissonScale;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, gridSize))) return;
    if (any(equal(p, ivec3(0))) || any(equal(p, gridSize - 1))) {
        imageStore(rhsMap, p, vec4(0.0));
        return;
    }
    float rhs = float(imageLoad(densityMap, p).r) * poissonScale;
    imageStore(rhsMap, p, vec4(rhs, 0.0, 0.0, 0.0));
}
)GLSL";

const char* smoothShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32f, binding = 0) readonly uniform image3D potentialInput;
layout(r32f, binding = 1) readonly uniform image3D rhsMap;
layout(r32f, binding = 2) writeonly uniform image3D potentialOutput;
layout(location = 0) uniform ivec3 gridSize;
layout(location = 1) uniform float relaxation;
layout(location = 2) uniform int resetInitialGuess;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, gridSize))) return;
    if (any(equal(p, ivec3(0))) || any(equal(p, gridSize - 1))) {
        imageStore(potentialOutput, p, vec4(0.0));
        return;
    }
    float oldValue = 0.0;
    float neighbors = 0.0;
    if (resetInitialGuess == 0) {
        oldValue = imageLoad(potentialInput, p).r;
        neighbors = imageLoad(potentialInput, p - ivec3(1,0,0)).r +
                    imageLoad(potentialInput, p + ivec3(1,0,0)).r +
                    imageLoad(potentialInput, p - ivec3(0,1,0)).r +
                    imageLoad(potentialInput, p + ivec3(0,1,0)).r +
                    imageLoad(potentialInput, p - ivec3(0,0,1)).r +
                    imageLoad(potentialInput, p + ivec3(0,0,1)).r;
    }
    float rhs = imageLoad(rhsMap, p).r;
    float jacobi = (neighbors - rhs) / 6.0;
    float value = oldValue + relaxation * (jacobi - oldValue);
    imageStore(potentialOutput, p, vec4(value, 0.0, 0.0, 0.0));
}
)GLSL";

const char* residualShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32f, binding = 0) readonly uniform image3D potentialInput;
layout(r32f, binding = 1) readonly uniform image3D rhsMap;
layout(r32f, binding = 2) writeonly uniform image3D residualMap;
layout(location = 0) uniform ivec3 gridSize;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, gridSize))) return;
    if (any(equal(p, ivec3(0))) || any(equal(p, gridSize - 1))) {
        imageStore(residualMap, p, vec4(0.0));
        return;
    }
    float center = imageLoad(potentialInput, p).r;
    float neighbors = imageLoad(potentialInput, p - ivec3(1,0,0)).r +
                      imageLoad(potentialInput, p + ivec3(1,0,0)).r +
                      imageLoad(potentialInput, p - ivec3(0,1,0)).r +
                      imageLoad(potentialInput, p + ivec3(0,1,0)).r +
                      imageLoad(potentialInput, p - ivec3(0,0,1)).r +
                      imageLoad(potentialInput, p + ivec3(0,0,1)).r;
    float rhs = imageLoad(rhsMap, p).r;
    float residual = rhs - neighbors + 6.0 * center;
    imageStore(residualMap, p, vec4(residual, 0.0, 0.0, 0.0));
}
)GLSL";

const char* restrictShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32f, binding = 0) readonly uniform image3D residualMap;
layout(r32f, binding = 1) writeonly uniform image3D coarseRhs;
layout(location = 0) uniform ivec3 coarseSize;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, coarseSize))) return;
    if (any(equal(p, ivec3(0))) || any(equal(p, coarseSize - 1))) {
        imageStore(coarseRhs, p, vec4(0.0));
        return;
    }
    ivec3 fineCenter = 2 * p;
    float sum = 0.0;
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                ivec3 offset = ivec3(x, y, z);
                vec3 weights = mix(vec3(0.25), vec3(0.5), vec3(equal(offset, ivec3(0))));
                float weight = weights.x * weights.y * weights.z;
                sum += weight * imageLoad(residualMap, fineCenter + offset).r;
            }
        }
    }
    // The fine residual is scaled by h_f^2; the coarse equation uses h_c^2 = 4 h_f^2.
    imageStore(coarseRhs, p, vec4(4.0 * sum, 0.0, 0.0, 0.0));
}
)GLSL";

const char* prolongShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32f, binding = 0) uniform image3D finePotential;
layout(r32f, binding = 1) readonly uniform image3D coarseCorrection;
layout(location = 0) uniform ivec3 fineSize;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, fineSize))) return;
    if (any(equal(p, ivec3(0))) || any(equal(p, fineSize - 1))) {
        imageStore(finePotential, p, vec4(0.0));
        return;
    }
    ivec3 coarseSize = (fineSize + 1) / 2;
    ivec3 base = p / 2;
    vec3 fraction = vec3(p - 2 * base) * 0.5;
    ivec3 upper = min(base + 1, coarseSize - 1);
    float correction = 0.0;
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                ivec3 offset = ivec3(x, y, z);
                ivec3 cell = ivec3(
                    offset.x == 0 ? base.x : upper.x,
                    offset.y == 0 ? base.y : upper.y,
                    offset.z == 0 ? base.z : upper.z);
                vec3 weights = mix(1.0 - fraction, fraction, vec3(offset));
                float weight = weights.x * weights.y * weights.z;
                correction += weight * imageLoad(coarseCorrection, cell).r;
            }
        }
    }
    float value = imageLoad(finePotential, p).r + correction;
    imageStore(finePotential, p, vec4(value, 0.0, 0.0, 0.0));
}
)GLSL";

GLuint buildComputeProgram(const char* source, const char* label, std::string& error) {
    GLuint shader = gl::CreateShader(GL_COMPUTE_SHADER);
    gl::ShaderSource(shader, 1, &source, nullptr);
    gl::CompileShader(shader);
    GLint status = 0;
    gl::GetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (!status) {
        char log[16384]{};
        gl::GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        error = std::string(label) + ": " + log;
        gl::DeleteShader(shader);
        return 0;
    }
    GLuint program = gl::CreateProgram();
    gl::AttachShader(program, shader);
    gl::LinkProgram(program);
    gl::DeleteShader(shader);
    gl::GetProgramiv(program, GL_LINK_STATUS, &status);
    if (!status) {
        char log[16384]{};
        gl::GetProgramInfoLog(program, sizeof(log), nullptr, log);
        error = std::string(label) + " link: " + log;
        gl::DeleteProgram(program);
        return 0;
    }
    return program;
}

} // namespace

PoissonMultigrid::PoissonMultigrid(int fineSize) : fineSize_(fineSize) {}
PoissonMultigrid::~PoissonMultigrid() { release(); }

bool PoissonMultigrid::initialize(std::string& error) {
    const int cells = fineSize_ - 1;
    if (cells < 8 || (cells & (cells - 1)) != 0) {
        error = "Nodal multigrid requires 2^N + 1 grid points per axis";
        return false;
    }
    for (int size = fineSize_;; size = (size + 1) / 2) {
        Level level;
        level.size = size;
        levels_.push_back(level);
        if (size == 9) break;
    }
    if (!createPrograms(error)) return false;
    if (!createTextures()) {
        error = "Failed to allocate multigrid textures";
        return false;
    }
    reset();
    return true;
}

bool PoissonMultigrid::createPrograms(std::string& error) {
    prepareRhsProgram_ = buildComputeProgram(prepareRhsShader, "Prepare Poisson RHS", error);
    if (!prepareRhsProgram_) return false;
    smoothProgram_ = buildComputeProgram(smoothShader, "Multigrid weighted Jacobi", error);
    if (!smoothProgram_) return false;
    residualProgram_ = buildComputeProgram(residualShader, "Multigrid residual", error);
    if (!residualProgram_) return false;
    restrictProgram_ = buildComputeProgram(restrictShader, "Multigrid full-weighting restriction", error);
    if (!restrictProgram_) return false;
    prolongProgram_ = buildComputeProgram(prolongShader, "Multigrid trilinear prolongation", error);
    return prolongProgram_ != 0;
}

bool PoissonMultigrid::createTextures() {
    for (Level& level : levels_) {
        for (GLuint texture : level.potential) if (texture) glDeleteTextures(1, &texture);
        if (level.rhs) glDeleteTextures(1, &level.rhs);
        level.potential[0] = level.potential[1] = level.rhs = 0;
        for (int index = 0; index < 2; ++index) {
            GLuint& texture = level.potential[index];
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_3D, texture);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            gl::TexImage3D(GL_TEXTURE_3D, 0, GL_R32F, level.size, level.size, level.size, 0,
                           GL_RED, GL_FLOAT, nullptr);
        }
        glGenTextures(1, &level.rhs);
        glBindTexture(GL_TEXTURE_3D, level.rhs);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        gl::TexImage3D(GL_TEXTURE_3D, 0, GL_R32F, level.size, level.size, level.size, 0,
                       GL_RED, GL_FLOAT, nullptr);
        if (glGetError() != GL_NO_ERROR) return false;
    }
    return true;
}

void PoissonMultigrid::release() {
    for (Level& level : levels_) {
        for (GLuint texture : level.potential) if (texture) glDeleteTextures(1, &texture);
        if (level.rhs) glDeleteTextures(1, &level.rhs);
        level.potential[0] = level.potential[1] = level.rhs = 0;
        level.index = 0;
    }
    levels_.clear();
    for (GLuint program : {prepareRhsProgram_, smoothProgram_, residualProgram_, restrictProgram_, prolongProgram_})
        if (program) gl::DeleteProgram(program);
    prepareRhsProgram_ = smoothProgram_ = residualProgram_ = restrictProgram_ = prolongProgram_ = 0;
}

void PoissonMultigrid::reset() {
    for (Level& level : levels_) {
        const std::size_t count = static_cast<std::size_t>(level.size) * level.size * level.size;
        std::vector<float> zeros(count, 0.0f);
        for (GLuint texture : {level.potential[0], level.potential[1], level.rhs}) {
            glBindTexture(GL_TEXTURE_3D, texture);
            gl::TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, level.size, level.size, level.size,
                              GL_RED, GL_FLOAT, zeros.data());
        }
        level.index = 0;
    }
}

void PoissonMultigrid::dispatch(int size) {
    gl::DispatchCompute((size + 7) / 8, (size + 7) / 8, (size + 3) / 4);
}

void PoissonMultigrid::barrier() {
    gl::MemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

void PoissonMultigrid::bindImage(int unit, GLuint texture, GLenum access) {
    gl::BindImageTexture(unit, texture, 0, GL_TRUE, 0, access, GL_R32F);
}

void PoissonMultigrid::smooth(int levelIndex, int iterations, bool resetInitialGuess, float omega) {
    Level& level = levels_[levelIndex];
    gl::UseProgram(smoothProgram_);
    gl::Uniform3i(0, level.size, level.size, level.size);
    gl::Uniform1f(1, omega > 0.0f ? omega : relaxation);
    for (int iteration = 0; iteration < iterations; ++iteration) {
        gl::Uniform1i(2, resetInitialGuess && iteration == 0 ? 1 : 0);
        bindImage(0, level.potential[level.index], GL_READ_ONLY);
        bindImage(1, level.rhs, GL_READ_ONLY);
        bindImage(2, level.potential[1 - level.index], GL_WRITE_ONLY);
        dispatch(level.size);
        barrier();
        level.index = 1 - level.index;
    }
}

void PoissonMultigrid::computeResidual(int levelIndex) {
    Level& level = levels_[levelIndex];
    gl::UseProgram(residualProgram_);
    gl::Uniform3i(0, level.size, level.size, level.size);
    bindImage(0, level.potential[level.index], GL_READ_ONLY);
    bindImage(1, level.rhs, GL_READ_ONLY);
    bindImage(2, level.potential[1 - level.index], GL_WRITE_ONLY);
    dispatch(level.size);
    barrier();
}

void PoissonMultigrid::restrictResidual(int levelIndex) {
    const Level& fine = levels_[levelIndex];
    Level& coarse = levels_[levelIndex + 1];
    gl::UseProgram(restrictProgram_);
    gl::Uniform3i(0, coarse.size, coarse.size, coarse.size);
    bindImage(0, fine.potential[1 - fine.index], GL_READ_ONLY);
    bindImage(1, coarse.rhs, GL_WRITE_ONLY);
    dispatch(coarse.size);
    barrier();
}

void PoissonMultigrid::prolongAndAdd(int levelIndex) {
    Level& fine = levels_[levelIndex];
    const Level& coarse = levels_[levelIndex + 1];
    gl::UseProgram(prolongProgram_);
    gl::Uniform3i(0, fine.size, fine.size, fine.size);
    bindImage(0, fine.potential[fine.index], GL_READ_WRITE);
    bindImage(1, coarse.potential[coarse.index], GL_READ_ONLY);
    dispatch(fine.size);
    barrier();
}

void PoissonMultigrid::solve(GLuint densityGrid, float poissonScale) {
    const int count = static_cast<int>(levels_.size());
    gl::UseProgram(prepareRhsProgram_);
    gl::Uniform3i(0, fineSize_, fineSize_, fineSize_);
    gl::Uniform1f(1, poissonScale);
    bindImage(0, levels_[0].rhs, GL_WRITE_ONLY);
    gl::BindImageTexture(1, densityGrid, 0, GL_TRUE, 0, GL_READ_ONLY, GL_R32UI);
    dispatch(fineSize_);
    barrier();

    if (!enabled_) {
        for (int iteration = 0; iteration < 20; ++iteration)
            smooth(0, 1, false, 1.0f);
        return;
    }

    for (int cycle = 0; cycle < cyclesPerStep; ++cycle) {
        for (int level = 0; level + 1 < count; ++level) {
            smooth(level, smoothingPasses, level != 0);
            computeResidual(level);
            restrictResidual(level);
        }
        smooth(count - 1, coarsestIterations, true);
        for (int level = count - 2; level >= 0; --level) {
            prolongAndAdd(level);
            smooth(level, smoothingPasses, false);
        }
    }
}

GLuint PoissonMultigrid::potential() const {
    if (levels_.empty()) return 0;
    const Level& fine = levels_[0];
    return fine.potential[fine.index];
}

} // namespace rg
