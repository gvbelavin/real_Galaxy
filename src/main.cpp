#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include "galaxy.h"
#include "galaxy_renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <string>
#include <vector>

namespace rg {

class Application {
public:
    bool initialize(HWND window, HDC device, bool multigridEnabled) {
        window_ = window;
        galaxy_.setMultigridEnabled(multigridEnabled);
        if (!galaxy_.initialize(error_)) return false;
        if (!renderer_.initialize(window, device, error_)) return false;
        return true;
    }
    void shutdown() {
        renderer_.release();
        galaxy_.release();
    }
    void update(float seconds) {
        if (paused_) return;
        galaxy_.advance(seconds);
        if (cinematic_) camera_.yaw += seconds * 0.065f;
    }
    void present() { renderer_.render(galaxy_, camera_); }
    void updateTitle(float fps) {
        wchar_t title[512];
        swprintf(title, 512, L"REAL GALAXY  |  %.1f FPS  |  %d звёзд  |  PM %d³  |  t %.2f%s%s",
                 fps, galaxy_.particleCount(), galaxy_.gridResolution(), galaxy_.time(),
                 cinematic_ ? L"  |  облёт" : L"", paused_ ? L"  |  пауза" : L"");
        SetWindowTextW(window_, title);
    }
    void onKey(WPARAM key) {
        switch (key) {
        case VK_SPACE: galaxy_.triggerPerturber(); break;
        case 'P': paused_ = !paused_; break;
        case 'R': galaxy_.reset(); break;
        case 'C': cinematic_ = !cinematic_; break;
        case 'H':
        case VK_F1:
            MessageBoxW(window_,
                        L"ЛКМ и движение — временный массивный объект в плоскости диска\n"
                        L"ПКМ — вращение камеры\n"
                        L"Колесо — масштаб\n"
                        L"Space — сильное гравитационное возмущение\n"
                        L"C — кинематографичный облёт камеры\n"
                        L"P — пауза\nR — новая галактика\nEsc — выход",
                        L"Real Galaxy — управление", MB_OK | MB_ICONINFORMATION);
            break;
        default: break;
        }
    }
    void applyPerturber(int x, int y) {
        RECT client{};
        GetClientRect(window_, &client);
        Vec3 world;
        if (renderer_.screenToWorld(x, y, client.right, client.bottom, camera_, 0.0f, world))
            galaxy_.setPerturber(world.x, world.y, world.z, 7.0f, 0.65f);
    }
    void onLeftDown(int x, int y) {
        leftDragging_ = true;
        lastMouse_ = POINT{x, y};
        SetCapture(window_);
        applyPerturber(x, y);
    }
    void onRightDown(int x, int y) {
        rightDragging_ = true;
        lastMouse_ = POINT{x, y};
        SetCapture(window_);
    }
    void onLeftUp() { leftDragging_ = false; if (!rightDragging_) ReleaseCapture(); }
    void onRightUp() { rightDragging_ = false; if (!leftDragging_) ReleaseCapture(); }
    void onMouseMove(int x, int y) {
        const int deltaX = x - lastMouse_.x;
        const int deltaY = y - lastMouse_.y;
        if (rightDragging_) camera_.orbit(static_cast<float>(deltaX), static_cast<float>(deltaY));
        if (leftDragging_) applyPerturber(x, y);
        lastMouse_ = POINT{x, y};
    }
    void onWheel(int delta) { camera_.zoom(static_cast<float>(delta)); }
    void perturb() { galaxy_.triggerPerturber(); }
    void requestScreenshot(const std::wstring& path) { renderer_.saveNextFrame(path); }
    const Galaxy& galaxy() const { return galaxy_; }
    const GalaxyRenderer& renderer() const { return renderer_; }
    const std::string& error() const { return error_; }
private:
    HWND window_ = nullptr;
    Galaxy galaxy_;
    GalaxyRenderer renderer_;
    Camera camera_;
    bool paused_ = false;
    bool cinematic_ = false;
    bool leftDragging_ = false;
    bool rightDragging_ = false;
    POINT lastMouse_{0, 0};
    std::string error_;
};

Application* application = nullptr;

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) DestroyWindow(window);
        else if (application && (lParam & (1 << 30)) == 0) application->onKey(wParam);
        return 0;
    case WM_LBUTTONDOWN:
        if (application) application->onLeftDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    case WM_RBUTTONDOWN:
        if (application) application->onRightDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    case WM_LBUTTONUP: if (application) application->onLeftUp(); return 0;
    case WM_RBUTTONUP: if (application) application->onRightUp(); return 0;
    case WM_MOUSEMOVE:
        if (application) application->onMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    case WM_MOUSEWHEEL: if (application) application->onWheel(GET_WHEEL_DELTA_WPARAM(wParam)); return 0;
    default: return DefWindowProcW(window, message, wParam, lParam);
    }
}

void writeReport(const Application& app, const std::wstring& path,
                 const std::vector<float>& frameTimes, float fps,
                 const GalaxyDiagnostics* initial, const GalaxyDiagnostics* beforePerturbation) {
    std::ofstream output(std::filesystem::path(path), std::ios::binary);
    if (!output) return;
    output << "Mode: GPU particle-mesh self-gravitating N-body disk\n";
    output << "OpenGL renderer: " << app.galaxy().rendererName() << "\n";
    output << "Particles: " << app.galaxy().particleCount() << "\n";
    output << "Poisson grid: " << app.galaxy().gridResolution() << "^3\n";
    output << "Gravity solver: " << app.galaxy().gravitySolver() << "\n";
    output << "Multigrid levels: " << app.galaxy().multigridLevels() << "\n";
    output << "Initial disk model: exponential surface density, asymmetric drift, sech^2 vertical sheet\n";
    output << "Interstellar medium: particle-bound gas, Beer-Lambert dust extinction, density-triggered young-star tracers\n";
    output << "Target Toomre Q: " << app.galaxy().initialToomreQ() << "\n";
    output << "Fixed time step: " << app.galaxy().fixedTimeStep() << "\n";
    output << "Simulation time: " << app.galaxy().time() << "\n";
    output << "Output resolution: " << app.renderer().outputWidth() << "x" << app.renderer().outputHeight() << "\n";
    const GasDiagnostics gas = app.renderer().downloadGasDiagnostics();
    output << std::scientific;
    output << "Gas mean emission: " << gas.meanEmission << "\n";
    output << "Gas mean optical depth: " << gas.meanOpticalDepth << "\n";
    output << "Gas maximum optical depth: " << gas.maximumOpticalDepth << "\n";
    output << std::fixed;
    output << "Smoothed FPS: " << fps << "\n";
    if (!frameTimes.empty()) {
        std::vector<float> sorted = frameTimes;
        std::sort(sorted.begin(), sorted.end());
        double seconds = 0.0;
        for (float value : sorted) seconds += value;
        const std::size_t slowCount = std::max<std::size_t>(1, (sorted.size() + 99) / 100);
        double slowSeconds = 0.0;
        for (std::size_t index = sorted.size() - slowCount; index < sorted.size(); ++index) slowSeconds += sorted[index];
        const std::size_t p99 = std::min(sorted.size() - 1,
            static_cast<std::size_t>(std::ceil(sorted.size() * 0.99)) - 1);
        output << std::fixed << std::setprecision(4);
        output << "Measured frames: " << sorted.size() << "\n";
        output << "Average FPS: " << sorted.size() / seconds << "\n";
        output << "1% low FPS: " << slowCount / slowSeconds << "\n";
        output << "99th percentile frame time: " << sorted[p99] * 1000.0f << " ms\n";
        output << "Maximum frame time: " << sorted.back() * 1000.0f << " ms\n";
        std::vector<std::pair<float, std::size_t>> indexed;
        indexed.reserve(frameTimes.size());
        for (std::size_t index = 0; index < frameTimes.size(); ++index)
            indexed.emplace_back(frameTimes[index], index);
        std::sort(indexed.begin(), indexed.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t index = 0; index < std::min<std::size_t>(8, indexed.size()); ++index) {
            output << "Slow frame sample: measurement " << indexed[index].second + 1 << ", "
                   << indexed[index].first * 1000.0f << " ms\n";
        }
    }
    output << "GL error before diagnostics: " << glGetError() << "\n";
    const GalaxyDiagnostics diagnostics = app.galaxy().downloadDiagnostics();
    output << std::fixed << std::setprecision(7);
    output << "Finite state: " << (diagnostics.finite ? "yes" : "no") << "\n";
    output << "Expected disk mass: " << app.galaxy().diskMass() << "\n";
    output << "Deposited disk mass: " << diagnostics.depositedMass << "\n";
    output << "Mass deposition error: " << 100.0 * (diagnostics.depositedMass - app.galaxy().diskMass()) /
              app.galaxy().diskMass() << " %\n";
    output << "Kinetic energy: " << diagnostics.kineticEnergy << "\n";
    output << "Total energy: " << diagnostics.totalEnergy << "\n";
    output << "Poisson scaled residual RMS: " << std::scientific << diagnostics.poissonResidualRms << std::fixed << "\n";
    if (initial) {
        output << "Initial total energy: " << initial->totalEnergy << "\n";
        output << "Total energy drift: " << 100.0 * (diagnostics.totalEnergy - initial->totalEnergy) /
                  std::max(1.0e-12, std::abs(initial->totalEnergy)) << " %\n";
        output << "Initial m=2 amplitude: " << initial->mode2Amplitude << "\n";
        output << "Initial mean cylindrical radius: " << initial->meanRadius << "\n";
        output << "Initial RMS disk height: " << initial->rmsHeight << "\n";
    }
    if (beforePerturbation && initial) {
        output << "Unperturbed total energy: " << beforePerturbation->totalEnergy << "\n";
        output << "Unperturbed energy drift: " <<
            100.0 * (beforePerturbation->totalEnergy - initial->totalEnergy) /
            std::max(1.0e-12, std::abs(initial->totalEnergy)) << " %\n";
        output << "Unperturbed mean cylindrical radius: " << beforePerturbation->meanRadius << "\n";
        output << "Unperturbed RMS disk height: " << beforePerturbation->rmsHeight << "\n";
        output << "Unperturbed m=2 amplitude: " << beforePerturbation->mode2Amplitude << "\n";
        output << "Unperturbed Poisson scaled residual RMS: " << std::scientific <<
            beforePerturbation->poissonResidualRms << std::fixed << "\n";
    }
    output << "Final m=2 amplitude: " << diagnostics.mode2Amplitude << "\n";
    output << "Maximum speed: " << diagnostics.maximumSpeed << "\n";
    output << "Maximum radius: " << diagnostics.maximumRadius << "\n";
    output << "Mean cylindrical radius: " << diagnostics.meanRadius << "\n";
    output << "RMS disk height: " << diagnostics.rmsHeight << "\n";
    output << "GL error: " << glGetError() << "\n";
}

} // namespace rg

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    bool smokeTest = false, performanceTest = false;
    bool multigridEnabled = true;
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    if (arguments) {
        if (argumentCount >= 2) {
            const bool jacobiSmoke = std::wcscmp(arguments[1], L"--jacobi-smoke") == 0;
            const bool jacobiPerformance = std::wcscmp(arguments[1], L"--jacobi-performance-smoke") == 0;
            smokeTest = std::wcscmp(arguments[1], L"--smoke") == 0 || jacobiSmoke;
            performanceTest = std::wcscmp(arguments[1], L"--performance-smoke") == 0 || jacobiPerformance;
            multigridEnabled = !jacobiSmoke && !jacobiPerformance;
        }
        LocalFree(arguments);
    }
    const bool automated = smokeTest || performanceTest;
    SetProcessDPIAware();
    const wchar_t* className = L"RealGalaxyWindow";
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = rg::windowProcedure;
    windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassExW(&windowClass)) return 1;
    RECT desired{0, 0, 1920, 1080};
    AdjustWindowRect(&desired, WS_POPUP, FALSE);
    HWND window = CreateWindowExW(0, className, L"Real Galaxy — GPU Self-Gravitating Disk",
                                  WS_POPUP, 0, 0, desired.right - desired.left, desired.bottom - desired.top,
                                  nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    HDC device = GetDC(window);
    PIXELFORMATDESCRIPTOR pixelFormat{};
    pixelFormat.nSize = sizeof(pixelFormat);
    pixelFormat.nVersion = 1;
    pixelFormat.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pixelFormat.iPixelType = PFD_TYPE_RGBA;
    pixelFormat.cColorBits = 32;
    pixelFormat.cDepthBits = 24;
    pixelFormat.iLayerType = PFD_MAIN_PLANE;
    const int format = ChoosePixelFormat(device, &pixelFormat);
    if (!format || !SetPixelFormat(device, format, &pixelFormat)) return 1;
    HGLRC legacy = wglCreateContext(device);
    if (!legacy || !wglMakeCurrent(device, legacy)) return 1;
    using CreateContextAttribsFn = HGLRC (WINAPI*)(HDC, HGLRC, const int*);
    auto createContextAttribs = reinterpret_cast<CreateContextAttribsFn>(wglGetProcAddress("wglCreateContextAttribsARB"));
    if (!createContextAttribs) return 1;
    const int attributes[] = {0x2091, 4, 0x2092, 3, 0x9126, 0x00000001, 0};
    HGLRC context = createContextAttribs(device, nullptr, attributes);
    if (!context || !wglMakeCurrent(device, context)) return 1;
    wglDeleteContext(legacy);
    if (!rg::gl::loadAll()) return 1;
    using SwapIntervalFn = BOOL (WINAPI*)(int);
    auto swapInterval = reinterpret_cast<SwapIntervalFn>(wglGetProcAddress("wglSwapIntervalEXT"));
    if (swapInterval) swapInterval(0);

    rg::Application app;
    rg::application = &app;
    if (!app.initialize(window, device, multigridEnabled)) {
        std::ofstream error("Real_galaxy/build/init_error.txt", std::ios::binary);
        error << app.error();
        error.close();
        if (!automated) MessageBoxA(window, app.error().c_str(), "Real Galaxy — ошибка OpenGL", MB_OK | MB_ICONERROR);
        rg::application = nullptr;
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context);
        ReleaseDC(window, device);
        DestroyWindow(window);
        return 3;
    }
    const int testScale = std::max(1, static_cast<int>(std::lround(0.025f / app.galaxy().fixedTimeStep())));
    ShowWindow(window, showCommand);
    UpdateWindow(window);
    auto previous = std::chrono::steady_clock::now();
    int frames = 0;
    float fps = 60.0f;
    bool running = true, hasInitial = false, hasBeforePerturbation = false;
    MSG message{};
    std::vector<float> frameTimes;
    rg::GalaxyDiagnostics initial, beforePerturbation;
    while (running) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) { running = false; break; }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running) break;
        const auto now = std::chrono::steady_clock::now();
        const float elapsed = std::chrono::duration<float>(now - previous).count();
        previous = now;
        app.update(automated ? app.galaxy().fixedTimeStep() : std::min(elapsed, 0.075f));
        app.present();
        if (automated) glFinish();
        if (elapsed > 0.0f) fps += (std::min(1.0f / elapsed, 1000.0f) - fps) * 0.06f;
        ++frames;
        if (performanceTest && frames > 30 * testScale && elapsed > 0.0f) frameTimes.push_back(elapsed);
        if (!automated && frames % 300 == 0) app.updateTitle(fps);
        if (smokeTest) {
            if (frames == 30 * testScale) { initial = app.galaxy().downloadDiagnostics(); hasInitial = true; }
            if (frames == 370 * testScale) { beforePerturbation = app.galaxy().downloadDiagnostics(); hasBeforePerturbation = true; }
            if (frames == 140 * testScale) app.requestScreenshot(L"Real_galaxy/build/galaxy_early.bmp");
            if (frames == 380 * testScale) app.perturb();
            if (frames == 460 * testScale) app.requestScreenshot(L"Real_galaxy/build/galaxy_perturbed.bmp");
            if (frames == 690 * testScale) app.requestScreenshot(L"Real_galaxy/build/galaxy_spiral.bmp");
            if (frames >= 720 * testScale) PostQuitMessage(0);
        }
        if (performanceTest) {
            if (frames == 110 * testScale) app.perturb();
            if (frames >= 360 * testScale) PostQuitMessage(0);
        }
    }
    if (automated) rg::writeReport(app,
        performanceTest ? L"Real_galaxy/build/galaxy_performance_report.txt" : L"Real_galaxy/build/galaxy_smoke_report.txt",
        frameTimes, fps, hasInitial ? &initial : nullptr,
        hasBeforePerturbation ? &beforePerturbation : nullptr);
    app.shutdown();
    rg::application = nullptr;
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    ReleaseDC(window, device);
    DestroyWindow(window);
    return static_cast<int>(message.wParam);
}
