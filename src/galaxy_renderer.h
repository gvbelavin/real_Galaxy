#pragma once

#include "galaxy.h"

#include <string>

namespace rg {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float b) { return {a.x * b, a.y * b, a.z * b}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 normalize(Vec3 value);

struct Camera {
    float yaw = 0.70f;
    float pitch = 1.00f;
    float distance = 33.0f;
    Vec3 target{0.0f, 0.0f, 0.0f};
    Vec3 eye() const;
    void orbit(float deltaX, float deltaY);
    void zoom(float wheelDelta);
};

struct GasDiagnostics {
    double meanEmission = 0.0;
    double meanOpticalDepth = 0.0;
    double maximumOpticalDepth = 0.0;
};

class GalaxyRenderer {
public:
    GalaxyRenderer() = default;
    ~GalaxyRenderer();
    GalaxyRenderer(const GalaxyRenderer&) = delete;
    GalaxyRenderer& operator=(const GalaxyRenderer&) = delete;

    bool initialize(HWND window, HDC device, std::string& error);
    void release();
    void render(const Galaxy& galaxy, const Camera& camera);
    void saveNextFrame(const std::wstring& path) { screenshotPath_ = path; }
    bool screenToWorld(int x, int y, int width, int height, const Camera& camera,
                       float planeY, Vec3& point) const;
    int outputWidth() const { return width_; }
    int outputHeight() const { return height_; }
    GasDiagnostics downloadGasDiagnostics() const;

private:
    bool resize(int width, int height, std::string* error = nullptr);
    bool saveScreenshot();

    HWND window_ = nullptr;
    HDC device_ = nullptr;
    int width_ = 0, height_ = 0;
    int diffuseWidth_ = 0, diffuseHeight_ = 0;
    int gasWidth_ = 0, gasHeight_ = 0;
    int bloomWidth_ = 0, bloomHeight_ = 0;
    GLuint starProgram_ = 0;
    GLuint backgroundProgram_ = 0;
    GLuint brightProgram_ = 0;
    GLuint blurProgram_ = 0;
    GLuint postProgram_ = 0;
    GLuint framebuffer_ = 0;
    GLuint sceneTexture_ = 0;
    GLuint diffuseA_ = 0;
    GLuint diffuseB_ = 0;
    GLuint gasA_ = 0;
    GLuint gasB_ = 0;
    GLuint bloomA_ = 0;
    GLuint bloomB_ = 0;
    GLuint emptyVao_ = 0;
    std::wstring screenshotPath_;
};

} // namespace rg
