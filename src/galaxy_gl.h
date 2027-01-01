#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>

using GLchar = char;

#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D 0x806F
#endif
#ifndef GL_TEXTURE_WRAP_R
#define GL_TEXTURE_WRAP_R 0x8072
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_COMPUTE_SHADER
#define GL_COMPUTE_SHADER 0x91B9
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_READ_ONLY
#define GL_READ_ONLY 0x88B8
#endif
#ifndef GL_WRITE_ONLY
#define GL_WRITE_ONLY 0x88B9
#endif
#ifndef GL_READ_WRITE
#define GL_READ_WRITE 0x88BA
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif
#ifndef GL_R16F
#define GL_R16F 0x822D
#endif
#ifndef GL_R32F
#define GL_R32F 0x822E
#endif
#ifndef GL_R32UI
#define GL_R32UI 0x8236
#endif
#ifndef GL_RED_INTEGER
#define GL_RED_INTEGER 0x8D94
#endif
#ifndef GL_PROGRAM_POINT_SIZE
#define GL_PROGRAM_POINT_SIZE 0x8642
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#endif
#ifndef GL_COLOR_ATTACHMENT0
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_FRAMEBUFFER_COMPLETE
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif
#ifndef GL_SHADER_IMAGE_ACCESS_BARRIER_BIT
#define GL_SHADER_IMAGE_ACCESS_BARRIER_BIT 0x00000020
#endif
#ifndef GL_TEXTURE_FETCH_BARRIER_BIT
#define GL_TEXTURE_FETCH_BARRIER_BIT 0x00000008
#endif

namespace rg::gl {

using ActiveTextureFn = void (APIENTRY*)(GLenum);
using TexImage3DFn = void (APIENTRY*)(GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei,
                                      GLint, GLenum, GLenum, const void*);
using TexSubImage3DFn = void (APIENTRY*)(GLenum, GLint, GLint, GLint, GLint,
                                         GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*);
using CreateShaderFn = GLuint (APIENTRY*)(GLenum);
using ShaderSourceFn = void (APIENTRY*)(GLuint, GLsizei, const GLchar* const*, const GLint*);
using CompileShaderFn = void (APIENTRY*)(GLuint);
using GetShaderivFn = void (APIENTRY*)(GLuint, GLenum, GLint*);
using GetShaderInfoLogFn = void (APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
using CreateProgramFn = GLuint (APIENTRY*)();
using AttachShaderFn = void (APIENTRY*)(GLuint, GLuint);
using LinkProgramFn = void (APIENTRY*)(GLuint);
using GetProgramivFn = void (APIENTRY*)(GLuint, GLenum, GLint*);
using GetProgramInfoLogFn = void (APIENTRY*)(GLuint, GLsizei, GLsizei*, GLchar*);
using UseProgramFn = void (APIENTRY*)(GLuint);
using DeleteShaderFn = void (APIENTRY*)(GLuint);
using DeleteProgramFn = void (APIENTRY*)(GLuint);
using GetUniformLocationFn = GLint (APIENTRY*)(GLuint, const GLchar*);
using Uniform1iFn = void (APIENTRY*)(GLint, GLint);
using Uniform1fFn = void (APIENTRY*)(GLint, GLfloat);
using Uniform2fFn = void (APIENTRY*)(GLint, GLfloat, GLfloat);
using Uniform3fFn = void (APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat);
using Uniform4fFn = void (APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
using Uniform2iFn = void (APIENTRY*)(GLint, GLint, GLint);
using Uniform3iFn = void (APIENTRY*)(GLint, GLint, GLint, GLint);
using BindImageTextureFn = void (APIENTRY*)(GLuint, GLuint, GLint, GLboolean, GLint, GLenum, GLenum);
using DispatchComputeFn = void (APIENTRY*)(GLuint, GLuint, GLuint);
using MemoryBarrierFn = void (APIENTRY*)(GLbitfield);
using GenVertexArraysFn = void (APIENTRY*)(GLsizei, GLuint*);
using BindVertexArrayFn = void (APIENTRY*)(GLuint);
using DeleteVertexArraysFn = void (APIENTRY*)(GLsizei, const GLuint*);
using GenFramebuffersFn = void (APIENTRY*)(GLsizei, GLuint*);
using BindFramebufferFn = void (APIENTRY*)(GLenum, GLuint);
using FramebufferTexture2DFn = void (APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
using DeleteFramebuffersFn = void (APIENTRY*)(GLsizei, const GLuint*);
using CheckFramebufferStatusFn = GLenum (APIENTRY*)(GLenum);

extern ActiveTextureFn ActiveTexture;
extern TexImage3DFn TexImage3D;
extern TexSubImage3DFn TexSubImage3D;
extern CreateShaderFn CreateShader;
extern ShaderSourceFn ShaderSource;
extern CompileShaderFn CompileShader;
extern GetShaderivFn GetShaderiv;
extern GetShaderInfoLogFn GetShaderInfoLog;
extern CreateProgramFn CreateProgram;
extern AttachShaderFn AttachShader;
extern LinkProgramFn LinkProgram;
extern GetProgramivFn GetProgramiv;
extern GetProgramInfoLogFn GetProgramInfoLog;
extern UseProgramFn UseProgram;
extern DeleteShaderFn DeleteShader;
extern DeleteProgramFn DeleteProgram;
extern GetUniformLocationFn GetUniformLocation;
extern Uniform1iFn Uniform1i;
extern Uniform1fFn Uniform1f;
extern Uniform2fFn Uniform2f;
extern Uniform3fFn Uniform3f;
extern Uniform4fFn Uniform4f;
extern Uniform2iFn Uniform2i;
extern Uniform3iFn Uniform3i;
using Uniform1uiFn = void (APIENTRY*)(GLint, GLuint);
extern Uniform1uiFn Uniform1ui;
extern BindImageTextureFn BindImageTexture;
extern DispatchComputeFn DispatchCompute;
extern MemoryBarrierFn MemoryBarrier;
extern GenVertexArraysFn GenVertexArrays;
extern BindVertexArrayFn BindVertexArray;
extern DeleteVertexArraysFn DeleteVertexArrays;
extern GenFramebuffersFn GenFramebuffers;
extern BindFramebufferFn BindFramebuffer;
extern FramebufferTexture2DFn FramebufferTexture2D;
extern DeleteFramebuffersFn DeleteFramebuffers;
extern CheckFramebufferStatusFn CheckFramebufferStatus;

bool loadAll();

} // namespace rg::gl
