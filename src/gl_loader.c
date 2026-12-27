#include "gl_loader.h"

#include <stdio.h>

PFNGLCLEARCOLORPROC              glClearColor = NULL;
PFNGLCLEARPROC                   glClear = NULL;
PFNGLVIEWPORTPROC                glViewport = NULL;
PFNGLENABLEPROC                  glEnable = NULL;
PFNGLDISABLEPROC                 glDisable = NULL;
PFNGLBLENDFUNCPROC               glBlendFunc = NULL;
PFNGLCULLFACEPROC                glCullFace = NULL;
PFNGLPOLYGONMODEPROC             glPolygonMode = NULL;
PFNGLLINEWIDTHPROC               glLineWidth = NULL;
PFNGLPIXELSTOREIPROC             glPixelStorei = NULL;
PFNGLGENVERTEXARRAYSPROC         glGenVertexArrays = NULL;
PFNGLBINDVERTEXARRAYPROC         glBindVertexArray = NULL;
PFNGLDELETEVERTEXARRAYSPROC      glDeleteVertexArrays = NULL;
PFNGLGENBUFFERSPROC              glGenBuffers = NULL;
PFNGLBINDBUFFERPROC              glBindBuffer = NULL;
PFNGLBUFFERDATAPROC              glBufferData = NULL;
PFNGLDELETEBUFFERSPROC           glDeleteBuffers = NULL;
PFNGLGENTEXTURESPROC             glGenTextures = NULL;
PFNGLBINDTEXTUREPROC             glBindTexture = NULL;
PFNGLDELETETEXTURESPROC          glDeleteTextures = NULL;
PFNGLTEXIMAGE2DPROC              glTexImage2D = NULL;
PFNGLTEXPARAMETERIPROC           glTexParameteri = NULL;
PFNGLGENERATEMIPMAPPROC          glGenerateMipmap = NULL;
PFNGLACTIVETEXTUREPROC           glActiveTexture = NULL;
PFNGLVERTEXATTRIBPOINTERPROC     glVertexAttribPointer = NULL;
PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray = NULL;
PFNGLCREATESHADERPROC            glCreateShader = NULL;
PFNGLSHADERSOURCEPROC            glShaderSource = NULL;
PFNGLCOMPILESHADERPROC           glCompileShader = NULL;
PFNGLGETSHADERIVPROC             glGetShaderiv = NULL;
PFNGLGETSHADERINFOLOGPROC        glGetShaderInfoLog = NULL;
PFNGLDELETESHADERPROC            glDeleteShader = NULL;
PFNGLCREATEPROGRAMPROC           glCreateProgram = NULL;
PFNGLATTACHSHADERPROC            glAttachShader = NULL;
PFNGLLINKPROGRAMPROC             glLinkProgram = NULL;
PFNGLGETPROGRAMIVPROC            glGetProgramiv = NULL;
PFNGLGETPROGRAMINFOLOGPROC       glGetProgramInfoLog = NULL;
PFNGLUSEPROGRAMPROC              glUseProgram = NULL;
PFNGLDELETEPROGRAMPROC           glDeleteProgram = NULL;
PFNGLGETUNIFORMLOCATIONPROC      glGetUniformLocation = NULL;
PFNGLUNIFORMMATRIX4FVPROC        glUniformMatrix4fv = NULL;
PFNGLUNIFORM2FPROC               glUniform2f = NULL;
PFNGLUNIFORM3FPROC               glUniform3f = NULL;
PFNGLUNIFORM4FPROC               glUniform4f = NULL;
PFNGLUNIFORM1FPROC               glUniform1f = NULL;
PFNGLUNIFORM1IPROC               glUniform1i = NULL;
PFNGLDRAWELEMENTSPROC            glDrawElements = NULL;
PFNGLDRAWARRAYSPROC              glDrawArrays = NULL;

#define LOAD_GL(type, name)                                     \
    do {                                                        \
        name = (type)loader(#name);                             \
        if (!name) {                                            \
            fprintf(stderr, "OpenGL missing symbol: %s\n", #name); \
            ok = 0;                                             \
        }                                                       \
    } while (0)

int gl_loader_init(GLProcLoader loader) {
    if (!loader) return -1;
    int ok = 1;
    LOAD_GL(PFNGLCLEARCOLORPROC,              glClearColor);
    LOAD_GL(PFNGLCLEARPROC,                   glClear);
    LOAD_GL(PFNGLVIEWPORTPROC,                glViewport);
    LOAD_GL(PFNGLENABLEPROC,                  glEnable);
    LOAD_GL(PFNGLDISABLEPROC,                 glDisable);
    LOAD_GL(PFNGLBLENDFUNCPROC,               glBlendFunc);
    LOAD_GL(PFNGLCULLFACEPROC,                glCullFace);
    LOAD_GL(PFNGLPOLYGONMODEPROC,             glPolygonMode);
    LOAD_GL(PFNGLLINEWIDTHPROC,               glLineWidth);
    LOAD_GL(PFNGLPIXELSTOREIPROC,             glPixelStorei);
    LOAD_GL(PFNGLGENVERTEXARRAYSPROC,         glGenVertexArrays);
    LOAD_GL(PFNGLBINDVERTEXARRAYPROC,         glBindVertexArray);
    LOAD_GL(PFNGLDELETEVERTEXARRAYSPROC,      glDeleteVertexArrays);
    LOAD_GL(PFNGLGENBUFFERSPROC,              glGenBuffers);
    LOAD_GL(PFNGLBINDBUFFERPROC,              glBindBuffer);
    LOAD_GL(PFNGLBUFFERDATAPROC,              glBufferData);
    LOAD_GL(PFNGLDELETEBUFFERSPROC,           glDeleteBuffers);
    LOAD_GL(PFNGLGENTEXTURESPROC,             glGenTextures);
    LOAD_GL(PFNGLBINDTEXTUREPROC,             glBindTexture);
    LOAD_GL(PFNGLDELETETEXTURESPROC,          glDeleteTextures);
    LOAD_GL(PFNGLTEXIMAGE2DPROC,              glTexImage2D);
    LOAD_GL(PFNGLTEXPARAMETERIPROC,           glTexParameteri);
    LOAD_GL(PFNGLGENERATEMIPMAPPROC,          glGenerateMipmap);
    LOAD_GL(PFNGLACTIVETEXTUREPROC,           glActiveTexture);
    LOAD_GL(PFNGLVERTEXATTRIBPOINTERPROC,     glVertexAttribPointer);
    LOAD_GL(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray);
    LOAD_GL(PFNGLCREATESHADERPROC,            glCreateShader);
    LOAD_GL(PFNGLSHADERSOURCEPROC,            glShaderSource);
    LOAD_GL(PFNGLCOMPILESHADERPROC,           glCompileShader);
    LOAD_GL(PFNGLGETSHADERIVPROC,             glGetShaderiv);
    LOAD_GL(PFNGLGETSHADERINFOLOGPROC,        glGetShaderInfoLog);
    LOAD_GL(PFNGLDELETESHADERPROC,            glDeleteShader);
    LOAD_GL(PFNGLCREATEPROGRAMPROC,           glCreateProgram);
    LOAD_GL(PFNGLATTACHSHADERPROC,            glAttachShader);
    LOAD_GL(PFNGLLINKPROGRAMPROC,             glLinkProgram);
    LOAD_GL(PFNGLGETPROGRAMIVPROC,            glGetProgramiv);
    LOAD_GL(PFNGLGETPROGRAMINFOLOGPROC,       glGetProgramInfoLog);
    LOAD_GL(PFNGLUSEPROGRAMPROC,              glUseProgram);
    LOAD_GL(PFNGLDELETEPROGRAMPROC,           glDeleteProgram);
    LOAD_GL(PFNGLGETUNIFORMLOCATIONPROC,      glGetUniformLocation);
    LOAD_GL(PFNGLUNIFORMMATRIX4FVPROC,        glUniformMatrix4fv);
    LOAD_GL(PFNGLUNIFORM2FPROC,               glUniform2f);
    LOAD_GL(PFNGLUNIFORM3FPROC,               glUniform3f);
    LOAD_GL(PFNGLUNIFORM4FPROC,               glUniform4f);
    LOAD_GL(PFNGLUNIFORM1FPROC,               glUniform1f);
    LOAD_GL(PFNGLUNIFORM1IPROC,               glUniform1i);
    LOAD_GL(PFNGLDRAWELEMENTSPROC,            glDrawElements);
    LOAD_GL(PFNGLDRAWARRAYSPROC,              glDrawArrays);
    return ok ? 0 : -1;
}
