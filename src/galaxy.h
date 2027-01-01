#pragma once

#include "galaxy_gl.h"
#include "multigrid.h"

#include <string>

namespace rg {

struct GalaxyDiagnostics {
    bool finite = true;
    float maximumSpeed = 0.0f;
    float maximumRadius = 0.0f;
    float meanRadius = 0.0f;
    float rmsHeight = 0.0f;
    float mode2Amplitude = 0.0f;
    double depositedMass = 0.0;
    double kineticEnergy = 0.0;
    double totalEnergy = 0.0;
    double poissonResidualRms = 0.0;
};

class Galaxy {
public:
    explicit Galaxy(int particleCount = 262144, int textureWidth = 1024);
    ~Galaxy();
    Galaxy(const Galaxy&) = delete;
    Galaxy& operator=(const Galaxy&) = delete;

    bool initialize(std::string& error);
    void setMultigridEnabled(bool enabled) { multigrid_.setEnabled(enabled); }
    void release();
    void reset();
    void advance(float seconds);
    void setPerturber(float x, float y, float z, float mass = 7.0f, float duration = 0.55f);
    void triggerPerturber();

    int particleCount() const { return particleCount_; }
    int textureWidth() const { return textureWidth_; }
    int gridResolution() const { return gridSize_; }
    int multigridLevels() const { return multigrid_.levelCount(); }
    const char* gravitySolver() const { return multigrid_.description(); }
    float initialToomreQ() const;
    float time() const { return time_; }
    float fixedTimeStep() const { return 0.025f; }
    float diskMass() const { return 12.0f; }
    GLuint positionTexture() const { return position_; }
    GLuint velocityTexture() const { return velocity_; }
    GLuint densityTexture() const { return density_; }
    float densityUnit() const;
    GalaxyDiagnostics downloadDiagnostics() const;
    std::string rendererName() const;

private:
    bool createPrograms(std::string& error);
    bool createTextures();
    void step();
    void barrier();
    void dispatchParticles() const;
    void dispatchGrid() const;
    void bindImage(int unit, GLuint texture, GLenum format, GLenum access, bool texture3D = false) const;
    void bindPotentialSampler(int location, int unit) const;

    int particleCount_;
    int textureWidth_;
    int textureHeight_;
    int gridSize_ = 129;
    float time_ = 0.0f;
    float remainder_ = 0.0f;
    float perturber_[3] = {4.5f, 0.0f, 0.0f};
    float perturberBaseMass_ = 0.0f;
    float perturberRemaining_ = 0.0f;

    GLuint position_ = 0;
    GLuint velocity_ = 0;
    GLuint acceleration_ = 0;
    GLuint density_ = 0;
    PoissonMultigrid multigrid_{129};

    GLuint clearDensityProgram_ = 0;
    GLuint driftProgram_ = 0;
    GLuint scatterProgram_ = 0;
    GLuint kickProgram_ = 0;
};

} // namespace rg
