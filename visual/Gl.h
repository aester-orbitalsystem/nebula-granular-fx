#pragma once

#include <type_traits>

namespace nebula::visual
{

// Returns the address of an OpenGL function, or null. On Windows, wglGetProcAddress does not know the
// OpenGL 1.1 functions, so the caller must also look in opengl32.dll.
using GetFunction = void* (*) (const char* name);

#ifdef _WIN32
 #define NEBULA_GL_CALL __stdcall
#else
 #define NEBULA_GL_CALL
#endif

// The OpenGL functions the nebula uses, loaded per context.
struct Gl
{
    void (NEBULA_GL_CALL* ActiveTexture) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* AttachShader) (unsigned, unsigned) = nullptr;
    void (NEBULA_GL_CALL* BindFramebuffer) (unsigned, unsigned) = nullptr;
    void (NEBULA_GL_CALL* BindTexture) (unsigned, unsigned) = nullptr;
    void (NEBULA_GL_CALL* BindVertexArray) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* BlendFunc) (unsigned, unsigned) = nullptr;
    unsigned (NEBULA_GL_CALL* CheckFramebufferStatus) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* Clear) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* ClearColor) (float, float, float, float) = nullptr;
    void (NEBULA_GL_CALL* ColorMask) (unsigned char, unsigned char, unsigned char, unsigned char) = nullptr;
    void (NEBULA_GL_CALL* CompileShader) (unsigned) = nullptr;
    unsigned (NEBULA_GL_CALL* CreateProgram) () = nullptr;
    unsigned (NEBULA_GL_CALL* CreateShader) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* DeleteFramebuffers) (int, const unsigned*) = nullptr;
    void (NEBULA_GL_CALL* DeleteProgram) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* DeleteShader) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* DeleteTextures) (int, const unsigned*) = nullptr;
    void (NEBULA_GL_CALL* DeleteVertexArrays) (int, const unsigned*) = nullptr;
    void (NEBULA_GL_CALL* Disable) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* DrawArrays) (unsigned, int, int) = nullptr;
    void (NEBULA_GL_CALL* Enable) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* FramebufferTexture2D) (unsigned, unsigned, unsigned, unsigned, int) = nullptr;
    void (NEBULA_GL_CALL* GenFramebuffers) (int, unsigned*) = nullptr;
    void (NEBULA_GL_CALL* GenTextures) (int, unsigned*) = nullptr;
    void (NEBULA_GL_CALL* GenVertexArrays) (int, unsigned*) = nullptr;
    void (NEBULA_GL_CALL* GetProgramiv) (unsigned, unsigned, int*) = nullptr;
    void (NEBULA_GL_CALL* GetShaderInfoLog) (unsigned, int, int*, char*) = nullptr;
    void (NEBULA_GL_CALL* GetShaderiv) (unsigned, unsigned, int*) = nullptr;
    int (NEBULA_GL_CALL* GetUniformLocation) (unsigned, const char*) = nullptr;
    void (NEBULA_GL_CALL* LinkProgram) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* PixelStorei) (unsigned, int) = nullptr;
    void (NEBULA_GL_CALL* ShaderSource) (unsigned, int, const char*const*, const int*) = nullptr;
    void (NEBULA_GL_CALL* TexImage2D) (unsigned, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (NEBULA_GL_CALL* TexImage3D) (unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*) = nullptr;
    void (NEBULA_GL_CALL* TexParameteri) (unsigned, unsigned, int) = nullptr;
    void (NEBULA_GL_CALL* Uniform1f) (int, float) = nullptr;
    void (NEBULA_GL_CALL* Uniform1fv) (int, int, const float*) = nullptr;
    void (NEBULA_GL_CALL* Uniform1i) (int, int) = nullptr;
    void (NEBULA_GL_CALL* Uniform2f) (int, float, float) = nullptr;
    void (NEBULA_GL_CALL* Uniform2fv) (int, int, const float*) = nullptr;
    void (NEBULA_GL_CALL* Uniform3fv) (int, int, const float*) = nullptr;
    void (NEBULA_GL_CALL* Uniform4f) (int, float, float, float, float) = nullptr;
    void (NEBULA_GL_CALL* Uniform4fv) (int, int, const float*) = nullptr;
    void (NEBULA_GL_CALL* UseProgram) (unsigned) = nullptr;
    void (NEBULA_GL_CALL* Viewport) (int, int, int, int) = nullptr;

    // Returns null, or the name of the first function that is missing.
    const char* load (GetFunction get)
    {
        const char* missing = nullptr;
        const auto find = [&] (auto& function, const char* name)
        {
            function = reinterpret_cast<std::remove_reference_t<decltype (function)>> (get (name));
            if (function == nullptr && missing == nullptr)
                missing = name;
        };
        find (ActiveTexture, "glActiveTexture");
        find (AttachShader, "glAttachShader");
        find (BindFramebuffer, "glBindFramebuffer");
        find (BindTexture, "glBindTexture");
        find (BindVertexArray, "glBindVertexArray");
        find (BlendFunc, "glBlendFunc");
        find (CheckFramebufferStatus, "glCheckFramebufferStatus");
        find (Clear, "glClear");
        find (ClearColor, "glClearColor");
        find (ColorMask, "glColorMask");
        find (CompileShader, "glCompileShader");
        find (CreateProgram, "glCreateProgram");
        find (CreateShader, "glCreateShader");
        find (DeleteFramebuffers, "glDeleteFramebuffers");
        find (DeleteProgram, "glDeleteProgram");
        find (DeleteShader, "glDeleteShader");
        find (DeleteTextures, "glDeleteTextures");
        find (DeleteVertexArrays, "glDeleteVertexArrays");
        find (Disable, "glDisable");
        find (DrawArrays, "glDrawArrays");
        find (Enable, "glEnable");
        find (FramebufferTexture2D, "glFramebufferTexture2D");
        find (GenFramebuffers, "glGenFramebuffers");
        find (GenTextures, "glGenTextures");
        find (GenVertexArrays, "glGenVertexArrays");
        find (GetProgramiv, "glGetProgramiv");
        find (GetShaderInfoLog, "glGetShaderInfoLog");
        find (GetShaderiv, "glGetShaderiv");
        find (GetUniformLocation, "glGetUniformLocation");
        find (LinkProgram, "glLinkProgram");
        find (PixelStorei, "glPixelStorei");
        find (ShaderSource, "glShaderSource");
        find (TexImage2D, "glTexImage2D");
        find (TexImage3D, "glTexImage3D");
        find (TexParameteri, "glTexParameteri");
        find (Uniform1f, "glUniform1f");
        find (Uniform1fv, "glUniform1fv");
        find (Uniform1i, "glUniform1i");
        find (Uniform2f, "glUniform2f");
        find (Uniform2fv, "glUniform2fv");
        find (Uniform3fv, "glUniform3fv");
        find (Uniform4f, "glUniform4f");
        find (Uniform4fv, "glUniform4fv");
        find (UseProgram, "glUseProgram");
        find (Viewport, "glViewport");
        return missing;
    }
};

inline constexpr unsigned NEBULA_GL_BLEND = 0x0BE2;
inline constexpr unsigned NEBULA_GL_CLAMP_TO_EDGE = 0x812F;
inline constexpr unsigned NEBULA_GL_COLOR_ATTACHMENT0 = 0x8CE0;
inline constexpr unsigned NEBULA_GL_COLOR_BUFFER_BIT = 0x00004000;
inline constexpr unsigned NEBULA_GL_COMPILE_STATUS = 0x8B81;
inline constexpr unsigned NEBULA_GL_CULL_FACE = 0x0B44;
inline constexpr unsigned NEBULA_GL_DEPTH_TEST = 0x0B71;
inline constexpr unsigned NEBULA_GL_FRAGMENT_SHADER = 0x8B30;
inline constexpr unsigned NEBULA_GL_FRAMEBUFFER = 0x8D40;
inline constexpr unsigned NEBULA_GL_FRAMEBUFFER_COMPLETE = 0x8CD5;
inline constexpr unsigned NEBULA_GL_HALF_FLOAT = 0x140B;
inline constexpr unsigned NEBULA_GL_LINEAR = 0x2601;
inline constexpr unsigned NEBULA_GL_LINK_STATUS = 0x8B82;
inline constexpr unsigned NEBULA_GL_ONE = 1;
inline constexpr unsigned NEBULA_GL_ONE_MINUS_SRC_COLOR = 0x0301;
inline constexpr unsigned NEBULA_GL_REPEAT = 0x2901;
inline constexpr unsigned NEBULA_GL_RGBA = 0x1908;
inline constexpr unsigned NEBULA_GL_RGBA16F = 0x881A;
inline constexpr unsigned NEBULA_GL_RGBA8 = 0x8058;
inline constexpr unsigned NEBULA_GL_SCISSOR_TEST = 0x0C11;
inline constexpr unsigned NEBULA_GL_STENCIL_TEST = 0x0B90;
inline constexpr unsigned NEBULA_GL_TEXTURE0 = 0x84C0;
inline constexpr unsigned NEBULA_GL_TEXTURE_2D = 0x0DE1;
inline constexpr unsigned NEBULA_GL_TEXTURE_3D = 0x806F;
inline constexpr unsigned NEBULA_GL_TEXTURE_MAG_FILTER = 0x2800;
inline constexpr unsigned NEBULA_GL_TEXTURE_MIN_FILTER = 0x2801;
inline constexpr unsigned NEBULA_GL_TEXTURE_WRAP_R = 0x8072;
inline constexpr unsigned NEBULA_GL_TEXTURE_WRAP_S = 0x2802;
inline constexpr unsigned NEBULA_GL_TEXTURE_WRAP_T = 0x2803;
inline constexpr unsigned NEBULA_GL_TRIANGLES = 0x0004;
inline constexpr unsigned char NEBULA_GL_TRUE = 1;
inline constexpr unsigned NEBULA_GL_UNPACK_ALIGNMENT = 0x0CF5;
inline constexpr unsigned NEBULA_GL_UNSIGNED_BYTE = 0x1401;
inline constexpr unsigned NEBULA_GL_VERTEX_SHADER = 0x8B31;

} // namespace nebula::visual
