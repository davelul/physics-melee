#include "render/impl.h"
#include <cstring>
#include "rlgl.h"
#include "shaders.gen.h"

const Palette& palette(int i) {
    static const Palette P[] = {
        {"Pergament", {.935f, .875f, .745f}, {.095f, .065f, .050f}, {.80f, .70f, .55f}, .85f, {.905f, .835f, .695f}, 34, {.70f, .025f, .025f}, false, 0},
        {"Kaldnål", {.865f, .890f, .895f}, {.055f, .075f, .125f}, {.66f, .74f, .81f}, .85f, {.80f, .84f, .86f}, 30, {.70f, .02f, .035f}, false, .6f},
        {"Glohaug", {.050f, .026f, .030f}, {.97f, .82f, .64f}, {.30f, .055f, .035f}, .55f, {.115f, .030f, .028f}, 32, {.93f, .045f, .03f}, true, 1},
        {"Beinhvit", {.965f, .955f, .925f}, {.045f, .042f, .045f}, {.80f, .785f, .755f}, .80f, {.93f, .92f, .89f}, 38, {.74f, .015f, .02f}, false, -.8f},
        {"Pestgrønn", {.845f, .870f, .690f}, {.060f, .090f, .055f}, {.70f, .77f, .50f}, .90f, {.77f, .81f, .60f}, 26, {.66f, .03f, .03f}, false, 1.2f},
    };
    const int n = (int)(sizeof P / sizeof P[0]);
    return P[((i % n) + n) % n];
}
float hashId(uint32_t id) { uint32_t h = id * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (h & 0xFFFFFF) / 16777216.f; }
static void put(float* d, const Matrix& m) { auto f = MatrixToFloatV(m); std::memcpy(d, f.v, sizeof f.v); }

// ------------------------------------------------------------------------------- setup
Renderer::Renderer() : im(new Impl(*this)) { im->init(); }
Renderer::~Renderer() = default;   // GL objects die with the context, which may already be gone

void Renderer::Impl::setupQuad(Stream& s, std::initializer_list<int> comps) {
    glGenVertexArrays(1, &s.vao); glGenBuffers(1, &s.vbo);
    glBindVertexArray(s.vao);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
    int stride = 0, k = 1, o = 0;
    for (int c : comps) stride += c * 4;
    for (int c : comps) {
        glEnableVertexAttribArray(k); glVertexAttribPointer(k, c, GL_FLOAT, GL_FALSE, stride, (void*)(intptr_t)o); glVertexAttribDivisor(k, 1);
        o += c * 4; k++;
    }
    glBindVertexArray(0);
}
void Renderer::Impl::init() {
    pal = palette(0);
    glGenVertexArrays(1, &emptyVao);
    glGenBuffers(1, &ubo);
    glGenBuffers(1, &quadVbo);
    const float q[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
    setupQuad(sprites, {4, 4, 4});
    setupQuad(drops, {4, 4, 4});
    setupQuad(floorSt, {4, 4, 4, 4});
    setupQuad(wallSt, {4, 4, 4, 4});
    glGenVertexArrays(1, &trails.vao); glGenBuffers(1, &trails.vbo);
    glBindVertexArray(trails.vao); glBindBuffer(GL_ARRAY_BUFFER, trails.vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TrailVtx), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(TrailVtx), (void*)offsetof(TrailVtx, uv));
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(TrailVtx), (void*)offsetof(TrailVtx, seed));
    glBindVertexArray(0);

    std::vector<uint8_t> n(32 * 32 * 32 * 4);
    Rng g(4711);
    for (auto& b : n) b = (uint8_t)(g.next() & 255);
    glGenTextures(1, &noise);
    glBindTexture(GL_TEXTURE_3D, noise);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 32, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, n.data());
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_REPEAT);

    // bake the paper
    GLint oldFbo; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    pPaper.build("paper", "", {rs_shaders::screen_vs_glsl}, {rs_shaders::paper_fs_glsl});
    GLuint f; glGenFramebuffers(1, &f);
    glGenTextures(1, &paperTex);
    glBindTexture(GL_TEXTURE_2D, paperTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1024, 1024, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, paperTex, 0);
    glViewport(0, 0, 1024, 1024);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo); putFrame();
    pPaper.use(); fullscreen();
    glDeleteFramebuffers(1, &f);
    pPaper.destroy();
    glEnable(GL_BLEND); glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, oldFbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glUseProgram(0); glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0);
}
void Renderer::Impl::buildPrograms() {
    using namespace rs_shaders;
    int q = std::clamp(r.settings.quality, 0, 2);
    if (q == builtQuality) return;
    builtQuality = q;
    std::string d = q == 0 ? "#define FAST\n" : "";
    pFinal.build("final", d, {screen_vs_glsl}, {final_fs_glsl});        // first: the menu needs nothing else
    pStatic.build("static", d, {world_vs_glsl}, {world_fs_glsl});
    pDyn.build("dyn", d + "#define DYN\n", {world_vs_glsl}, {anatomy_glsl, world_fs_glsl});
    pShadow.build("shadow", d, {shadow_vs_glsl}, {shadow_fs_glsl});
    pAo.build("ao", d, {screen_vs_glsl}, {ao_fs_glsl});
    pCompose.build("compose", d, {screen_vs_glsl}, {compose_fs_glsl});
    pFloor.build("floor", d + "#define FLOOR\n", {splat_vs_glsl}, {splat_fs_glsl});
    pWall.build("wall", d, {splat_vs_glsl}, {splat_fs_glsl});
    pDrop.build("drop", d, {drop_vs_glsl}, {drop_fs_glsl});
    pTrail.build("trail", d, {trail_vs_glsl}, {trail_fs_glsl});
    pSprite.build("sprite", d, {sprite_vs_glsl}, {sprite_fs_glsl});
    pDecay.build("decay", d, {screen_vs_glsl}, {decay_fs_glsl});
    loadShadow(q == 0 ? 1024 : 2048);
}
void Renderer::Impl::loadShadow(int size) {
    if (size == shadowSize) return;
    shadowSize = size;
    for (int k = 0; k < 2; k++) {
        if (shadowTex[k]) glDeleteTextures(1, &shadowTex[k]);
        if (!shadowFbo[k]) glGenFramebuffers(1, &shadowFbo[k]);
        shadowTex[k] = makeDepthTexture(size, size, true);
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[k]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex[k], 0);
        const GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    }
    shadowCentre = {1e9f, 0, 0};
}

float Renderer::progress() {
    auto& I = *im;
    GLint fbo; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    I.buildPrograms();
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glUseProgram(0);
    int done = 0, all = 0;
    bool worked = false;                              // one at a time: the last part of the work happens here and now
    for (Program* p : {&I.pStatic, &I.pDyn, &I.pShadow, &I.pAo, &I.pCompose, &I.pFinal, &I.pFloor, &I.pWall, &I.pDrop, &I.pTrail, &I.pSprite, &I.pDecay}) {
        if (!worked && !p->settled() && p->done()) p->settle(), worked = true;
        all++; done += p->settled();
    }
    glUseProgram(0);
    return (float)done / all;
}
void Renderer::loadArena(uint16_t id, uint32_t seed) {
    auto& I = *im;
    GLint fbo; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    rlDrawRenderBatchActive();
    I.buildPrograms();
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glUseProgram(0);
    I.arena = buildArena(id, seed);
    I.pal = palette(I.arena->paper);
    I.pool.release(I.arenaMesh);
    I.arenaMesh = I.pool.upload(*I.arena->visual);
    I.shadowCentre = {1e9f, 0, 0};
    I.mapHalf = I.arena->radius + 2;
    I.trail.clear(); I.flashes.clear(); I.woundAge.clear();
    clearDecals();
}
void Renderer::clearDecals() {
    auto& I = *im;
    GLint old; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &old);
    GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
    int s = settings.quality >= 2 ? 4096 : settings.quality == 1 ? 2048 : 1024;
    I.bloodMap.make(s, s, {GL_RGBA8}, false, true);
    I.bloodMap.bind();
    glClearColor(.2f, .03f, .03f, 0); glClear(GL_COLOR_BUFFER_BIT);
    I.wall.clear(); I.wallNext = 0; I.wallDirty = true;
    glBindFramebuffer(GL_FRAMEBUFFER, old);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// ------------------------------------------------------------------------------- mesh caches
const GpuMesh* Renderer::Impl::bodyMesh(const std::shared_ptr<const CpuMesh>& m) {
    auto& e = bodyMeshes[m.get()];
    if (!e.keep) { e.keep = m; e.g = pool.upload(*m); }     // holding the pointer means the address cannot be reused
    e.used = frame;
    return &e.g;
}
void Renderer::Impl::evict() {
    if (frame % 16) return;
    for (auto it = bodyMeshes.begin(); it != bodyMeshes.end();)
        if (frame - it->second.used > 240) { pool.release(it->second.g); it = bodyMeshes.erase(it); } else ++it;
    for (auto it = extraMeshes.begin(); it != extraMeshes.end();)
        if (frame - it->second.used > 120) { pool.release(it->second.g); it = extraMeshes.erase(it); } else ++it;
    std::erase_if(woundAge, [&](auto& e) { return frame - e.second.seen > 60; });
}

// ------------------------------------------------------------------------------- passes
void Renderer::Impl::paletteToFrame() {
    fb.paper = v4(pal.paper, pal.night ? 1.f : 0.f);
    fb.ink = v4(pal.ink, pal.fogDist);
    fb.tone = v4(pal.tone, pal.toneAmount);
    fb.fog = v4(pal.fog, pal.sky);
    fb.blood = v4(r.settings.gore ? pal.blood : pal.ink * .9f + pal.paper * .1f, (float)builtQuality);
}
void Renderer::Impl::stampBlood(const FrameInput& in) {
    static std::vector<SplatInst> fl;
    fl.clear();
    if (in.newDecals && r.settings.gore) for (auto& d : *in.newDecals) {
        Rng h(d.seed);
        SplatInst s{d.pos, d.size, v4(d.normal, h.f()), v4(d.dir, saturate(length(d.dir))), {d.color.r / 255.f, d.color.g / 255.f, d.color.b / 255.f, d.color.a / 255.f}};
        if (d.normal.y > .6f) { s.nrm = {0, 1, 0, s.nrm.w}; fl.push_back(s); continue; }
        const size_t cap = 512;
        if (wall.size() < cap) wall.push_back(s); else wall[wallNext++ % cap] = s;
        wallDirty = true;
    }
    if (wallDirty && !wall.empty()) wallSt.upload(wall.data(), wall.size() * sizeof(SplatInst));
    wallDirty = false;
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glDisable(GL_CULL_FACE);
    bloodMap.bind();
    // one sixteenth of the floor dries each frame
    int tile = bloodMap.w / 4;
    if (frame % 2 == 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor((decayTile % 4) * tile, (decayTile / 4) * tile, tile, tile);
        decayTile = (decayTile + 1) % 16;
        glColorMask(1, 1, 1, 0); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        pDecay.use(); fullscreen();
        glColorMask(1, 1, 1, 1);
        glDisable(GL_SCISSOR_TEST);
    }
    if (!fl.empty()) {
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        floorSt.upload(fl.data(), fl.size() * sizeof(SplatInst));
        pFloor.use(); glUniform2f(pFloor["uMapHalf"], mapHalf, mapHalf);
        glBindVertexArray(floorSt.vao);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)fl.size());
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
void Renderer::Impl::shadowPass(const FrameInput&) {
    Vector3 L = Vector3Negate(normalize(arena->lightDir, {0, -1, 0}));
    float R = arena->radius + 2.5f, E = std::min(R, 19.f);
    Vector3 c{0, 0, 0}, f{fb.focus.x, 0, fb.focus.z};
    if (R > E) c = {roundf(f.x / 4) * 4, 0, roundf(f.z / 4) * 4};      // big arena: the map follows the fight in steps
    Vector3 up = fabsf(L.y) > .95f ? Vector3{0, 0, 1} : Vector3{0, 1, 0};
    Matrix v = MatrixLookAt(c + L * 45, c, up), p = MatrixOrtho(-E, E, -E, E, 1, 90);
    put(fb.shadowMat, MatrixMultiply(v, p));
    putFrame();
    glViewport(0, 0, shadowSize, shadowSize);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LEQUAL); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.5f, 2);
    pShadow.use();
    auto model = [&](const Matrix& m) { glUniformMatrix4fv(pShadow["uModel"], 1, GL_FALSE, MatrixToFloatV(m).v); };
    if (length(c - shadowCentre) > .01f) {
        shadowCentre = c;
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[0]);
        glClear(GL_DEPTH_BUFFER_BIT);
        model(MatrixIdentity()); drawMesh(arenaMesh);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, shadowFbo[0]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, shadowFbo[1]);
    glBlitFramebuffer(0, 0, shadowSize, shadowSize, 0, 0, shadowSize, shadowSize, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo[1]);
    if (r.settings.shadows) for (auto& d : items) if (d.castShadow) { model(d.m); drawMesh(*d.mesh); }
    glDisable(GL_POLYGON_OFFSET_FILL);
}
void Renderer::Impl::setItemUniforms(Program& p, const DrawItem& d, float fade) {
    glUniformMatrix4fv(p["uModel"], 1, GL_FALSE, MatrixToFloatV(d.m).v);
    glUniform4f(p["uObj"], d.objId, d.lineId, fade, r.settings.gore ? d.bloody : 0);
    glUniform4fv(p["uBind"], 1, &d.bind.x);
    glUniform4fv(p["uScale"], 1, &d.scale.x);
    glUniform4f(p["uMisc"], d.seed, d.clipY, d.bend, (float)d.flags);
    glUniform4fv(p["uTint"], 1, &d.tint.x);
    if (d.bind.w >= 0) { glUniform4fv(p["anat_u"], 3, &d.anat.u[0].x); glUniform2f(p["uFace"], d.mood, d.shut); }
    int nw = 0, nc = 0;
    if (d.piece && r.settings.gore) {
        V4 w[MAX_WOUNDS * 4], c[6];
        auto& ages = woundAge[d.piece->id];
        for (auto& o : d.piece->wounds) {
            if (nw >= MAX_WOUNDS) break;
            float born = now;
            for (auto& a : ages.w) if (Vector3DistanceSqr(a.tip, o.tip) < 1e-8f) born = a.born;
            V4* q = w + nw * 4;
            q[0] = v4(o.tip, (float)o.kind); q[1] = v4(o.dir, std::max(o.depth, .004f)); q[2] = v4(o.edge, std::max(o.halfLen, .004f));
            q[3] = {std::max(o.width, o.kind == Wound::GASH ? std::min(o.depth * .16f, .012f) : .004f), now - born, fmodf(fabsf(o.tip.x * 731 + o.tip.y * 417 + o.tip.z * 977), 17.f), 0};
            nw++;
        }
        size_t from = d.piece->cuts.size() > 6 ? d.piece->cuts.size() - 6 : 0;
        for (size_t k = from; k < d.piece->cuts.size(); k++) c[nc++] = v4(d.piece->cuts[k].n, d.piece->cuts[k].d);
        if (nw) glUniform4fv(p["uW"], nw * 4, &w[0].x);
        if (nc) glUniform4fv(p["uC"], nc, &c[0].x);
    }
    glUniform1i(p["uNW"], nw); glUniform1i(p["uNC"], nc);
}
void Renderer::Impl::viewPass(const FrameInput& in, const ViewCam& v, GLuint outFbo, float sx, float sy, int ow, int oh, int outH) {
    const auto& set = r.settings;
    float rs = std::clamp(set.renderScale, .4f, 2.f);
    int w = std::max(16, (int)lroundf(ow * rs)), h = std::max(16, (int)lroundf(oh * rs));
    gbuf.make(w, h, {GL_RGBA8, GL_RGBA8}, true, false);
    comp.make(w, h, {GL_RGBA8}, false, true);
    if (builtQuality > 0) ao.make((w + 1) / 2, (h + 1) / 2, {GL_RGBA8}, false, true);
    // overlays are depth tested against the scene, so the composite target borrows its depth
    glBindFramebuffer(GL_FRAMEBUFFER, comp.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

    const float nearZ = .05f, farZ = 200;
    float asp = (float)ow / oh, th = tanf(v.cam.fovy * DEG2RAD * .5f);
    Matrix view = MatrixLookAt(v.cam.position, v.cam.target, v.cam.up), proj = MatrixPerspective(v.cam.fovy * DEG2RAD, asp, nearZ, farZ);
    put(fb.view, view); put(fb.viewProj, MatrixMultiply(view, proj));
    Vector3 right{view.m0, view.m4, view.m8}, up{view.m1, view.m5, view.m9}, fwd{-view.m2, -view.m6, -view.m10};
    fb.cam = v4(v.cam.position, in.time);
    fb.sun = v4(Vector3Negate(normalize(arena->lightDir, {0, -1, 0})), set.shadows ? 1.f : .0f);
    fb.screen = {(float)w, (float)h, 2 * th / h, std::max(h / 1080.f, .62f)};
    fb.arena = {mapHalf, arena->radius, nearZ, farZ};
    fb.right = v4(right, th * asp); fb.up = v4(up, th); fb.fwd = v4(fwd);
    fb.focus.w = v.player >= 0 && v.player < MAX_PLAYERS ? saturate(in.hurt[v.player]) : 0;
    putFrame();

    bindTex(0, GL_TEXTURE_3D, noise); bindTex(1, GL_TEXTURE_2D, shadowTex[1]); bindTex(2, GL_TEXTURE_2D, bloodMap.tex[0]); bindTex(7, GL_TEXTURE_2D, paperTex);

    // ---- geometry
    gbuf.bind();
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LEQUAL); glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    float kx = sqrtf(1 + th * asp * th * asp), ky = sqrtf(1 + th * th);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    pDyn.use();
    for (auto& d : items) {
        Vector3 q = d.centre - v.cam.position; float z = dot(q, fwd);
        if (z < -d.radius || fabsf(dot(q, right)) > z * th * asp + d.radius * kx || fabsf(dot(q, up)) > z * th + d.radius * ky) continue;
        if (d.radius < z * fb.screen.z * .6f) continue;           // under a pixel
        float fade = 0;
        if (d.player >= 0 && d.player == v.player) {
            float dist = length(q) - d.radius * .35f;
            fade = std::min(d.maxFade, saturate((1.30f - dist) / .75f));
        }
        setItemUniforms(pDyn, d, fade);
        drawMesh(*d.mesh);
    }
    pStatic.use();
    drawMesh(arenaMesh);
    if (!wall.empty() && set.gore) {
        const GLenum colour[] = {GL_COLOR_ATTACHMENT0, GL_NONE}, both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, colour); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
        pWall.use(); glBindVertexArray(wallSt.vao);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)wall.size());
        glDrawBuffers(2, both);
    }
    glDisable(GL_CULL_FACE);

    // ---- occlusion, sky, outlines
    glDisable(GL_DEPTH_TEST);
    bindTex(3, GL_TEXTURE_2D, gbuf.tex[0]); bindTex(4, GL_TEXTURE_2D, gbuf.tex[1]); bindTex(5, GL_TEXTURE_2D, gbuf.depth);
    if (builtQuality > 0) {
        ao.bind(); pAo.use(); fullscreen();
        bindTex(6, GL_TEXTURE_2D, ao.tex[0]);
    }
    comp.bind(); pCompose.use(); fullscreen();

    // ---- drawn effects on top of the finished plate
    bindTex(5, GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gbuf.depth, 0);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!trailV.empty()) { pTrail.use(); glBindVertexArray(trails.vao); glDrawArrays(GL_TRIANGLES, 0, (GLsizei)trailV.size()); }
    if (!spr.empty()) { pSprite.use(); glBindVertexArray(sprites.vao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)spr.size()); }
    if (in.drops && !in.drops->empty() && set.gore) { pDrop.use(); glBindVertexArray(drops.vao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)in.drops->size()); }
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

    // ---- print
    glBindFramebuffer(GL_FRAMEBUFFER, outFbo);
    int ox = (int)lroundf(v.viewport.x * sx), oy = outH - (int)lroundf(v.viewport.y * sy) - oh;
    glViewport(ox, oy, ow, oh);
    fb.screen.w = std::max(oh / 1080.f, .62f);
    putFrame();
    bindTex(3, GL_TEXTURE_2D, comp.tex[0]);
    pFinal.use(); glUniform4f(pFinal["uView2"], (float)ow, (float)oh, (float)ox, (float)oy);
    fullscreen();
}

static void restoreRaylib(GLint fbo) {
    for (int u = 7; u >= 0; u--) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D, 0); if (!u) glBindTexture(GL_TEXTURE_3D, 0); }
    glUseProgram(0); glBindVertexArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_UNIFORM_BUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fbo);
    glViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDepthFunc(GL_LEQUAL); glDisable(GL_SCISSOR_TEST);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glBlendEquation(GL_FUNC_ADD);
    glColorMask(1, 1, 1, 1); glClearColor(0, 0, 0, 1);
}
void Renderer::draw(const FrameInput& in, const std::vector<ViewCam>& views) {
    auto& I = *im;
    if (!I.arena || !in.st || views.empty()) return;
    rlDrawRenderBatchActive();
    GLint outFbo; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &outFbo);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, I.ubo);
    I.buildPrograms();
    I.frame++; I.now += in.dt * in.st->timeScale;
    I.paletteToFrame();
    Vector3 f{}; int n = 0;
    for (auto& a : in.st->actors) if (a.player >= 0 && a.alive) { f += a.pos; n++; }
    if (n) I.fb.focus = v4(f / (float)n);
    bindTex(0, GL_TEXTURE_3D, I.noise);

    I.items.clear(); I.spr.clear(); I.linkMats.clear();
    I.gather(in);
    I.events(in);
    I.updateFlashes(in.dt * std::max(.35f, in.st->timeScale));
    I.updateTrails(in);
    I.putFrame();
    I.stampBlood(in);
    I.shadowPass(in);
    if (!I.spr.empty()) I.sprites.upload(I.spr.data(), I.spr.size() * sizeof(SpriteInst));
    if (!I.trailV.empty()) I.trails.upload(I.trailV.data(), I.trailV.size() * sizeof(TrailVtx));
    if (in.drops && !in.drops->empty()) {
        static std::vector<DropInst> di;
        di.clear();
        uint32_t k = 0;
        for (auto& d : *in.drops) di.push_back({d.pos, d.size, v4(d.vel, hashId(++k)), {d.color.r / 255.f, d.color.g / 255.f, d.color.b / 255.f, d.color.a / 255.f}});
        I.drops.upload(di.data(), di.size() * sizeof(DropInst));
    }
    // viewports tile the window; scale them if the framebuffer is denser than the coordinates given (HiDPI)
    float mx = 1, my = 1;
    for (auto& v : views) { mx = std::max(mx, v.viewport.x + v.viewport.width); my = std::max(my, v.viewport.y + v.viewport.height); }
    int W = GetRenderWidth(), H = GetRenderHeight();
    int ow = 16, oh = 16;      // one size for all views, or rounding would reallocate the targets between them
    for (auto& v : views) { ow = std::max(ow, (int)lroundf(v.viewport.width * W / mx)); oh = std::max(oh, (int)lroundf(v.viewport.height * H / my)); }
    for (auto& v : views) I.viewPass(in, v, (GLuint)outFbo, W / mx, H / my, ow, oh, H);
    I.evict();
    restoreRaylib(outFbo);
}
void Renderer::drawPaper(int paper, float time) {
    auto& I = *im;
    rlDrawRenderBatchActive();
    GLint outFbo; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &outFbo);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, I.ubo);
    I.buildPrograms();
    Palette keep = I.pal; I.pal = palette(paper);
    I.paletteToFrame();
    int W = GetRenderWidth(), H = GetRenderHeight();
    I.fb.cam.w = time; I.fb.focus.w = 0;
    I.fb.screen = {(float)W, (float)H, 1, std::max(H / 1080.f, .62f)};
    I.putFrame();
    I.comp.make(16, 16, {GL_RGBA8}, false, true);
    I.comp.bind();
    glClearColor(I.pal.paper.x, I.pal.paper.y, I.pal.paper.z, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)outFbo); glViewport(0, 0, W, H);
    bindTex(0, GL_TEXTURE_3D, I.noise); bindTex(3, GL_TEXTURE_2D, I.comp.tex[0]); bindTex(7, GL_TEXTURE_2D, I.paperTex);
    I.pFinal.use(); glUniform4f(I.pFinal["uView2"], (float)W, (float)H, 0, 0);
    I.fullscreen();
    I.pal = keep;
    restoreRaylib(outFbo);
}
