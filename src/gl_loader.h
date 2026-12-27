#ifndef GL_LOADER_H
#define GL_LOADER_H

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define GLAPIENTRY __stdcall
#else
#define GLAPIENTRY
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef float GLfloat;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;

#define GL_FALSE                  0
#define GL_TRUE                   1
#define GL_DEPTH_BUFFER_BIT       0x00000100
#define GL_COLOR_BUFFER_BIT       0x00004000
#define GL_LINES                  0x0001
#define GL_TRIANGLES              0x0004
#define GL_DEPTH_TEST             0x0B71
#define GL_CULL_FACE              0x0B44
#define GL_BACK                   0x0405
#define GL_FRONT_AND_BACK         0x0408
#define GL_LINE                   0x1B01
#define GL_FILL                   0x1B02
#define GL_UNSIGNED_INT           0x1405
#define GL_FLOAT                  0x1406
#define GL_ARRAY_BUFFER           0x8892
#define GL_ELEMENT_ARRAY_BUFFER   0x8893
#define GL_STATIC_DRAW            0x88E4
#define GL_FRAGMENT_SHADER        0x8B30
#define GL_VERTEX_SHADER          0x8B31
#define GL_COMPILE_STATUS         0x8B81
#define GL_LINK_STATUS            0x8B82
#define GL_MULTISAMPLE            0x809D
#define GL_TEXTURE_2D             0x0DE1
#define GL_TEXTURE0               0x84C0
#define GL_RGBA                   0x1908
#define GL_UNSIGNED_BYTE          0x1401
#define GL_TEXTURE_MAG_FILTER     0x2800
#define GL_TEXTURE_MIN_FILTER     0x2801
#define GL_TEXTURE_WRAP_S         0x2802
#define GL_TEXTURE_WRAP_T         0x2803
#define GL_LINEAR                 0x2601
#define GL_LINEAR_MIPMAP_LINEAR   0x2703
#define GL_REPEAT                 0x2901
#define GL_CLAMP_TO_EDGE          0x812F
#define GL_MIRRORED_REPEAT        0x8370
#define GL_UNPACK_ALIGNMENT       0x0CF5
#define GL_BLEND                  0x0BE2
#define GL_SRC_ALPHA              0x0302
#define GL_ONE_MINUS_SRC_ALPHA    0x0303

typedef void *(GLAPIENTRY *GLProcLoader)(const char *name);

typedef void   (GLAPIENTRY *PFNGLCLEARCOLORPROC)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void   (GLAPIENTRY *PFNGLCLEARPROC)(GLbitfield);
typedef void   (GLAPIENTRY *PFNGLVIEWPORTPROC)(GLint, GLint, GLsizei, GLsizei);
typedef void   (GLAPIENTRY *PFNGLENABLEPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLDISABLEPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLBLENDFUNCPROC)(GLenum, GLenum);
typedef void   (GLAPIENTRY *PFNGLCULLFACEPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLPOLYGONMODEPROC)(GLenum, GLenum);
typedef void   (GLAPIENTRY *PFNGLLINEWIDTHPROC)(GLfloat);
typedef void   (GLAPIENTRY *PFNGLPIXELSTOREIPROC)(GLenum, GLint);
typedef void   (GLAPIENTRY *PFNGLGENVERTEXARRAYSPROC)(GLsizei, GLuint *);
typedef void   (GLAPIENTRY *PFNGLBINDVERTEXARRAYPROC)(GLuint);
typedef void   (GLAPIENTRY *PFNGLDELETEVERTEXARRAYSPROC)(GLsizei, const GLuint *);
typedef void   (GLAPIENTRY *PFNGLGENBUFFERSPROC)(GLsizei, GLuint *);
typedef void   (GLAPIENTRY *PFNGLBINDBUFFERPROC)(GLenum, GLuint);
typedef void   (GLAPIENTRY *PFNGLBUFFERDATAPROC)(GLenum, GLsizeiptr, const void *, GLenum);
typedef void   (GLAPIENTRY *PFNGLDELETEBUFFERSPROC)(GLsizei, const GLuint *);
typedef void   (GLAPIENTRY *PFNGLGENTEXTURESPROC)(GLsizei, GLuint *);
typedef void   (GLAPIENTRY *PFNGLBINDTEXTUREPROC)(GLenum, GLuint);
typedef void   (GLAPIENTRY *PFNGLDELETETEXTURESPROC)(GLsizei, const GLuint *);
typedef void   (GLAPIENTRY *PFNGLTEXIMAGE2DPROC)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void   (GLAPIENTRY *PFNGLTEXPARAMETERIPROC)(GLenum, GLenum, GLint);
typedef void   (GLAPIENTRY *PFNGLGENERATEMIPMAPPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLACTIVETEXTUREPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLVERTEXATTRIBPOINTERPROC)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
typedef void   (GLAPIENTRY *PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint);
typedef GLuint (GLAPIENTRY *PFNGLCREATESHADERPROC)(GLenum);
typedef void   (GLAPIENTRY *PFNGLSHADERSOURCEPROC)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void   (GLAPIENTRY *PFNGLCOMPILESHADERPROC)(GLuint);
typedef void   (GLAPIENTRY *PFNGLGETSHADERIVPROC)(GLuint, GLenum, GLint *);
typedef void   (GLAPIENTRY *PFNGLGETSHADERINFOLOGPROC)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void   (GLAPIENTRY *PFNGLDELETESHADERPROC)(GLuint);
typedef GLuint (GLAPIENTRY *PFNGLCREATEPROGRAMPROC)(void);
typedef void   (GLAPIENTRY *PFNGLATTACHSHADERPROC)(GLuint, GLuint);
typedef void   (GLAPIENTRY *PFNGLLINKPROGRAMPROC)(GLuint);
typedef void   (GLAPIENTRY *PFNGLGETPROGRAMIVPROC)(GLuint, GLenum, GLint *);
typedef void   (GLAPIENTRY *PFNGLGETPROGRAMINFOLOGPROC)(GLuint, GLsizei, GLsizei *, GLchar *);
typedef void   (GLAPIENTRY *PFNGLUSEPROGRAMPROC)(GLuint);
typedef void   (GLAPIENTRY *PFNGLDELETEPROGRAMPROC)(GLuint);
typedef GLint  (GLAPIENTRY *PFNGLGETUNIFORMLOCATIONPROC)(GLuint, const GLchar *);
typedef void   (GLAPIENTRY *PFNGLUNIFORMMATRIX4FVPROC)(GLint, GLsizei, GLboolean, const GLfloat *);
typedef void   (GLAPIENTRY *PFNGLUNIFORM2FPROC)(GLint, GLfloat, GLfloat);
typedef void   (GLAPIENTRY *PFNGLUNIFORM3FPROC)(GLint, GLfloat, GLfloat, GLfloat);
typedef void   (GLAPIENTRY *PFNGLUNIFORM4FPROC)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
typedef void   (GLAPIENTRY *PFNGLUNIFORM1FPROC)(GLint, GLfloat);
typedef void   (GLAPIENTRY *PFNGLUNIFORM1IPROC)(GLint, GLint);
typedef void   (GLAPIENTRY *PFNGLDRAWELEMENTSPROC)(GLenum, GLsizei, GLenum, const void *);
typedef void   (GLAPIENTRY *PFNGLDRAWARRAYSPROC)(GLenum, GLint, GLsizei);

extern PFNGLCLEARCOLORPROC              glClearColor;
extern PFNGLCLEARPROC                   glClear;
extern PFNGLVIEWPORTPROC                glViewport;
extern PFNGLENABLEPROC                  glEnable;
extern PFNGLDISABLEPROC                 glDisable;
extern PFNGLBLENDFUNCPROC               glBlendFunc;
extern PFNGLCULLFACEPROC                glCullFace;
extern PFNGLPOLYGONMODEPROC             glPolygonMode;
extern PFNGLLINEWIDTHPROC               glLineWidth;
extern PFNGLPIXELSTOREIPROC             glPixelStorei;
extern PFNGLGENVERTEXARRAYSPROC         glGenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC         glBindVertexArray;
extern PFNGLDELETEVERTEXARRAYSPROC      glDeleteVertexArrays;
extern PFNGLGENBUFFERSPROC              glGenBuffers;
extern PFNGLBINDBUFFERPROC              glBindBuffer;
extern PFNGLBUFFERDATAPROC              glBufferData;
extern PFNGLDELETEBUFFERSPROC           glDeleteBuffers;
extern PFNGLGENTEXTURESPROC             glGenTextures;
extern PFNGLBINDTEXTUREPROC             glBindTexture;
extern PFNGLDELETETEXTURESPROC          glDeleteTextures;
extern PFNGLTEXIMAGE2DPROC              glTexImage2D;
extern PFNGLTEXPARAMETERIPROC           glTexParameteri;
extern PFNGLGENERATEMIPMAPPROC          glGenerateMipmap;
extern PFNGLACTIVETEXTUREPROC           glActiveTexture;
extern PFNGLVERTEXATTRIBPOINTERPROC     glVertexAttribPointer;
extern PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
extern PFNGLCREATESHADERPROC            glCreateShader;
extern PFNGLSHADERSOURCEPROC            glShaderSource;
extern PFNGLCOMPILESHADERPROC           glCompileShader;
extern PFNGLGETSHADERIVPROC             glGetShaderiv;
extern PFNGLGETSHADERINFOLOGPROC        glGetShaderInfoLog;
extern PFNGLDELETESHADERPROC            glDeleteShader;
extern PFNGLCREATEPROGRAMPROC           glCreateProgram;
extern PFNGLATTACHSHADERPROC            glAttachShader;
extern PFNGLLINKPROGRAMPROC             glLinkProgram;
extern PFNGLGETPROGRAMIVPROC            glGetProgramiv;
extern PFNGLGETPROGRAMINFOLOGPROC       glGetProgramInfoLog;
extern PFNGLUSEPROGRAMPROC              glUseProgram;
extern PFNGLDELETEPROGRAMPROC           glDeleteProgram;
extern PFNGLGETUNIFORMLOCATIONPROC      glGetUniformLocation;
extern PFNGLUNIFORMMATRIX4FVPROC        glUniformMatrix4fv;
extern PFNGLUNIFORM2FPROC               glUniform2f;
extern PFNGLUNIFORM3FPROC               glUniform3f;
extern PFNGLUNIFORM4FPROC               glUniform4f;
extern PFNGLUNIFORM1FPROC               glUniform1f;
extern PFNGLUNIFORM1IPROC               glUniform1i;
extern PFNGLDRAWELEMENTSPROC            glDrawElements;
extern PFNGLDRAWARRAYSPROC              glDrawArrays;

int gl_loader_init(GLProcLoader loader);

#endif
