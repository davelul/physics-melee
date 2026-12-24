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
#include "external/glad.h"

struct Program {
    GLuint id = 0;
    std::unordered_map<const char*, GLint> loc;   // keyed by literal address: no hashing of strings per draw
    // Sources are concatenated: #version, defines, common.glsl, then the parts.
    void build(const char* name, const std::string& defines, std::initializer_list<const char*> vs, std::initializer_list<const char*> fs);
    void destroy() { if (id) glDeleteProgram(id); id = 0; loc.clear(); }
    GLint operator[](const char* n);
    void use() const { glUseProgram(id); }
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
