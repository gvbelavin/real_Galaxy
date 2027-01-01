#include "galaxy_gl.h"

namespace rg::gl {

ActiveTextureFn ActiveTexture = nullptr;
TexImage3DFn TexImage3D = nullptr;
TexSubImage3DFn TexSubImage3D = nullptr;
CreateShaderFn CreateShader = nullptr;
ShaderSourceFn ShaderSource = nullptr;
CompileShaderFn CompileShader = nullptr;
GetShaderivFn GetShaderiv = nullptr;
GetShaderInfoLogFn GetShaderInfoLog = nullptr;
CreateProgramFn CreateProgram = nullptr;
AttachShaderFn AttachShader = nullptr;
LinkProgramFn LinkProgram = nullptr;
GetProgramivFn GetProgramiv = nullptr;
GetProgramInfoLogFn GetProgramInfoLog = nullptr;
UseProgramFn UseProgram = nullptr;
DeleteShaderFn DeleteShader = nullptr;
DeleteProgramFn DeleteProgram = nullptr;
GetUniformLocationFn GetUniformLocation = nullptr;
Uniform1iFn Uniform1i = nullptr;
Uniform1fFn Uniform1f = nullptr;
Uniform2fFn Uniform2f = nullptr;
Uniform3fFn Uniform3f = nullptr;
Uniform4fFn Uniform4f = nullptr;
Uniform2iFn Uniform2i = nullptr;
Uniform3iFn Uniform3i = nullptr;
Uniform1uiFn Uniform1ui = nullptr;
BindImageTextureFn BindImageTexture = nullptr;
DispatchComputeFn DispatchCompute = nullptr;
MemoryBarrierFn MemoryBarrier = nullptr;
GenVertexArraysFn GenVertexArrays = nullptr;
BindVertexArrayFn BindVertexArray = nullptr;
DeleteVertexArraysFn DeleteVertexArrays = nullptr;
GenFramebuffersFn GenFramebuffers = nullptr;
BindFramebufferFn BindFramebuffer = nullptr;
FramebufferTexture2DFn FramebufferTexture2D = nullptr;
DeleteFramebuffersFn DeleteFramebuffers = nullptr;
CheckFramebufferStatusFn CheckFramebufferStatus = nullptr;

namespace {

void* address(HMODULE library, const char* name) {
    void* result = reinterpret_cast<void*>(wglGetProcAddress(name));
    if (!result && library) result = reinterpret_cast<void*>(GetProcAddress(library, name));
    return result;
}

template<typename T>
bool load(HMODULE library, T& function, const char* name) {
    function = reinterpret_cast<T>(address(library, name));
    return function != nullptr;
}

} // namespace

bool loadAll() {
    HMODULE library = GetModuleHandleW(L"opengl32.dll");
    if (!library) library = LoadLibraryW(L"opengl32.dll");
    if (!library) return false;

#define RG_LOAD(name) if (!load(library, name, "gl" #name)) return false
    RG_LOAD(ActiveTexture);
    RG_LOAD(TexImage3D);
    RG_LOAD(TexSubImage3D);
    RG_LOAD(CreateShader);
    RG_LOAD(ShaderSource);
    RG_LOAD(CompileShader);
    RG_LOAD(GetShaderiv);
    RG_LOAD(GetShaderInfoLog);
    RG_LOAD(CreateProgram);
    RG_LOAD(AttachShader);
    RG_LOAD(LinkProgram);
    RG_LOAD(GetProgramiv);
    RG_LOAD(GetProgramInfoLog);
    RG_LOAD(UseProgram);
    RG_LOAD(DeleteShader);
    RG_LOAD(DeleteProgram);
    RG_LOAD(GetUniformLocation);
    RG_LOAD(Uniform1i);
    RG_LOAD(Uniform1f);
    RG_LOAD(Uniform2f);
    RG_LOAD(Uniform3f);
    RG_LOAD(Uniform4f);
    RG_LOAD(Uniform2i);
    RG_LOAD(Uniform3i);
    RG_LOAD(Uniform1ui);
    RG_LOAD(BindImageTexture);
    RG_LOAD(DispatchCompute);
    RG_LOAD(MemoryBarrier);
    RG_LOAD(GenVertexArrays);
    RG_LOAD(BindVertexArray);
    RG_LOAD(DeleteVertexArrays);
    RG_LOAD(GenFramebuffers);
    RG_LOAD(BindFramebuffer);
    RG_LOAD(FramebufferTexture2D);
    RG_LOAD(DeleteFramebuffers);
    RG_LOAD(CheckFramebufferStatus);
#undef RG_LOAD
    return true;
}

} // namespace rg::gl
