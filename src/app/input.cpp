#include "app/input.h"
Intent LocalPlayer::gather(const Settings& s, bool active, float dt) {
    Intent in;
    Vector2 d{};
    if (active && gamepad < 0) {
        d = GetMouseDelta() * (0.0032f * s.mouseSens);
        in.move = {(float)IsKeyDown(KEY_D) - IsKeyDown(KEY_A), (float)IsKeyDown(KEY_W) - IsKeyDown(KEY_S)};
        auto b = [&](bool on, Button k) { if (on) in.buttons |= k; };
        b(IsMouseButtonDown(0), B_ATTACK); b(IsMouseButtonDown(1), B_BLOCK); b(IsMouseButtonDown(2) || IsKeyDown(KEY_F), B_THRUST);
        b(IsKeyDown(KEY_SPACE), B_JUMP); b(IsKeyDown(KEY_LEFT_CONTROL), B_DODGE); b(IsKeyDown(KEY_LEFT_SHIFT), B_SPRINT);
        b(IsKeyDown(KEY_E), B_INTERACT); b(IsKeyDown(KEY_Q), B_KICK); b(IsKeyDown(KEY_G), B_DROP);
        b(IsKeyDown(KEY_ONE), B_SLOT1); b(IsKeyDown(KEY_TWO), B_SLOT2); b(IsKeyDown(KEY_THREE), B_SLOT3);
    } else if (active && IsGamepadAvailable(gamepad)) {
        auto ax = [&](int a) { float v = GetGamepadAxisMovement(gamepad, a); return fabsf(v) < .15f ? 0.f : v; };
        in.move = {ax(GAMEPAD_AXIS_LEFT_X), -ax(GAMEPAD_AXIS_LEFT_Y)};
        Vector2 st{ax(GAMEPAD_AXIS_RIGHT_X), ax(GAMEPAD_AXIS_RIGHT_Y)};
        bool look = IsGamepadButtonDown(gamepad, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        if (look) d = st * (2.6f * dt);
        else { blade = Vector2Lerp(blade, {st.x, -st.y}, 1 - expf(-14 * dt)); yaw -= st.x * 1.4f * dt; }
        auto b = [&](int k, Button o) { if (IsGamepadButtonDown(gamepad, k)) in.buttons |= o; };
        b(GAMEPAD_BUTTON_RIGHT_TRIGGER_1, B_ATTACK); b(GAMEPAD_BUTTON_LEFT_TRIGGER_2, B_BLOCK); b(GAMEPAD_BUTTON_RIGHT_TRIGGER_2, B_THRUST);
        b(GAMEPAD_BUTTON_RIGHT_FACE_DOWN, B_JUMP); b(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT, B_DODGE); b(GAMEPAD_BUTTON_LEFT_THUMB, B_SPRINT);
        b(GAMEPAD_BUTTON_RIGHT_FACE_LEFT, B_INTERACT); b(GAMEPAD_BUTTON_RIGHT_FACE_UP, B_KICK);
        b(GAMEPAD_BUTTON_LEFT_FACE_LEFT, B_SLOT1); b(GAMEPAD_BUTTON_LEFT_FACE_UP, B_SLOT2); b(GAMEPAD_BUTTON_LEFT_FACE_RIGHT, B_SLOT3);
    }
    if (s.invertY) d.y = -d.y;
    // The blade takes the motion; once it reaches the rim (or a small share always) the camera follows.
    if (gamepad < 0) {
        Vector2 nb = blade + Vector2{d.x, -d.y} * (1.5f * s.bladeSens);
        float l = Vector2Length(nb);
        Vector2 over{};
        if (l > 1) { over = nb * ((l - 1) / l); nb = nb / l; }
        blade = nb;
        yaw -= d.x * .30f + over.x * .55f;
        pitch += -d.y * .22f + over.y * .35f;
    } else { yaw -= d.x; pitch -= d.y; }
    yaw = wrapAngle(yaw); pitch = std::clamp(pitch, -1.0f, .8f);
    if (Vector2Length(in.move) > 1) in.move = Vector2Normalize(in.move);
    in.yaw = yaw; in.pitch = pitch; in.blade = blade;
    return in;
}
Camera3D LocalPlayer::camera(const GameState& st, float, float dt) {
    const Actor* a = st.actor(st.run.players[slot].actor);
    static Vector3 last{0, 0, -6};
    Vector3 foot = a ? a->pos : last; last = foot;
    Vector3 f = yawForward(yaw), look = normalize(f * cosf(pitch) + Vector3{0, sinf(pitch), 0});
    Vector3 pivot = foot + Vector3{0, 1.62f, 0} + yawRight(yaw) * .45f;
    Vector3 want = pivot - look * 2.3f + Vector3{0, .25f, 0};
    want.y = std::max(want.y, .25f);
    camPos = length(camPos - want) > 6 ? want : lerp(camPos, want, 1 - expf(-18 * dt));
    return {camPos, pivot + look * 4, {0, 1, 0}, 68, CAMERA_PERSPECTIVE};
}
