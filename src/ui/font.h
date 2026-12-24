#pragma once
// Two scripts written with a virtual broad-nib pen: a foundational book hand for reading and a textura-style
// blackletter for titles. Glyphs are pen strokes in code; spacing comes from their optical shape. Pure code, no raylib calls.
#include <string>
#include <vector>
#include "ui/raster.h"

namespace ui {
enum Face : uint8_t { F_TEXT, F_BOLD, F_ITALIC, F_BLACK, FACE_COUNT };

std::u32string utf8(const std::string& s);
std::string utf8enc(char32_t c);
std::string upper(const std::string& s);           // handles æøå
int glyphIndex(char32_t c);                        // -1 = no such glyph (drawn as a box)
int glyphCount();
char32_t glyphChar(int index);
const Path& glyphPath(Face f, int glyph);          // 1000 units per em, y up, baseline 0, ink starts at x = 0
float glyphWidth(Face f, int glyph);               // ink width, em units
float glyphGap(Face f, int a, int b);              // space between the ink of a and the ink of b, em units
float spaceWidth(Face f);
// All sizes are em pixels. Capitals are about 0.70 em, lines are set LINE em apart.
constexpr float LINE = 1.28f;
float measure(Face f, float size, const std::string& s);
std::vector<std::string> wrap(Face f, float size, const std::string& s, float width);
struct Placed { int glyph; float x; };
std::vector<Placed> layout(Face f, float size, const std::string& s, float* width = nullptr);
}  // namespace ui
