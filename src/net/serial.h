#pragma once
// Bounds-checked byte and bit streams. Writer and Reader have the same method names, so one
// `template <class S> void io(S&, T&)` per struct describes both directions.
// A Reader never throws or reads outside its buffer: it returns zeros and turns `ok` false.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// Keeps only well-formed, printable UTF-8 and always terminates.
inline void sanitizeText(char* s, size_t cap) {
    if (!cap) return;
    s[cap - 1] = 0;
    size_t r = 0, w = 0, n = strlen(s);
    while (r < n) {
        unsigned char c = (unsigned char)s[r];
        size_t len = c < 0x80 ? 1 : (c >= 0xC2 && c < 0xE0) ? 2 : (c >= 0xE0 && c < 0xF0) ? 3 : (c >= 0xF0 && c < 0xF5) ? 4 : 0;
        bool good = len && r + len <= n && !(len == 1 && (c < 32 || c == 127));
        for (size_t k = 1; good && k < len; k++) good = ((unsigned char)s[r + k] & 0xC0) == 0x80;
        if (!good) { r++; continue; }
        for (size_t k = 0; k < len; k++) s[w++] = s[r++];
    }
    s[w] = 0;
}

class ByteWriter {
public:
    static constexpr bool reading = false;
    std::vector<uint8_t>& out;
    bool ok = true;
    explicit ByteWriter(std::vector<uint8_t>& o) : out(o) {}
    void raw(const void* p, size_t n) { auto* b = (const uint8_t*)p; out.insert(out.end(), b, b + n); }
    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v) { u8((uint8_t)v); u8((uint8_t)(v >> 8)); }
    void u32(uint32_t v) { u16((uint16_t)v); u16((uint16_t)(v >> 16)); }
    void i16(int16_t v) { u16((uint16_t)v); }
    void i32(int32_t v) { u32((uint32_t)v); }
    void f32(float v) { uint32_t b; memcpy(&b, &v, 4); u32(b); }
    void f64(double v) { uint64_t b; memcpy(&b, &v, 8); u32((uint32_t)b); u32((uint32_t)(b >> 32)); }
    void var(uint32_t v) { while (v >= 128) { u8((uint8_t)(v | 128)); v >>= 7; } u8((uint8_t)v); }
    void flag(bool v) { u8(v ? 1 : 0); }
    template <class E> void num8(E v, int) { u8((uint8_t)v); }                       // enum or small id below a limit
    void def16(uint16_t v, size_t) { u16(v); }                                       // table id below a limit
    void clamped(float v, float, float) { f32(v); }
    void q8(float v, float lo, float hi) { u8((uint8_t)std::lround((std::fmin(std::fmax(v, lo), hi) - lo) / (hi - lo) * 255)); }
    template <size_t N> void str(const char (&s)[N]) {
        size_t n = 0; while (n < N - 1 && s[n]) n++;
        u8((uint8_t)n); raw(s, n);
    }
};

class ByteReader {
public:
    static constexpr bool reading = true;
    const uint8_t* p; const uint8_t* e;
    bool ok = true;
    ByteReader(const uint8_t* d, size_t n) : p(d), e(d + n) {}
    size_t left() const { return (size_t)(e - p); }
    bool fail() { ok = false; p = e; return false; }
    void u8(uint8_t& v) { if (p < e) v = *p++; else { v = 0; fail(); } }
    void u16(uint16_t& v) { uint8_t a, b; u8(a); u8(b); v = (uint16_t)(a | b << 8); }
    void u32(uint32_t& v) { uint16_t a, b; u16(a); u16(b); v = a | (uint32_t)b << 16; }
    void i16(int16_t& v) { uint16_t u; u16(u); v = (int16_t)u; }
    void i32(int32_t& v) { uint32_t u; u32(u); v = (int32_t)u; }
    void f32(float& v) { uint32_t b; u32(b); memcpy(&v, &b, 4); if (!std::isfinite(v)) { v = 0; fail(); } }
    void f64(double& v) { uint32_t a, b; u32(a); u32(b); uint64_t u = a | (uint64_t)b << 32; memcpy(&v, &u, 8); if (!std::isfinite(v)) { v = 0; fail(); } }
    void var(uint32_t& v) {
        v = 0;
        for (int s = 0; s < 35; s += 7) { uint8_t b; u8(b); v |= (uint32_t)(b & 127) << s; if (!(b & 128)) return; }
        fail();
    }
    void flag(bool& v) { uint8_t b; u8(b); v = b != 0; }
    template <class E> void num8(E& v, int count) { uint8_t b; u8(b); if (b >= count) { b = 0; fail(); } v = (E)b; }
    void def16(uint16_t& v, size_t count) { u16(v); if (v >= count) { v = 0; fail(); } }
    void clamped(float& v, float lo, float hi) { f32(v); v = std::fmin(std::fmax(v, lo), hi); }
    void q8(float& v, float lo, float hi) { uint8_t b; u8(b); v = lo + (hi - lo) * b / 255.0f; }
    template <size_t N> void str(char (&s)[N]) {
        uint8_t n; u8(n);
        if (n > N - 1 || n > left()) { s[0] = 0; fail(); return; }
        memset(s, 0, N); memcpy(s, p, n); p += n;
        sanitizeText(s, N);
    }
};

class BitWriter {
public:
    static constexpr bool reading = false;
    std::vector<uint8_t>& out;
    uint64_t acc = 0; int fill = 0;
    explicit BitWriter(std::vector<uint8_t>& o) : out(o) {}
    void bits(uint32_t v, int n) {   // n <= 32
        acc |= (uint64_t)(n < 32 ? v & ((1u << n) - 1) : v) << fill; fill += n;
        while (fill >= 8) { out.push_back((uint8_t)acc); acc >>= 8; fill -= 8; }
    }
    void sbits(int32_t v, int n) { bits((uint32_t)(v + (1 << (n - 1))), n); }   // range [-2^(n-1), 2^(n-1))
    void var(uint32_t v) { do { bits((v & 63) | (v > 63 ? 64 : 0), 7); v >>= 6; } while (v); }
    void align() { if (fill) { out.push_back((uint8_t)acc); acc = 0; fill = 0; } }
};
class BitReader {
public:
    static constexpr bool reading = true;
    const uint8_t* p; const uint8_t* e;
    uint64_t acc = 0; int fill = 0; bool ok = true;
    BitReader(const uint8_t* d, size_t n) : p(d), e(d + n) {}
    void bits(uint32_t& v, int n) {
        while (fill < n) { uint8_t b = 0; if (p < e) b = *p++; else ok = false; acc |= (uint64_t)b << fill; fill += 8; }
        v = (uint32_t)(n < 32 ? acc & ((1u << n) - 1) : acc & 0xFFFFFFFFu); acc >>= n; fill -= n;
    }
    void sbits(int32_t& v, int n) { uint32_t u; bits(u, n); v = (int32_t)u - (1 << (n - 1)); }
    void var(uint32_t& v) {
        v = 0;
        for (int s = 0; s < 36; s += 6) { uint32_t b; bits(b, 7); v |= (b & 63) << s; if (!(b & 64)) return; }
        ok = false;
    }
    void align() { acc = 0; fill = 0; }
    bool more() const { return ok && p < e; }
};
