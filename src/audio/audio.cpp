#include "audio/audio.h"
#include <chrono>
#include <cstdlib>
#include <thread>
#include "audio/soundscape.h"

struct Audio::Impl {
    snd::Mixer mixer; Soundscape scape; AudioStream stream{}; std::vector<std::thread> workers;
    explicit Impl(uint32_t seed) : mixer(seed), scape(mixer, seed) {}
};

static std::atomic<snd::Mixer*> gMixer{nullptr};           // raylib's callback carries no user data
static void feed(void* out, unsigned int frames) {
    if (snd::Mixer* m = gMixer.load(std::memory_order_acquire)) m->render((float*)out, (int)frames);
    else std::fill((float*)out, (float*)out + frames * 2, 0.f);
}

Audio::Audio() {
    if (std::getenv("RS_NO_AUDIO")) return;
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return;                     // im stays null: every call becomes a no-op
    im.reset(new Impl((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count()));
    // The samples are rendered behind the title screen; sounds that are not ready yet are simply not heard.
    int n = std::clamp((int)std::thread::hardware_concurrency() - 1, 1, 3);
    for (int k = 0; k < n; k++) im->workers.emplace_back([b = &im->mixer.bank] { b->work(); });
    gMixer.store(&im->mixer, std::memory_order_release);
    im->stream = LoadAudioStream(snd::SR, 32, 2);
    SetAudioStreamCallback(im->stream, feed);
    PlayAudioStream(im->stream);
}
Audio::~Audio() {
    if (!im) return;
    im->mixer.bank.cancel = true;
    gMixer.store(nullptr);
    UnloadAudioStream(im->stream);                         // takes raylib's mixer lock: no callback runs after this
    CloseAudioDevice();
    for (auto& t : im->workers) t.join();
}
static void levels(Audio& a) { auto& m = a.im->mixer; m.master = std::clamp(a.master, 0.f, 1.f); m.musicVol = std::clamp(a.music, 0.f, 1.5f); m.sfxVol = std::clamp(a.sfx, 0.f, 1.5f); }
void Audio::update(const GameState& st, const std::vector<Vector3>& ears, float dt) { update(st, ears, {}, dt); }
void Audio::update(const GameState& st, const std::vector<Vector3>& ears, const std::vector<Vector3>& forwards, float dt) {
    if (!im) return;
    levels(*this); im->scape.step(st, ears, forwards, dt);
}
void Audio::ui(int kind) { if (im) { levels(*this); im->scape.ui(kind); } }
void Audio::setMusic(int mood) { if (im) { levels(*this); im->scape.setMusic(mood); } }
