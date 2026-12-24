#include "sim/ai.h"
struct AiState { Rng rng{1}; };
void AiDeleter::operator()(AiState* a) const { delete a; }
AiPtr makeAi(uint32_t seed) { return AiPtr(new AiState{Rng(seed)}); }
// SKELETON: walk at the nearest player and wave the weapon around.
void aiStep(AiState&, SimWorld& w, float) {
    for (auto& a : w.st.actors) {
        if (a.player >= 0 || !a.alive) continue;
        const Actor* t = nullptr;
        for (auto& b : w.st.actors) if (b.alive && b.team != a.team && (!t || length(b.pos - a.pos) < length(t->pos - a.pos))) t = &b;
        Intent in; in.yaw = a.yaw;
        if (t) {
            Vector3 d = t->pos - a.pos;
            in.yaw = atan2f(d.x, d.z);
            in.move.y = length(d) > 1.5f ? .6f : 0;
            in.blade = {sinf((float)w.st.time * 4 + a.id) * .9f, .2f * cosf((float)w.st.time * 3)};
        }
        w.setIntent(a.id, in);
    }
}
