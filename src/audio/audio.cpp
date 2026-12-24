#include "audio/audio.h"
struct Audio::Impl {};
Audio::Audio() : im(new Impl) {} Audio::~Audio() = default;
void Audio::update(const GameState&, const std::vector<Vector3>&, float) {} void Audio::ui(int) {} void Audio::setMusic(int) {}
