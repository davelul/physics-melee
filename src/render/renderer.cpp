// SKELETON renderer: proves the data path. The graphics agent replaces it.
#include "render/renderer.h"
#include "rlgl.h"
#include "shaders.gen.h"
#include "world/arena.h"
#include <map>
struct GpuMesh { Mesh m{}; uint32_t rev = 0; bool used = false; };
struct Renderer::Impl {
    Shader sh; Material mat; std::map<uint64_t, GpuMesh> cache; std::shared_ptr<const ArenaDef> arena;
    Mesh upload(const CpuMesh& c) {
        Mesh m{}; m.vertexCount = (int)c.i.size(); m.triangleCount = m.vertexCount / 3;
        m.vertices = (float*)MemAlloc(m.vertexCount * 12); m.normals = (float*)MemAlloc(m.vertexCount * 12); m.texcoords = (float*)MemAlloc(m.vertexCount * 8);
        for (int k = 0; k < m.vertexCount; k++) {
            const Vtx& v = c.v[c.i[k]];
            ((Vector3*)m.vertices)[k] = v.p; ((Vector3*)m.normals)[k] = v.n; m.texcoords[k * 2] = v.surf; m.texcoords[k * 2 + 1] = v.shade / 255.f;
        }
        UploadMesh(&m, false); return m;
    }
    void draw(uint64_t key, uint32_t rev, const CpuMesh& c, const Xform& x) {
        auto& g = cache[key];
        if (!g.m.vaoId || g.rev != rev) { if (g.m.vaoId) UnloadMesh(g.m); g.m = upload(c); g.rev = rev; }
        g.used = true;
        Matrix r = QuaternionToMatrix(x.rot); r.m12 = x.pos.x; r.m13 = x.pos.y; r.m14 = x.pos.z;
        DrawMesh(g.m, mat, r);
    }
};
Renderer::Renderer() : im(new Impl) { im->sh = LoadShaderFromMemory(rs_shaders::world_vs_glsl, rs_shaders::world_fs_glsl); im->mat = LoadMaterialDefault(); im->mat.shader = im->sh; }
Renderer::~Renderer() = default;
void Renderer::loadArena(uint16_t id, uint32_t seed) { im->arena = buildArena(id, seed); im->cache.erase(1); }
void Renderer::clearDecals() {}
void Renderer::draw(const FrameInput& in, const std::vector<ViewCam>& views) {
    ClearBackground({237, 224, 194, 255});
    SetShaderValue(im->sh, GetShaderLocation(im->sh, "lightDir"), &im->arena->lightDir, SHADER_UNIFORM_VEC3);
    for (auto& v : views) {
        rlViewport((int)v.viewport.x, GetRenderHeight() - (int)(v.viewport.y + v.viewport.height), (int)v.viewport.width, (int)v.viewport.height);
        rlDrawRenderBatchActive();
        rlSetMatrixProjection(MatrixPerspective(v.cam.fovy * DEG2RAD, v.viewport.width / v.viewport.height, .05, 200));
        rlSetMatrixModelview(MatrixLookAt(v.cam.position, v.cam.target, v.cam.up));
        rlEnableDepthTest();
        auto mix = [&](const Xform& a, const Xform& b) { return Xform{lerp(a.pos, b.pos, in.alpha), QuaternionSlerp(a.rot, b.rot, in.alpha)}; };
        im->draw(1, 1, *im->arena->visual, {});
        for (auto& p : in.st->pieces) {
            if (p.flesh) im->draw((uint64_t)p.id << 8 | 2, p.meshRev, *p.flesh, mix(p.prevX, p.x));
            if (p.armorMesh) im->draw((uint64_t)p.id << 8 | 3, p.meshRev, *p.armorMesh, mix(p.prevX, p.x));
        }
        for (auto& w : in.st->weapons) {
            static std::map<uint16_t, CpuMesh> wm;
            if (!wm.count(w.def)) wm[w.def] = buildWeaponMesh(w.def);
            im->draw((uint64_t)w.def << 40 | 4, 1, wm[w.def], mix(w.prevX, w.x));
        }
    }
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    rlSetMatrixProjection(MatrixOrtho(0, GetScreenWidth(), GetScreenHeight(), 0, 0, 1));
    rlSetMatrixModelview(MatrixIdentity());
}
