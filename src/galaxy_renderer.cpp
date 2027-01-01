#include "galaxy_renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace rg {
namespace {

const char* fullscreenVertexShader = R"GLSL(#version 430 core
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

const char* backgroundFragmentShader = R"GLSL(#version 430 core
layout(location = 0) uniform vec2 renderResolution;
layout(location = 1) uniform vec3 eyePosition;
layout(location = 2) uniform vec3 cameraForward;
layout(location = 3) uniform vec3 cameraRight;
layout(location = 4) uniform vec3 cameraUp;
out vec4 outputColor;

float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}
float noise3(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash31(i), hash31(i + vec3(1,0,0)), f.x),
                   mix(hash31(i + vec3(0,1,0)), hash31(i + vec3(1,1,0)), f.x), f.y),
               mix(mix(hash31(i + vec3(0,0,1)), hash31(i + vec3(1,0,1)), f.x),
                   mix(hash31(i + vec3(0,1,1)), hash31(i + vec3(1,1,1)), f.x), f.y), f.z);
}
float starLayer(vec3 direction, float scale, float threshold) {
    vec3 p = direction * scale;
    vec3 cell = floor(p);
    vec3 local = fract(p) - 0.5;
    float random = hash31(cell);
    float shape = pow(max(0.0, 1.0 - 2.0 * length(local)), 10.0);
    return step(threshold, random) * shape * (0.35 + 0.65 * hash31(cell + 17.3));
}
void main() {
    vec2 ndc = (gl_FragCoord.xy / renderResolution) * 2.0 - 1.0;
    float aspect = renderResolution.x / renderResolution.y;
    vec3 direction = normalize(cameraForward + cameraRight * (ndc.x * aspect * 0.41421356237) +
                               cameraUp * (ndc.y * 0.41421356237));
    float mist = noise3(direction * 4.0) * 0.6 + noise3(direction * 9.0) * 0.4;
    vec3 color = mix(vec3(0.00025,0.0004,0.0009), vec3(0.0010,0.0013,0.0025), mist);
    float stars = starLayer(direction, 190.0, 0.994) + starLayer(direction, 430.0, 0.9985) * 0.55;
    color += vec3(0.62, 0.72, 1.0) * stars * 0.55;
    outputColor = vec4(color, 1.0);
}
)GLSL";

const char* starVertexShader = R"GLSL(#version 430 core
layout(location = 0) uniform sampler2D positionMap;
layout(location = 1) uniform sampler2D velocityMap;
layout(location = 2) uniform int textureWidth;
layout(location = 3) uniform vec3 eyePosition;
layout(location = 4) uniform vec3 cameraForward;
layout(location = 5) uniform vec3 cameraRight;
layout(location = 6) uniform vec3 cameraUp;
layout(location = 7) uniform float renderHeight;
layout(location = 8) uniform float aspect;
layout(location = 9) uniform float materialPass;
layout(location = 10) uniform highp usampler3D densityGrid;
layout(location = 11) uniform float densityUnit;
layout(location = 12) uniform float simulationTime;
out vec3 starColor;
out float starOpacity;
float hash11(float p) {
    p = fract(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return fract(p);
}
float hash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}
float noise3(vec3 p) {
    vec3 cell = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(mix(hash31(cell), hash31(cell + vec3(1,0,0)), f.x),
            mix(hash31(cell + vec3(0,1,0)), hash31(cell + vec3(1,1,0)), f.x), f.y),
        mix(mix(hash31(cell + vec3(0,0,1)), hash31(cell + vec3(1,0,1)), f.x),
            mix(hash31(cell + vec3(0,1,1)), hash31(cell + vec3(1,1,1)), f.x), f.y), f.z);
}
void main() {
    int index = gl_VertexID;
    starOpacity = 0.0;
    if (materialPass > 1.5 && (index % 4) != 0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gl_PointSize = 0.0;
        starColor = vec3(0.0);
        return;
    }
    ivec2 cell = ivec2(index % textureWidth, index / textureWidth);
    vec3 position = texelFetch(positionMap, cell, 0).xyz;
    float seed = texelFetch(velocityMap, cell, 0).w;
    vec3 relative = position - eyePosition;
    float depth = dot(relative, cameraForward);
    if (depth < 0.1) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gl_PointSize = 0.0;
        starColor = vec3(0.0);
        return;
    }
    float x = dot(relative, cameraRight) / (depth * 0.41421356237 * aspect);
    float y = dot(relative, cameraUp) / (depth * 0.41421356237);
    gl_Position = vec4(x, y, 0.0, 1.0);
    float random = hash11(float(index) + 17.17);
    float sizeRandom = hash11(float(index) + 91.73);
    float radius = length(position.xz);
    float radialBirth = smoothstep(0.5, 4.0, radius) * (1.0 - smoothstep(13.0, 16.0, radius));
    float radialDust = smoothstep(1.0, 8.0, radius) * (1.0 - smoothstep(13.0, 16.0, radius));
    float stellarBirth = smoothstep(2.0, 4.0, radius) * (1.0 - smoothstep(13.0, 16.0, radius));
    float population = step(0.84, hash11(float(index) + 211.71));
    float young = 0.0;
    if (population > 0.5 && (materialPass < 0.5 || materialPass > 1.5)) {
        ivec3 densityCell = clamp(ivec3(floor((position + vec3(32.0)) / 0.5)), ivec3(0), ivec3(128));
        float localDensity = float(texelFetch(densityGrid, densityCell, 0).r) / max(densityUnit, 1.0);
        float denseRegion = smoothstep(1.2, 5.0, localDensity) * stellarBirth;
        float stellarAge = fract(hash11(float(index) + 417.13) + simulationTime * 0.065);
        young = denseRegion * population * (1.0 - smoothstep(0.08, 0.50, stellarAge));
    }
    vec3 warm = vec3(1.0, 0.58, 0.30);
    vec3 white = vec3(0.76, 0.85, 1.0);
    vec3 blue = vec3(0.40, 0.64, 1.0);
    vec3 color = mix(warm, white, smoothstep(0.15, 0.62, seed));
    color = mix(color, blue, smoothstep(0.78, 1.0, seed));
    color = mix(color, vec3(0.34, 0.62, 1.0), young);
    float worldSize;
    if (materialPass < 0.5) {
        worldSize = mix(0.040, 0.090, pow(sizeRandom, 3.0));
        gl_PointSize = clamp(worldSize * renderHeight / (depth * 0.82842712474), 2.0, 6.5);
        float luminosity = mix(0.012, 0.32, pow(random, 7.0)) * (1.0 + 4.0 * young);
        starColor = color * luminosity / (gl_PointSize * gl_PointSize);
    } else if (materialPass < 1.5) {
        worldSize = mix(0.22, 0.30, sizeRandom);
        gl_PointSize = clamp(worldSize * renderHeight / (depth * 0.82842712474), 2.5, 12.0);
        starColor = color * 0.024 / (gl_PointSize * gl_PointSize);
    } else {
        worldSize = mix(0.34, 0.58, sizeRandom);
        gl_PointSize = clamp(worldSize * renderHeight / (depth * 0.82842712474), 2.0, 12.0);
        float inverseArea = 1.0 / (gl_PointSize * gl_PointSize);
        float clumps = noise3(position * vec3(0.72, 3.2, 0.72));
        clumps = clumps * 0.65 + noise3(position * vec3(1.65, 5.0, 1.65) + 7.3) * 0.35;
        float dust = smoothstep(0.30, 0.78, clumps);
        vec3 coldGas = vec3(0.055, 0.105, 0.18);
        vec3 warmGas = vec3(0.17, 0.085, 0.045);
        starColor = mix(coldGas, warmGas, clumps) *
                    (0.025 * radialBirth * (0.4 + 0.6 * clumps) * inverseArea);
        starColor += vec3(0.32, 0.065, 0.12) * (0.035 * young * inverseArea);
        starOpacity = radialDust * mix(0.288, 2.40, dust) * inverseArea;
    }
}
)GLSL";

const char* starFragmentShader = R"GLSL(#version 430 core
in vec3 starColor;
in float starOpacity;
out vec4 outputColor;
void main() {
    vec2 centered = gl_PointCoord - 0.5;
    if (dot(centered, centered) > 0.25) discard;
    vec2 q = centered / 0.20;
    const float edge = 0.0439369;
    float profile = max(0.0, exp(-0.5 * dot(q, q)) - edge) / (1.0 - edge);
    float weight = profile * 3.9788736;
    outputColor = vec4(starColor * weight, starOpacity * weight);
}
)GLSL";

const char* brightFragmentShader = R"GLSL(#version 430 core
layout(location = 0) uniform sampler2D sourceImage;
layout(location = 1) uniform vec2 sourceTexel;
layout(location = 2) uniform sampler2D diffuseImage;
layout(location = 3) uniform sampler2D gasImage;
in vec2 uv;
out vec4 outputColor;
void main() {
    vec3 color = texture(sourceImage, uv + sourceTexel * vec2(-0.5,-0.5)).rgb;
    color += texture(sourceImage, uv + sourceTexel * vec2(0.5,-0.5)).rgb;
    color += texture(sourceImage, uv + sourceTexel * vec2(-0.5,0.5)).rgb;
    color += texture(sourceImage, uv + sourceTexel * vec2(0.5,0.5)).rgb;
    color *= 0.25;
    color += texture(diffuseImage, uv).rgb;
    color += texture(gasImage, uv).rgb;
    outputColor = vec4(max(color - vec3(1.10), vec3(0.0)), 1.0);
}
)GLSL";

const char* blurFragmentShader = R"GLSL(#version 430 core
layout(location = 0) uniform sampler2D sourceImage;
layout(location = 1) uniform vec2 direction;
in vec2 uv;
out vec4 outputColor;
void main() {
    vec4 color = texture(sourceImage, uv) * 0.2270270270;
    color += texture(sourceImage, uv + direction * 1.3846153846) * 0.3162162162;
    color += texture(sourceImage, uv - direction * 1.3846153846) * 0.3162162162;
    color += texture(sourceImage, uv + direction * 3.2307692308) * 0.0702702703;
    color += texture(sourceImage, uv - direction * 3.2307692308) * 0.0702702703;
    outputColor = color;
}
)GLSL";

const char* postFragmentShader = R"GLSL(#version 430 core
layout(location = 0) uniform sampler2D sceneImage;
layout(location = 1) uniform sampler2D bloomImage;
layout(location = 2) uniform sampler2D diffuseImage;
layout(location = 3) uniform sampler2D gasImage;
in vec2 uv;
out vec4 outputColor;
vec3 aces(vec3 x) {
    float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
void main() {
    vec4 gas = texture(gasImage, uv);
    float opticalDepth = max(gas.a, 0.0) * 0.12;
    vec3 transmittance = exp(-opticalDepth * vec3(0.75, 1.0, 1.30));
    vec3 hdr = texture(sceneImage, uv).rgb;
    hdr += texture(diffuseImage, uv).rgb;
    hdr += texture(bloomImage, uv).rgb * 0.45;
    hdr = hdr * transmittance + gas.rgb;
    vec2 centered = uv * 2.0 - 1.0;
    float vignette = 1.0 - 0.14 * dot(centered, centered);
    hdr *= clamp(vignette, 0.72, 1.0);
    vec3 color = pow(aces(hdr * 0.72), vec3(1.0 / 2.2));
    outputColor = vec4(color, 1.0);
}
)GLSL";

GLuint buildProgram(const char* vertexSource, const char* fragmentSource, const char* label, std::string& error) {
    auto compile = [&](GLenum type, const char* source, const char* stage) -> GLuint {
        GLuint shader = gl::CreateShader(type);
        gl::ShaderSource(shader, 1, &source, nullptr);
        gl::CompileShader(shader);
        GLint status = 0;
        gl::GetShaderiv(shader, GL_COMPILE_STATUS, &status);
        if (!status) {
            char log[16384]{};
            gl::GetShaderInfoLog(shader, sizeof(log), nullptr, log);
            error = std::string(label) + " " + stage + ": " + log;
            gl::DeleteShader(shader);
            return 0;
        }
        return shader;
    };
    GLuint vertex = compile(GL_VERTEX_SHADER, vertexSource, "vertex");
    if (!vertex) return 0;
    GLuint fragment = compile(GL_FRAGMENT_SHADER, fragmentSource, "fragment");
    if (!fragment) { gl::DeleteShader(vertex); return 0; }
    GLuint program = gl::CreateProgram();
    gl::AttachShader(program, vertex);
    gl::AttachShader(program, fragment);
    gl::LinkProgram(program);
    gl::DeleteShader(vertex);
    gl::DeleteShader(fragment);
    GLint status = 0;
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

Vec3 normalize(Vec3 value) {
    const float length = std::sqrt(dot(value, value));
    return length > 1.0e-20f ? value * (1.0f / length) : Vec3{0.0f, 1.0f, 0.0f};
}

Vec3 Camera::eye() const {
    const float horizontal = std::cos(pitch) * distance;
    return {target.x + std::sin(yaw) * horizontal,
            target.y + std::sin(pitch) * distance,
            target.z + std::cos(yaw) * horizontal};
}

void Camera::orbit(float deltaX, float deltaY) {
    yaw -= deltaX * 0.005f;
    pitch = std::clamp(pitch + deltaY * 0.004f, 0.08f, 1.48f);
}

void Camera::zoom(float wheelDelta) {
    distance *= std::exp(-wheelDelta * 0.0011f);
    distance = std::clamp(distance, 16.0f, 80.0f);
}

GalaxyRenderer::~GalaxyRenderer() { release(); }

bool GalaxyRenderer::initialize(HWND window, HDC device, std::string& error) {
    window_ = window;
    device_ = device;
    starProgram_ = buildProgram(starVertexShader, starFragmentShader, "Stars", error);
    if (!starProgram_) return false;
    backgroundProgram_ = buildProgram(fullscreenVertexShader, backgroundFragmentShader, "Background", error);
    if (!backgroundProgram_) return false;
    brightProgram_ = buildProgram(fullscreenVertexShader, brightFragmentShader, "Bright pass", error);
    if (!brightProgram_) return false;
    blurProgram_ = buildProgram(fullscreenVertexShader, blurFragmentShader, "Bloom blur", error);
    if (!blurProgram_) return false;
    postProgram_ = buildProgram(fullscreenVertexShader, postFragmentShader, "Post processing", error);
    if (!postProgram_) return false;
    gl::GenVertexArrays(1, &emptyVao_);
    RECT client{};
    GetClientRect(window_, &client);
    return resize(client.right - client.left, client.bottom - client.top, &error);
}

bool GalaxyRenderer::resize(int width, int height, std::string* error) {
    width = std::max(width, 320);
    height = std::max(height, 200);
    if (width == width_ && height == height_ && framebuffer_) return true;
    width_ = width;
    height_ = height;
    diffuseWidth_ = std::max(1, width / 2);
    diffuseHeight_ = std::max(1, height / 2);
    gasWidth_ = std::max(1, width / 4);
    gasHeight_ = std::max(1, height / 4);
    bloomWidth_ = std::max(1, width / 4);
    bloomHeight_ = std::max(1, height / 4);
    for (GLuint texture : {sceneTexture_, diffuseA_, diffuseB_, gasA_, gasB_, bloomA_, bloomB_})
        if (texture) glDeleteTextures(1, &texture);
    sceneTexture_ = diffuseA_ = diffuseB_ = gasA_ = gasB_ = bloomA_ = bloomB_ = 0;
    auto allocate = [&](GLuint& texture, int textureWidth, int textureHeight) {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, textureWidth, textureHeight, 0,
                     GL_RGBA, GL_FLOAT, nullptr);
    };
    allocate(sceneTexture_, width_, height_);
    allocate(diffuseA_, diffuseWidth_, diffuseHeight_);
    allocate(diffuseB_, diffuseWidth_, diffuseHeight_);
    allocate(gasA_, gasWidth_, gasHeight_);
    allocate(gasB_, gasWidth_, gasHeight_);
    allocate(bloomA_, bloomWidth_, bloomHeight_);
    allocate(bloomB_, bloomWidth_, bloomHeight_);
    if (!framebuffer_) gl::GenFramebuffers(1, &framebuffer_);
    gl::BindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTexture_, 0);
    if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        if (error) *error = "Не удалось создать HDR-кадр галактики";
        return false;
    }
    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    return glGetError() == GL_NO_ERROR;
}

void GalaxyRenderer::release() {
    for (GLuint program : {starProgram_, backgroundProgram_, brightProgram_, blurProgram_, postProgram_})
        if (program) gl::DeleteProgram(program);
    for (GLuint texture : {sceneTexture_, diffuseA_, diffuseB_, gasA_, gasB_, bloomA_, bloomB_})
        if (texture) glDeleteTextures(1, &texture);
    if (framebuffer_) gl::DeleteFramebuffers(1, &framebuffer_);
    if (emptyVao_) gl::DeleteVertexArrays(1, &emptyVao_);
    starProgram_ = backgroundProgram_ = brightProgram_ = blurProgram_ = postProgram_ = 0;
    sceneTexture_ = diffuseA_ = diffuseB_ = gasA_ = gasB_ = bloomA_ = bloomB_ = framebuffer_ = emptyVao_ = 0;
    width_ = height_ = diffuseWidth_ = diffuseHeight_ = gasWidth_ = gasHeight_ = bloomWidth_ = bloomHeight_ = 0;
}

void GalaxyRenderer::render(const Galaxy& galaxy, const Camera& camera) {
    RECT client{};
    GetClientRect(window_, &client);
    if (!resize(client.right - client.left, client.bottom - client.top)) return;
    const Vec3 eye = camera.eye();
    const Vec3 forward = normalize(camera.target - eye);
    const Vec3 right = normalize(cross(forward, {0.0f, 1.0f, 0.0f}));
    const Vec3 up = normalize(cross(right, forward));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    gl::BindVertexArray(emptyVao_);
    gl::BindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, sceneTexture_, 0);
    glViewport(0, 0, width_, height_);

    gl::UseProgram(backgroundProgram_);
    gl::Uniform2f(0, static_cast<float>(width_), static_cast<float>(height_));
    gl::Uniform3f(1, eye.x, eye.y, eye.z);
    gl::Uniform3f(2, forward.x, forward.y, forward.z);
    gl::Uniform3f(3, right.x, right.y, right.z);
    gl::Uniform3f(4, up.x, up.y, up.z);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::UseProgram(starProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, galaxy.positionTexture());
    gl::Uniform1i(1, 1);
    gl::ActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, galaxy.velocityTexture());
    gl::Uniform1i(2, galaxy.textureWidth());
    gl::Uniform3f(3, eye.x, eye.y, eye.z);
    gl::Uniform3f(4, forward.x, forward.y, forward.z);
    gl::Uniform3f(5, right.x, right.y, right.z);
    gl::Uniform3f(6, up.x, up.y, up.z);
    gl::Uniform1f(7, static_cast<float>(height_));
    gl::Uniform1f(8, static_cast<float>(width_) / height_);
    gl::Uniform1f(9, 0.0f);
    gl::Uniform1i(10, 3);
    gl::ActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_3D, galaxy.densityTexture());
    gl::Uniform1f(11, galaxy.densityUnit());
    gl::Uniform1f(12, galaxy.time());
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDrawArrays(GL_POINTS, 0, galaxy.particleCount());
    glDisable(GL_BLEND);

    glDisable(GL_PROGRAM_POINT_SIZE);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, diffuseA_, 0);
    glViewport(0, 0, diffuseWidth_, diffuseHeight_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    gl::UseProgram(starProgram_);
    gl::Uniform1f(7, static_cast<float>(diffuseHeight_));
    gl::Uniform1f(8, static_cast<float>(width_) / height_);
    gl::Uniform1f(9, 1.0f);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDrawArrays(GL_POINTS, 0, galaxy.particleCount());
    glDisable(GL_BLEND);
    glDisable(GL_PROGRAM_POINT_SIZE);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, diffuseB_, 0);
    gl::UseProgram(blurProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, diffuseA_);
    gl::Uniform2f(1, 1.0f / diffuseWidth_, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, diffuseA_, 0);
    glBindTexture(GL_TEXTURE_2D, diffuseB_);
    gl::Uniform2f(1, 0.0f, 1.0f / diffuseHeight_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gasA_, 0);
    glViewport(0, 0, gasWidth_, gasHeight_);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    gl::UseProgram(starProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, galaxy.positionTexture());
    gl::Uniform1i(1, 1);
    gl::ActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, galaxy.velocityTexture());
    gl::Uniform1f(7, static_cast<float>(gasHeight_));
    gl::Uniform1f(8, static_cast<float>(width_) / height_);
    gl::Uniform1f(9, 2.0f);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDrawArrays(GL_POINTS, 0, galaxy.particleCount());
    glDisable(GL_BLEND);
    glDisable(GL_PROGRAM_POINT_SIZE);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gasB_, 0);
    gl::UseProgram(blurProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gasA_);
    gl::Uniform2f(1, 1.25f / gasWidth_, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gasA_, 0);
    glBindTexture(GL_TEXTURE_2D, gasB_);
    gl::Uniform2f(1, 0.0f, 1.25f / gasHeight_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomA_, 0);
    glViewport(0, 0, bloomWidth_, bloomHeight_);
    gl::UseProgram(brightProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    gl::Uniform2f(1, 1.0f / width_, 1.0f / height_);
    gl::Uniform1i(2, 2);
    gl::ActiveTexture(GL_TEXTURE0 + 2);
    glBindTexture(GL_TEXTURE_2D, diffuseA_);
    gl::Uniform1i(3, 3);
    gl::ActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_2D, gasA_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomB_, 0);
    gl::UseProgram(blurProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, bloomA_);
    gl::Uniform2f(1, 1.0f / bloomWidth_, 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomA_, 0);
    glBindTexture(GL_TEXTURE_2D, bloomB_);
    gl::Uniform2f(1, 0.0f, 1.0f / bloomHeight_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    gl::UseProgram(postProgram_);
    gl::Uniform1i(0, 0);
    gl::ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture_);
    gl::Uniform1i(1, 1);
    gl::ActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, bloomA_);
    gl::Uniform1i(2, 2);
    gl::ActiveTexture(GL_TEXTURE0 + 2);
    glBindTexture(GL_TEXTURE_2D, diffuseA_);
    gl::Uniform1i(3, 3);
    gl::ActiveTexture(GL_TEXTURE0 + 3);
    glBindTexture(GL_TEXTURE_2D, gasA_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    if (!screenshotPath_.empty()) {
        saveScreenshot();
        screenshotPath_.clear();
    }
    SwapBuffers(device_);
}

bool GalaxyRenderer::screenToWorld(int x, int y, int width, int height, const Camera& camera,
                                   float planeY, Vec3& point) const {
    if (width <= 0 || height <= 0) return false;
    const Vec3 eye = camera.eye();
    const Vec3 forward = normalize(camera.target - eye);
    const Vec3 right = normalize(cross(forward, {0.0f, 1.0f, 0.0f}));
    const Vec3 up = normalize(cross(right, forward));
    const float ndcX = 2.0f * (static_cast<float>(x) + 0.5f) / width - 1.0f;
    const float ndcY = 1.0f - 2.0f * (static_cast<float>(y) + 0.5f) / height;
    const float aspect = static_cast<float>(width) / height;
    Vec3 direction = normalize(forward + right * (ndcX * aspect * 0.41421356237f) +
                               up * (ndcY * 0.41421356237f));
    if (std::abs(direction.y) < 1.0e-5f) return false;
    const float t = (planeY - eye.y) / direction.y;
    if (t <= 0.0f) return false;
    point = eye + direction * t;
    return true;
}

GasDiagnostics GalaxyRenderer::downloadGasDiagnostics() const {
    GasDiagnostics result;
    if (!gasA_ || gasWidth_ <= 0 || gasHeight_ <= 0) return result;
    glFinish();
    std::vector<float> pixels(static_cast<std::size_t>(gasWidth_) * gasHeight_ * 4);
    glBindTexture(GL_TEXTURE_2D, gasA_);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, pixels.data());
    double emission = 0.0, opticalDepth = 0.0;
    for (std::size_t offset = 0; offset < pixels.size(); offset += 4) {
        emission += (pixels[offset] + pixels[offset + 1] + pixels[offset + 2]) / 3.0;
        opticalDepth += pixels[offset + 3];
        result.maximumOpticalDepth = std::max(result.maximumOpticalDepth,
                                              static_cast<double>(pixels[offset + 3]));
    }
    const double count = static_cast<double>(pixels.size() / 4);
    result.meanEmission = emission / count;
    result.meanOpticalDepth = opticalDepth / count;
    return result;
}

bool GalaxyRenderer::saveScreenshot() {
    glFinish();
    const int rowSize = (width_ * 3 + 3) & ~3;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(rowSize) * height_);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, width_, height_, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    for (int y = 0; y < height_; ++y) for (int x = 0; x < width_; ++x) {
        const std::size_t offset = static_cast<std::size_t>(y) * rowSize + x * 3;
        std::swap(pixels[offset], pixels[offset + 2]);
    }
    const std::filesystem::path path(screenshotPath_);
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    if (!output) return false;
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
    info.biSize = sizeof(info);
    info.biWidth = width_;
    info.biHeight = height_;
    info.biPlanes = 1;
    info.biBitCount = 24;
    info.biCompression = BI_RGB;
    output.write(reinterpret_cast<const char*>(&file), sizeof(file));
    output.write(reinterpret_cast<const char*>(&info), sizeof(info));
    output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    return output.good();
}

} // namespace rg
