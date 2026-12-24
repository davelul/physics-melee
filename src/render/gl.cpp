#include "render/gl.h"
#include <cstring>
#include "shaders.gen.h"

static GLuint compile(GLenum type, const char* name, const std::string& src) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096]{};
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        TraceLog(LOG_WARNING, "SHADER %s (%s): %s", name, type == GL_VERTEX_SHADER ? "vs" : "fs", log);
    }
    return s;
}
void Program::build(const char* name, const std::string& defines, std::initializer_list<const char*> vs, std::initializer_list<const char*> fs) {
    destroy();
    std::string head = "#version 330\n" + defines + rs_shaders::common_glsl;
    auto join = [&](std::initializer_list<const char*> l) { std::string s = head; for (auto* p : l) { s += p; s += "\n"; } return s; };
    GLuint v = compile(GL_VERTEX_SHADER, name, join(vs)), f = compile(GL_FRAGMENT_SHADER, name, join(fs));
    id = glCreateProgram();
    glAttachShader(id, v); glAttachShader(id, f);
    glLinkProgram(id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]{};
        glGetProgramInfoLog(id, sizeof log, nullptr, log);
        TraceLog(LOG_WARNING, "SHADER %s link: %s", name, log);
    }
    glDeleteShader(v); glDeleteShader(f);
    GLuint b = glGetUniformBlockIndex(id, "Frame");
    if (b != GL_INVALID_INDEX) glUniformBlockBinding(id, b, 0);
    use();
    // fixed texture units for the whole renderer
    const std::pair<const char*, int> units[] = {{"uNoise", 0}, {"uShadow", 1}, {"uBloodMap", 2}, {"uCol", 3}, {"uNid", 4}, {"uDepth", 5}, {"uAo", 6}, {"uSrc", 3}, {"uPaperTex", 7}};
    for (auto& [n, u] : units) { GLint l = glGetUniformLocation(id, n); if (l >= 0) glUniform1i(l, u); }
}
GLint Program::operator[](const char* n) {
    auto it = loc.find(n);
    return it != loc.end() ? it->second : loc[n] = glGetUniformLocation(id, n);
}

GLuint makeDepthTexture(int w, int h, bool compare) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    GLint f = compare ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (compare) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL); }
    return t;
}
void Target::make(int W, int H, std::initializer_list<GLenum> colors, bool withDepth, bool linear) {
    if (w == W && h == H) return;
    destroy();
    w = W; h = H; n = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    GLenum bufs[2];
    for (GLenum c : colors) {
        glGenTextures(1, &tex[n]);
        glBindTexture(GL_TEXTURE_2D, tex[n]);
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)c, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        GLint f = linear ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + n, GL_TEXTURE_2D, tex[n], 0);
        bufs[n] = GL_COLOR_ATTACHMENT0 + n;
        n++;
    }
    if (withDepth) { depth = makeDepthTexture(w, h, false); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0); }
    glDrawBuffers(n, bufs);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) TraceLog(LOG_WARNING, "RENDER: incomplete framebuffer %dx%d", w, h);
}
void Target::destroy() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    for (auto& t : tex) if (t) glDeleteTextures(1, &t), t = 0;
    if (depth) glDeleteTextures(1, &depth);
    fbo = depth = 0; w = h = n = 0;
}

namespace {
struct GVtx { Vector3 p; int8_t n[4]; uint8_t tag[4]; };
int capOf(size_t n) { int c = 256; while ((size_t)c < n) c *= 2; return c; }
}
GpuMesh MeshPool::upload(const CpuMesh& m) {
    static std::vector<GVtx> tmp;
    GpuMesh g;
    int vc = capOf(m.v.size()), ic = capOf(m.i.size());
    auto& f = free[{vc, ic}];
    if (!f.empty()) { g = f.back(); f.pop_back(); }
    tmp.resize(m.v.size());
    g.lo = {1e9f, 1e9f, 1e9f}; g.hi = {-1e9f, -1e9f, -1e9f};
    for (size_t k = 0; k < m.v.size(); k++) {
        const Vtx& v = m.v[k];
        auto q = [](float x) { return (int8_t)lroundf(std::clamp(x, -1.f, 1.f) * 127); };
        tmp[k] = {v.p, {q(v.n.x), q(v.n.y), q(v.n.z), 0}, {v.surf, v.shade, 0, 0}};
        g.lo = Vector3Min(g.lo, v.p); g.hi = Vector3Max(g.hi, v.p);
    }
    bool fresh = !g.vao;
    if (fresh) { glGenVertexArrays(1, &g.vao); glGenBuffers(1, &g.vbo); glGenBuffers(1, &g.ibo); g.vcap = vc; g.icap = ic; }
    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, vc * sizeof(GVtx), nullptr, GL_DYNAMIC_DRAW);      // orphan: never wait for the GPU
    glBufferSubData(GL_ARRAY_BUFFER, 0, tmp.size() * sizeof(GVtx), tmp.data());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ic * sizeof(uint32_t), nullptr, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, m.i.size() * sizeof(uint32_t), m.i.data());
    if (fresh) {
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GVtx), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, sizeof(GVtx), (void*)offsetof(GVtx, n));
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(GVtx), (void*)offsetof(GVtx, tag));
    }
    glBindVertexArray(0);
    g.count = (int)m.i.size();
    return g;
}
void MeshPool::release(GpuMesh& g) {
    if (!g.vao) return;
    auto& f = free[{g.vcap, g.icap}];
    if (f.size() < 64 && g.vcap <= 65536) f.push_back(g);
    else { glDeleteVertexArrays(1, &g.vao); glDeleteBuffers(1, &g.vbo); glDeleteBuffers(1, &g.ibo); }
    g = {};
}
void MeshPool::destroy() {
    for (auto& [k, f] : free) for (auto& g : f) { glDeleteVertexArrays(1, &g.vao); glDeleteBuffers(1, &g.vbo); glDeleteBuffers(1, &g.ibo); }
    free.clear();
}
void Stream::upload(const void* d, size_t bytes) {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    if (bytes > cap) cap = std::max(bytes, cap * 2);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)cap, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, d);
}
void bindTex(int unit, GLenum target, GLuint id) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(target, id); }
