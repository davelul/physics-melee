#pragma once
// Thin OpenGL 3.3 layer. The renderer talks to GL directly (UBOs, MRT, instancing, buffer pooling) and hands a clean
// state back to rlgl when it is done. raylib's loader (glad) is reused; the function pointers live in rlgl.
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/vec.h"
#include "cut/mesh.h"
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include "external/glad.h"
#endif

struct Program {
    GLuint id = 0;
    std::unordered_map<const char*, GLint> loc;   // keyed by literal address: no hashing of strings per draw
    // Sources are concatenated: #version, defines, common.glsl, then the parts.
    // build() only hands the sources over, so that a driver with a parallel compiler can work on all of them at once;
    // the first use waits for the result. done() tells whether that wait is over (browsers; elsewhere always true).
    void build(const char* name, const std::string& defines, std::initializer_list<const char*> vs, std::initializer_list<const char*> fs);
    bool done() const;
    bool settled() const { return !pending; }
    void settle() { if (pending) finish(); }
    void destroy() { if (id) glDeleteProgram(id); id = 0; pending = false; loc.clear(); }
    GLint operator[](const char* n);
    void use() { if (pending) finish(); glUseProgram(id); }
private:
    void finish();
    bool pending = false; GLuint sh[2]{}; std::string name;
};

struct Target {      // offscreen framebuffer
    GLuint fbo = 0, tex[2]{}, depth = 0;
    int w = 0, h = 0, n = 0;
    void make(int w, int h, std::initializer_list<GLenum> colors, bool withDepth, bool linear);
    void destroy();
    void bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }
};

// GPU copy of a CpuMesh. Buffers come from a pool of power-of-two sizes, so a split (dozens of new meshes in one frame)
// reuses storage instead of allocating.
struct GpuMesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    int vcap = 0, icap = 0, count = 0;
    Vector3 lo{}, hi{};
};
class MeshPool {
public:
    GpuMesh upload(const CpuMesh& m);
    void release(GpuMesh& g);
    void destroy();
private:
    std::map<std::pair<int, int>, std::vector<GpuMesh>> free;
};

struct Stream {      // per-frame vertex/instance data
    GLuint vao = 0, vbo = 0;
    size_t cap = 0;
    void upload(const void* d, size_t bytes);
};
GLuint makeDepthTexture(int w, int h, bool compare);
void bindTex(int unit, GLenum target, GLuint id);
