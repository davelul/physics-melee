#pragma once
// Small constants shared by server, client and LAN discovery.
#include <chrono>
#include <cstdint>
constexpr uint32_t NET_MAGIC = 0x52445331;            // "1SDR"
constexpr uint32_t LAN_ASK = 0x3F4C5352, LAN_ANSWER = 0x214C5352;
constexpr size_t LAN_PACKET = 72;                     // question and answer are equally long: useless for amplification
constexpr double INPUT_PERIOD = 1 / 60.0;
constexpr int INPUT_REPEAT = 3;
inline double netNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
