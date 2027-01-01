#include "galaxy.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace rg {
namespace {

constexpr float gravity = 1.0f;
constexpr float stellarDiskMass = 12.0f;
constexpr float diskScaleLength = 4.0f;
constexpr float diskRadius = 14.0f;
constexpr float haloVelocity = 2.1f;
constexpr float haloCore = 4.0f;
constexpr float worldMin = -32.0f;
constexpr float worldSize = 64.0f;
constexpr float cellSize = 0.5f;
constexpr float fixedPointScale = 1.0e8f;
constexpr float targetToomreQ = 1.35f;
constexpr float verticalDispersionRatio = 0.60f;
constexpr int kinematicSamples = 4096;

// Аппроксимации Бесселя для точной кривой вращения экспоненциального диска.
float besselI0(float x) {
    if (x < 3.75f) {
        const float t = (x / 3.75f) * (x / 3.75f);
        return 1.0f + t * (3.5156229f + t * (3.0899424f + t * (1.2067492f +
               t * (0.2659732f + t * (0.0360768f + t * 0.0045813f)))));
    }
    const float t = 3.75f / x;
    return std::exp(x) / std::sqrt(x) * (0.39894228f + t * (0.01328592f +
           t * (0.00225319f + t * (-0.00157565f + t * (0.00916281f +
           t * (-0.02057706f + t * (0.02635537f + t * (-0.01647633f + t * 0.00392377f))))))));
}

float besselI1(float x) {
    if (x < 3.75f) {
        const float t = (x / 3.75f) * (x / 3.75f);
        return x * (0.5f + t * (0.87890594f + t * (0.51498869f + t * (0.15084934f +
               t * (0.02658733f + t * (0.00301532f + t * 0.00032411f))))));
    }
    const float t = 3.75f / x;
    return std::exp(x) / std::sqrt(x) * (0.39894228f + t * (-0.03988024f +
           t * (-0.00362018f + t * (0.00163801f + t * (-0.01031555f +
           t * (0.02282967f + t * (-0.02895312f + t * (0.01787654f - t * 0.00420059f))))))));
}

float besselK0(float x) {
    if (x <= 2.0f) {
        const float t = x * x * 0.25f;
        return -std::log(x * 0.5f) * besselI0(x) - 0.57721566f +
               t * (0.42278420f + t * (0.23069756f + t * (0.03488590f +
               t * (0.00262698f + t * (0.00010750f + t * 0.00000740f)))));
    }
    const float t = 2.0f / x;
    return std::exp(-x) / std::sqrt(x) * (1.25331414f + t * (-0.07832358f +
           t * (0.02189568f + t * (-0.01062446f + t * (0.00587872f +
           t * (-0.00251540f + t * 0.00053208f))))));
}

float besselK1(float x) {
    if (x <= 2.0f) {
        const float t = x * x * 0.25f;
        return std::log(x * 0.5f) * besselI1(x) + (1.0f / x) *
               (1.0f + t * (0.15443144f + t * (-0.67278579f + t * (-0.18156897f +
               t * (-0.01919402f + t * (-0.00110404f - t * 0.00004686f))))));
    }
    const float t = 2.0f / x;
    return std::exp(-x) / std::sqrt(x) * (1.25331414f + t * (0.23498619f +
           t * (-0.03655620f + t * (0.01504268f + t * (-0.00780353f +
           t * (0.00325614f - t * 0.00068245f))))));
}

float diskCircularSpeedSquared(float radius) {
    const float y = std::max(0.005f, radius / (2.0f * diskScaleLength));
    const float bracket = std::max(0.0f, besselI0(y) * besselK0(y) - besselI1(y) * besselK1(y));
    return 2.0f * gravity * stellarDiskMass / diskScaleLength * y * y * bracket;
}

struct DiskDynamics {
    float radius;
    float circular2;
    float omega2;
    float kappa2;
    float surfaceDensity;
    float radialDispersion;
};

struct DiskKinematics {
    float radialDispersion;
    float azimuthalDispersion;
    float meanAzimuthalSpeed;
    float verticalDispersion;
    float verticalScale;
};

float totalCircularSpeedSquared(float radius) {
    const float halo = haloVelocity * haloVelocity * radius * radius /
                       (radius * radius + haloCore * haloCore);
    return halo + diskCircularSpeedSquared(radius);
}

DiskDynamics diskDynamicsAt(float inputRadius) {
    const float radius = std::max(inputRadius, 0.3f);
    const float circular2 = std::max(0.02f, totalCircularSpeedSquared(radius));
    const float omega2 = circular2 / (radius * radius);
    const float delta = 0.01f;
    const float left = std::max(0.3f, radius - delta);
    const float right = radius + delta;
    const float derivative = (totalCircularSpeedSquared(right) - totalCircularSpeedSquared(left)) /
                             (right - left);
    const float kappa2 = std::max(0.01f, 2.0f * omega2 + derivative / radius);
    const float surfaceDensity = stellarDiskMass /
        (2.0f * 3.14159265358979323846f * diskScaleLength * diskScaleLength) *
        std::exp(-radius / diskScaleLength);
    const float radialDispersion = 3.36f * targetToomreQ * gravity * surfaceDensity /
                                   std::sqrt(kappa2);
    return {radius, circular2, omega2, kappa2, surfaceDensity, radialDispersion};
}

DiskKinematics diskKinematicsAt(float radius) {
    const DiskDynamics dynamics = diskDynamicsAt(radius);
    const DiskDynamics left = diskDynamicsAt(std::max(0.0f, radius - 0.02f));
    const DiskDynamics right = diskDynamicsAt(std::min(diskRadius, radius + 0.02f));
    float dispersionSlope = 0.0f;
    if (right.radius > left.radius + 1.0e-5f) {
        dispersionSlope = 2.0f * dynamics.radius *
            (std::log(right.radialDispersion) - std::log(left.radialDispersion)) /
            std::log(right.radius / left.radius);
    }
    const float surfaceSlope = -dynamics.radius / diskScaleLength;
    const float azimuthalRatio2 = std::clamp(
        dynamics.kappa2 / (4.0f * std::max(dynamics.omega2, 1.0e-5f)), 0.05f, 2.0f);
    const float driftBracket = surfaceSlope + dispersionSlope + 1.0f - azimuthalRatio2;
    const float meanAzimuthal2 = dynamics.circular2 +
        dynamics.radialDispersion * dynamics.radialDispersion * driftBracket;
    const float verticalDispersion = verticalDispersionRatio * dynamics.radialDispersion;
    const float verticalScale = verticalDispersion * verticalDispersion /
        (3.14159265358979323846f * gravity * dynamics.surfaceDensity);
    return {
        dynamics.radialDispersion,
        dynamics.radialDispersion * std::sqrt(azimuthalRatio2),
        std::sqrt(std::max(0.0f, meanAzimuthal2)),
        verticalDispersion,
        std::clamp(verticalScale, 0.03f, 1.0f)
    };
}

const char* clearDensityShader = R"GLSL(#version 430 core
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;
layout(r32ui, binding = 0) writeonly uniform uimage3D densityGrid;
layout(location = 0) uniform ivec3 gridSize;
void main() {
    ivec3 p = ivec3(gl_GlobalInvocationID.xyz);
    if (any(greaterThanEqual(p, gridSize))) return;
    imageStore(densityGrid, p, uvec4(0u));
}
)GLSL";

const char* driftShader = R"GLSL(#version 430 core
layout(local_size_x = 64) in;
layout(rgba32f, binding = 0) uniform image2D positionMap;
layout(rgba32f, binding = 1) uniform image2D velocityMap;
layout(rgba32f, binding = 2) readonly uniform image2D accelerationMap;
layout(location = 0) uniform int particleCount;
layout(location = 1) uniform int textureWidth;
layout(location = 2) uniform float dt;
void main() {
    int index = int(gl_GlobalInvocationID.x);
    if (index >= particleCount) return;
    ivec2 cell = ivec2(index % textureWidth, index / textureWidth);
    vec4 position = imageLoad(positionMap, cell);
    vec4 velocity = imageLoad(velocityMap, cell);
    vec3 acceleration = imageLoad(accelerationMap, cell).xyz;
    velocity.xyz += 0.5 * dt * acceleration;
    position.xyz += dt * velocity.xyz;
    imageStore(positionMap, cell, position);
    imageStore(velocityMap, cell, velocity);
}
)GLSL";

const char* scatterShader = R"GLSL(#version 430 core
layout(local_size_x = 64) in;
layout(r32ui, binding = 0) uniform uimage3D densityGrid;
layout(rgba32f, binding = 1) readonly uniform image2D positionMap;
layout(location = 0) uniform int particleCount;
layout(location = 1) uniform int textureWidth;
layout(location = 2) uniform ivec3 gridSize;
layout(location = 3) uniform float worldMin;
layout(location = 4) uniform float cellSize;
layout(location = 5) uniform float depositScale;
void main() {
    int index = int(gl_GlobalInvocationID.x);
    if (index >= particleCount) return;
    ivec2 cell = ivec2(index % textureWidth, index / textureWidth);
    vec3 position = imageLoad(positionMap, cell).xyz;
    vec3 gridPosition = (position - vec3(worldMin)) / cellSize;
    ivec3 base = ivec3(floor(gridPosition));
    vec3 fraction = fract(gridPosition);
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                ivec3 offset = ivec3(x, y, z);
                ivec3 target = base + offset;
                if (any(lessThan(target, ivec3(0))) || any(greaterThanEqual(target, gridSize))) continue;
                vec3 weight3 = mix(1.0 - fraction, fraction, vec3(offset));
                float weight = weight3.x * weight3.y * weight3.z;
                uint amount = uint(max(0.0, floor(depositScale * weight + 0.5)));
                if (amount > 0u) imageAtomicAdd(densityGrid, target, amount);
            }
        }
    }
}
)GLSL";

const char* kickShader = R"GLSL(#version 430 core
layout(local_size_x = 64) in;
layout(rgba32f, binding = 0) readonly uniform image2D positionMap;
layout(rgba32f, binding = 1) uniform image2D velocityMap;
layout(rgba32f, binding = 2) writeonly uniform image2D accelerationMap;
layout(location = 0) uniform sampler3D potentialMap;
layout(location = 1) uniform int particleCount;
layout(location = 2) uniform int textureWidth;
layout(location = 3) uniform vec3 worldMin;
layout(location = 4) uniform float worldSize;
layout(location = 5) uniform float cellSize;
layout(location = 6) uniform float dt;
layout(location = 7) uniform float haloVelocity;
layout(location = 8) uniform float haloCore;
layout(location = 9) uniform vec3 perturberPosition;
layout(location = 10) uniform float perturberMass;
layout(location = 11) uniform float diskMass;
layout(location = 12) uniform int potentialGridSize;

vec3 potentialGradient(vec3 position) {
    vec3 gridPosition = (position - worldMin) / cellSize;
    ivec3 base = clamp(ivec3(floor(gridPosition)), ivec3(0), ivec3(potentialGridSize - 2));
    vec3 fraction = clamp(gridPosition - vec3(base), vec3(0.0), vec3(1.0));
    float values[8];
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                values[z * 4 + y * 2 + x] = texelFetch(potentialMap, base + ivec3(x,y,z), 0).r;
            }
        }
    }
    vec3 gradient = vec3(0.0);
    for (int z = 0; z < 2; ++z) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                float value = values[z * 4 + y * 2 + x];
                vec3 weights = mix(1.0 - fraction, fraction, vec3(ivec3(x,y,z)));
                gradient.x += (x == 0 ? -value : value) * weights.y * weights.z;
                gradient.y += (y == 0 ? -value : value) * weights.x * weights.z;
                gradient.z += (z == 0 ? -value : value) * weights.x * weights.y;
            }
        }
    }
    return gradient / cellSize;
}

void main() {
    int index = int(gl_GlobalInvocationID.x);
    if (index >= particleCount) return;
    ivec2 cell = ivec2(index % textureWidth, index / textureWidth);
    vec3 position = imageLoad(positionMap, cell).xyz;
    vec4 velocity = imageLoad(velocityMap, cell);
    vec3 uvw = (position - worldMin) / worldSize;
    float border = 2.0 * cellSize / worldSize;
    vec3 acceleration;
    if (all(greaterThan(uvw, vec3(border))) && all(lessThan(uvw, vec3(1.0 - border)))) {
        acceleration = -potentialGradient(position);
    } else {
        float radius = max(length(position), 0.5f);
        acceleration = -diskMass * position / (radius * radius * radius);
    }
    float radius2 = dot(position, position);
    acceleration -= haloVelocity * haloVelocity * position / (radius2 + haloCore * haloCore);
    if (perturberMass > 0.0) {
        vec3 delta = position - perturberPosition;
        float softened2 = dot(delta, delta) + 1.0;
        acceleration -= perturberMass * delta / pow(softened2, 1.5);
    }
    velocity.xyz += 0.5 * dt * acceleration;
    imageStore(velocityMap, cell, velocity);
    imageStore(accelerationMap, cell, vec4(acceleration, 0.0));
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

Galaxy::Galaxy(int particleCount, int textureWidth)
    : particleCount_(std::max(1024, particleCount)),
      textureWidth_(std::max(32, textureWidth)),
      textureHeight_((particleCount_ + textureWidth_ - 1) / textureWidth_) {}

Galaxy::~Galaxy() { release(); }

bool Galaxy::initialize(std::string& error) {
    if (!createPrograms(error)) return false;
    if (!createTextures()) {
        error = "Не удалось создать GPU-текстуры частиц и гравитационной сетки";
        return false;
    }
    if (!multigrid_.initialize(error)) return false;
    reset();
    return true;
}

bool Galaxy::createPrograms(std::string& error) {
    clearDensityProgram_ = buildComputeProgram(clearDensityShader, "Clear density", error);
    if (!clearDensityProgram_) return false;
    driftProgram_ = buildComputeProgram(driftShader, "Leapfrog drift", error);
    if (!driftProgram_) return false;
    scatterProgram_ = buildComputeProgram(scatterShader, "CIC mass deposition", error);
    if (!scatterProgram_) return false;
    kickProgram_ = buildComputeProgram(kickShader, "Gravity and leapfrog kick", error);
    return kickProgram_ != 0;
}

bool Galaxy::createTextures() {
    auto create2D = [&](GLuint& texture) {
        glGenTextures(1, &texture);
        if (!texture) return false;
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, textureWidth_, textureHeight_, 0,
                     GL_RGBA, GL_FLOAT, nullptr);
        return glGetError() == GL_NO_ERROR;
    };
    if (!create2D(position_) || !create2D(velocity_) || !create2D(acceleration_)) return false;

    glGenTextures(1, &density_);
    glBindTexture(GL_TEXTURE_3D, density_);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    gl::TexImage3D(GL_TEXTURE_3D, 0, GL_R32UI, gridSize_, gridSize_, gridSize_, 0,
                   GL_RED_INTEGER, GL_UNSIGNED_INT, nullptr);
    if (glGetError() != GL_NO_ERROR) return false;

    return true;
}

void Galaxy::release() {
    for (GLuint texture : {position_, velocity_, acceleration_, density_})
        if (texture) glDeleteTextures(1, &texture);
    multigrid_.release();
    for (GLuint program : {clearDensityProgram_, driftProgram_, scatterProgram_, kickProgram_})
        if (program) gl::DeleteProgram(program);
    position_ = velocity_ = acceleration_ = density_ = 0;
    clearDensityProgram_ = driftProgram_ = scatterProgram_ = kickProgram_ = 0;
}

void Galaxy::reset() {
    const std::size_t count = static_cast<std::size_t>(particleCount_);
    std::vector<float> positions(count * 4);
    std::vector<float> velocities(count * 4);
    std::vector<float> accelerations(count * 4, 0.0f);
    std::mt19937 random(739391u);
    std::uniform_real_distribution<float> uniform(0.0f, 1.0f);
    std::normal_distribution<float> normal(0.0f, 1.0f);
    std::vector<DiskKinematics> kinematicTable;
    kinematicTable.reserve(kinematicSamples);
    for (int index = 0; index < kinematicSamples; ++index) {
        const float radius = diskRadius * static_cast<float>(index) / (kinematicSamples - 1);
        kinematicTable.push_back(diskKinematicsAt(radius));
    }
    auto sampleKinematics = [&](float radius) {
        const float coordinate = std::clamp(radius / diskRadius, 0.0f, 1.0f) * (kinematicSamples - 1);
        const int lower = std::min(static_cast<int>(coordinate), kinematicSamples - 2);
        const float fraction = coordinate - lower;
        const DiskKinematics& a = kinematicTable[lower];
        const DiskKinematics& b = kinematicTable[lower + 1];
        auto interpolate = [&](float x, float y) { return x + (y - x) * fraction; };
        return DiskKinematics{
            interpolate(a.radialDispersion, b.radialDispersion),
            interpolate(a.azimuthalDispersion, b.azimuthalDispersion),
            interpolate(a.meanAzimuthalSpeed, b.meanAzimuthalSpeed),
            interpolate(a.verticalDispersion, b.verticalDispersion),
            interpolate(a.verticalScale, b.verticalScale)
        };
    };

    for (int index = 0; index < particleCount_; ++index) {
        float radius;
        do {
            radius = diskRadius * uniform(random);
            const float scaledRadius = radius / diskScaleLength;
            if (uniform(random) <= scaledRadius * std::exp(1.0f - scaledRadius)) break;
        } while (true);
        radius = std::max(radius, 0.08f);
        const DiskKinematics kinematics = sampleKinematics(radius);
        const float angle = 2.0f * 3.14159265358979323846f * uniform(random);
        const float cosine = std::cos(angle), sine = std::sin(angle);
        const float verticalSample = std::clamp(uniform(random), 1.0e-5f, 1.0f - 1.0e-5f);
        const float height = std::clamp(
            kinematics.verticalScale * std::atanh(2.0f * verticalSample - 1.0f), -2.0f, 2.0f);
        const float radialVelocity = normal(random) * kinematics.radialDispersion;
        const float tangentialVelocity = kinematics.meanAzimuthalSpeed +
                                         normal(random) * kinematics.azimuthalDispersion;
        const float verticalVelocity = normal(random) * kinematics.verticalDispersion;
        const std::size_t offset = static_cast<std::size_t>(index) * 4;
        positions[offset] = radius * cosine;
        positions[offset + 1] = height;
        positions[offset + 2] = radius * sine;
        positions[offset + 3] = 1.0f;
        velocities[offset] = radialVelocity * cosine - tangentialVelocity * sine;
        velocities[offset + 1] = verticalVelocity;
        velocities[offset + 2] = radialVelocity * sine + tangentialVelocity * cosine;
        velocities[offset + 3] = std::clamp(
            0.12f + 0.055f * radius + 0.20f * (uniform(random) - 0.5f), 0.0f, 1.0f);
    }

    glBindTexture(GL_TEXTURE_2D, position_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, textureWidth_, textureHeight_, GL_RGBA, GL_FLOAT, positions.data());
    glBindTexture(GL_TEXTURE_2D, velocity_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, textureWidth_, textureHeight_, GL_RGBA, GL_FLOAT, velocities.data());
    glBindTexture(GL_TEXTURE_2D, acceleration_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, textureWidth_, textureHeight_, GL_RGBA, GL_FLOAT, accelerations.data());

    multigrid_.reset();
    gl::UseProgram(clearDensityProgram_);
    gl::Uniform3i(0, gridSize_, gridSize_, gridSize_);
    bindImage(0, density_, GL_R32UI, GL_WRITE_ONLY, true);
    dispatchGrid();
    barrier();
    time_ = remainder_ = perturberRemaining_ = perturberBaseMass_ = 0.0f;
    perturber_[0] = 4.5f; perturber_[1] = 0.0f; perturber_[2] = 0.0f;
}

void Galaxy::barrier() {
    gl::MemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

void Galaxy::dispatchParticles() const {
    gl::DispatchCompute((particleCount_ + 63) / 64, 1, 1);
}

void Galaxy::dispatchGrid() const {
    gl::DispatchCompute((gridSize_ + 7) / 8, (gridSize_ + 7) / 8, (gridSize_ + 3) / 4);
}

void Galaxy::bindImage(int unit, GLuint texture, GLenum format, GLenum access, bool texture3D) const {
    gl::BindImageTexture(unit, texture, 0, texture3D ? GL_TRUE : GL_FALSE, 0, access, format);
}

float Galaxy::densityUnit() const {
    const float particleMass = stellarDiskMass / static_cast<float>(particleCount_);
    return fixedPointScale * particleMass / (cellSize * cellSize * cellSize);
}

void Galaxy::bindPotentialSampler(int location, int unit) const {
    gl::Uniform1i(location, unit);
    gl::ActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_3D, multigrid_.potential());
}

void Galaxy::step() {
    const float dt = fixedTimeStep();
    gl::UseProgram(driftProgram_);
    gl::Uniform1i(0, particleCount_);
    gl::Uniform1i(1, textureWidth_);
    gl::Uniform1f(2, dt);
    bindImage(0, position_, GL_RGBA32F, GL_READ_WRITE);
    bindImage(1, velocity_, GL_RGBA32F, GL_READ_WRITE);
    bindImage(2, acceleration_, GL_RGBA32F, GL_READ_ONLY);
    dispatchParticles();
    barrier();

    gl::UseProgram(clearDensityProgram_);
    gl::Uniform3i(0, gridSize_, gridSize_, gridSize_);
    bindImage(0, density_, GL_R32UI, GL_WRITE_ONLY, true);
    dispatchGrid();
    barrier();

    gl::UseProgram(scatterProgram_);
    gl::Uniform1i(0, particleCount_);
    gl::Uniform1i(1, textureWidth_);
    gl::Uniform3i(2, gridSize_, gridSize_, gridSize_);
    gl::Uniform1f(3, worldMin);
    gl::Uniform1f(4, cellSize);
    const float starMass = stellarDiskMass / static_cast<float>(particleCount_);
    gl::Uniform1f(5, starMass / (cellSize * cellSize * cellSize) * fixedPointScale);
    bindImage(0, density_, GL_R32UI, GL_READ_WRITE, true);
    bindImage(1, position_, GL_RGBA32F, GL_READ_ONLY);
    dispatchParticles();
    barrier();

    const float poissonScale = 4.0f * 3.14159265358979323846f * gravity * cellSize * cellSize / fixedPointScale;
    multigrid_.solve(density_, poissonScale);

    gl::UseProgram(kickProgram_);
    bindPotentialSampler(0, 0);
    gl::Uniform1i(1, particleCount_);
    gl::Uniform1i(2, textureWidth_);
    gl::Uniform3f(3, worldMin, worldMin, worldMin);
    gl::Uniform1f(4, worldSize);
    gl::Uniform1f(5, cellSize);
    gl::Uniform1f(6, dt);
    gl::Uniform1f(7, haloVelocity);
    gl::Uniform1f(8, haloCore);
    gl::Uniform3f(9, perturber_[0], perturber_[1], perturber_[2]);
    const float envelope = std::clamp(perturberRemaining_ * 2.0f, 0.0f, 1.0f);
    gl::Uniform1f(10, perturberBaseMass_ * envelope);
    gl::Uniform1f(11, stellarDiskMass);
    gl::Uniform1i(12, gridSize_);
    bindImage(0, position_, GL_RGBA32F, GL_READ_ONLY);
    bindImage(1, velocity_, GL_RGBA32F, GL_READ_WRITE);
    bindImage(2, acceleration_, GL_RGBA32F, GL_WRITE_ONLY);
    dispatchParticles();
    barrier();

    time_ += dt;
    perturberRemaining_ = std::max(0.0f, perturberRemaining_ - dt);
    if (perturberRemaining_ <= 0.0f) perturberBaseMass_ = 0.0f;
}

void Galaxy::advance(float seconds) {
    remainder_ += std::clamp(seconds, 0.0f, 0.075f);
    int steps = 0;
    while (remainder_ + 1.0e-7f >= fixedTimeStep() && steps < 3) {
        step();
        remainder_ -= fixedTimeStep();
        ++steps;
    }
    if (steps == 3) remainder_ = std::min(remainder_, fixedTimeStep());
}

void Galaxy::setPerturber(float x, float y, float z, float mass, float duration) {
    perturber_[0] = std::clamp(x, -24.0f, 24.0f);
    perturber_[1] = std::clamp(y, -6.0f, 6.0f);
    perturber_[2] = std::clamp(z, -24.0f, 24.0f);
    perturberBaseMass_ = std::clamp(mass, 0.0f, 18.0f);
    perturberRemaining_ = std::max(perturberRemaining_, duration);
}

void Galaxy::triggerPerturber() {
    const float angle = time_ * 0.37f;
    setPerturber(5.5f * std::cos(angle), 0.0f, 5.5f * std::sin(angle), 11.0f, 2.5f);
}

GalaxyDiagnostics Galaxy::downloadDiagnostics() const {
    const std::size_t particleTotal = static_cast<std::size_t>(particleCount_);
    const std::size_t gridTotal = static_cast<std::size_t>(gridSize_) * gridSize_ * gridSize_;
    std::vector<float> positions(particleTotal * 4), velocities(particleTotal * 4), accelerations(particleTotal * 4);
    std::vector<float> potential(gridTotal);
    std::vector<std::uint32_t> density(gridTotal);
    glFinish();
    glBindTexture(GL_TEXTURE_2D, position_);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, positions.data());
    glBindTexture(GL_TEXTURE_2D, velocity_);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, velocities.data());
    glBindTexture(GL_TEXTURE_2D, acceleration_);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, accelerations.data());
    glBindTexture(GL_TEXTURE_3D, multigrid_.potential());
    glGetTexImage(GL_TEXTURE_3D, 0, GL_RED, GL_FLOAT, potential.data());
    glBindTexture(GL_TEXTURE_3D, density_);
    glGetTexImage(GL_TEXTURE_3D, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, density.data());

    GalaxyDiagnostics result;
    std::uint64_t fixedMass = 0;
    for (std::uint32_t value : density) fixedMass += value;
    result.depositedMass = static_cast<double>(fixedMass) / fixedPointScale * (cellSize * cellSize * cellSize);

    auto index3D = [&](int x, int y, int z) -> std::size_t {
        return (static_cast<std::size_t>(z) * gridSize_ + y) * gridSize_ + x;
    };
    const double poissonScale = 4.0 * 3.14159265358979323846 * gravity *
                                cellSize * cellSize / fixedPointScale;
    double residualSquared = 0.0;
    std::size_t residualSamples = 0;
    for (int z = 1; z + 1 < gridSize_; ++z) {
        for (int y = 1; y + 1 < gridSize_; ++y) {
            for (int x = 1; x + 1 < gridSize_; ++x) {
                const std::size_t cell = index3D(x, y, z);
                const double center = potential[cell];
                const double neighbors = potential[index3D(x - 1, y, z)] + potential[index3D(x + 1, y, z)] +
                                         potential[index3D(x, y - 1, z)] + potential[index3D(x, y + 1, z)] +
                                         potential[index3D(x, y, z - 1)] + potential[index3D(x, y, z + 1)];
                const double rhs = static_cast<double>(density[cell]) * poissonScale;
                const double residual = rhs - neighbors + 6.0 * center;
                residualSquared += residual * residual;
                ++residualSamples;
            }
        }
    }
    result.poissonResidualRms = std::sqrt(residualSquared / static_cast<double>(residualSamples));

    auto potentialAt = [&](float x, float y, float z) -> double {
        const float gx = (x - worldMin) / cellSize;
        const float gy = (y - worldMin) / cellSize;
        const float gz = (z - worldMin) / cellSize;
        const int ix = static_cast<int>(std::floor(gx));
        const int iy = static_cast<int>(std::floor(gy));
        const int iz = static_cast<int>(std::floor(gz));
        if (ix < 0 || iy < 0 || iz < 0 || ix + 1 >= gridSize_ || iy + 1 >= gridSize_ || iz + 1 >= gridSize_) {
            return -stellarDiskMass / std::max(0.5f, std::sqrt(x * x + y * y + z * z));
        }
        const float fx = gx - ix, fy = gy - iy, fz = gz - iz;
        double value = 0.0;
        for (int dz = 0; dz < 2; ++dz) for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
            const double weight = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy) * (dz ? fz : 1.0f - fz);
            value += weight * potential[index3D(ix + dx, iy + dy, iz + dz)];
        }
        return value;
    };

    const double starMass = static_cast<double>(stellarDiskMass) / particleCount_;
    double radiusSum = 0.0, height2Sum = 0.0, haloPotential = 0.0, stellarPotential = 0.0;
    double mode2Real = 0.0, mode2Imaginary = 0.0, mode2Weight = 0.0;
    for (int index = 0; index < particleCount_; ++index) {
        const std::size_t offset = static_cast<std::size_t>(index) * 4;
        const float x = positions[offset], y = positions[offset + 1], z = positions[offset + 2];
        const float vx = velocities[offset], vy = velocities[offset + 1], vz = velocities[offset + 2];
        const float ax = accelerations[offset], ay = accelerations[offset + 1], az = accelerations[offset + 2];
        result.finite = result.finite && std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
                        std::isfinite(vx) && std::isfinite(vy) && std::isfinite(vz) &&
                        std::isfinite(ax) && std::isfinite(ay) && std::isfinite(az);
        const float radius = std::sqrt(x * x + z * z);
        const float spherical2 = x * x + y * y + z * z;
        const float speed2 = vx * vx + vy * vy + vz * vz;
        result.maximumRadius = std::max(result.maximumRadius, std::sqrt(spherical2));
        result.maximumSpeed = std::max(result.maximumSpeed, std::sqrt(speed2));
        radiusSum += radius;
        height2Sum += static_cast<double>(y) * y;
        result.kineticEnergy += 0.5 * starMass * speed2;
        haloPotential += starMass * 0.5 * haloVelocity * haloVelocity *
                         std::log(spherical2 + haloCore * haloCore);
        stellarPotential += starMass * potentialAt(x, y, z);
        if (radius > 3.0f && radius < 11.0f) {
            const double weight = std::exp(-std::pow((radius - 7.0) / 4.0, 2.0));
            const double angle = std::atan2(static_cast<double>(z), static_cast<double>(x));
            mode2Real += weight * std::cos(2.0 * angle);
            mode2Imaginary += weight * std::sin(2.0 * angle);
            mode2Weight += weight;
        }
    }
    result.meanRadius = static_cast<float>(radiusSum / particleCount_);
    result.rmsHeight = static_cast<float>(std::sqrt(height2Sum / particleCount_));
    if (mode2Weight > 0.0)
        result.mode2Amplitude = static_cast<float>(std::sqrt(mode2Real * mode2Real + mode2Imaginary * mode2Imaginary) / mode2Weight);
    result.totalEnergy = result.kineticEnergy + haloPotential + 0.5 * stellarPotential;
    return result;
}

float Galaxy::initialToomreQ() const { return targetToomreQ; }

std::string Galaxy::rendererName() const {
    const GLubyte* value = glGetString(GL_RENDERER);
    return value ? reinterpret_cast<const char*>(value) : "Unknown OpenGL renderer";
}

} // namespace rg
