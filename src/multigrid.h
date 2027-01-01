#pragma once

#include "galaxy_gl.h"

#include <string>
#include <vector>

namespace rg {

class PoissonMultigrid {
public:
    explicit PoissonMultigrid(int fineSize = 129);
    ~PoissonMultigrid();
    PoissonMultigrid(const PoissonMultigrid&) = delete;
    PoissonMultigrid& operator=(const PoissonMultigrid&) = delete;

    bool initialize(std::string& error);
    void release();
    void reset();
    void setEnabled(bool enabled) { enabled_ = enabled; }
    void solve(GLuint densityGrid, float poissonScale);

    GLuint potential() const;
    int levelCount() const { return enabled_ ? static_cast<int>(levels_.size()) : 1; }
    const char* description() const {
        return enabled_ ? "4 x V(2,2) geometric multigrid, weighted Jacobi omega=0.8, warm-started"
                        : "20 fine-grid Jacobi iterations, warm-started";
    }

private:
    struct Level {
        int size = 0;
        GLuint potential[2] = {0, 0};
        GLuint rhs = 0;
        int index = 0;
    };

    bool createPrograms(std::string& error);
    bool createTextures();
    void smooth(int levelIndex, int iterations, bool resetInitialGuess, float omega = -1.0f);
    void computeResidual(int levelIndex);
    void restrictResidual(int levelIndex);
    void prolongAndAdd(int levelIndex);

    static void dispatch(int size);
    static void barrier();
    static void bindImage(int unit, GLuint texture, GLenum access);

    int fineSize_;
    bool enabled_ = true;
    std::vector<Level> levels_;
    GLuint prepareRhsProgram_ = 0;
    GLuint smoothProgram_ = 0;
    GLuint residualProgram_ = 0;
    GLuint restrictProgram_ = 0;
    GLuint prolongProgram_ = 0;
};

} // namespace rg
