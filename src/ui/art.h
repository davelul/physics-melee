#pragma once
// Every ornament and emblem, engraved in code. All functions draw into a Canvas (pure CPU work).
// Emblems use the square [-1, 1], y down, and expect the canvas transform to map that square.
#include <string>
#include "core/state.h"
#include "ui/raster.h"

namespace ui {
constexpr Color INK{24, 18, 15, 255}, PAPER{237, 224, 194, 255}, PAPER_LT{247, 239, 216, 255}, PAPER_DK{214, 196, 158, 255},
                BLOOD{172, 20, 18, 255}, BLOOD_DK{104, 10, 12, 255}, GILT{186, 142, 54, 255}, GILT_LT{226, 190, 104, 255}, NONE{0, 0, 0, 0};

// One engraved shape: paper fill, shading lines toward the lower right, cut outline.
struct Eng {
    Canvas& c;
    Color ink = INK, paper = PAPER_LT;
    float lw = .05f, hatchGap = .085f, ang = -.75f;
    uint32_t seed = 1;
    explicit Eng(Canvas& c);
    Eng& shape(const Pts& closed, float dark = .35f, Color fill = NONE);             // fill NONE = paper
    Eng& shape(const Path& p, const Pts& outline, float dark, Color fill);
    Eng& solid(const Pts& closed, Color col = INK);
    Eng& stroke(const Pts& p, float w = -1, Color col = INK, bool taper = true);
    Eng& disc(V2 o, float r, float dark = .35f, Color fill = NONE);
    Eng& dot(V2 o, float r, Color col = INK);
};
Canvas emblemCanvas(int size, float pad = 1.06f);                                    // [-1,1] square mapped to size x size

enum Motif : uint8_t {
    MO_HEART, MO_SKULL, MO_EYE, MO_HAND, MO_FLAME, MO_DROP, MO_SWORD, MO_COIN, MO_CROWN, MO_BONE, MO_TOOTH, MO_MOON, MO_SUN, MO_RAVEN,
    MO_FEATHER, MO_SNAKE, MO_KEY, MO_CANDLE, MO_HOURGLASS, MO_LEAF, MO_BOOT, MO_SHIELD, MO_HORN, MO_BELL, MO_RING, MO_SPIDER, MO_CHAIN,
    MO_RUNE, MO_CHALICE, MO_STAR, MO_GUT, MO_BRAIN, MO_HAMMER, MO_ARROWS, MO_BOOK, MO_BEAST, MO_NAIL, MO_CROSS, MO_MASK, MO_DICE, MO_NEEDLE, MO_HOOK,
    MO_BOW, MO_AXE, MO_HELM, MO_LUNG, MO_LIVER, MO_ROPE, MO_MIRROR,
    MO_BOLT, MO_ARM, MO_SNOW, MO_CLOAK, MO_LIPS, MO_POT, MO_HIDE, MO_GIANT, MO_DWARF, MO_WHALE, MO_BOMB, MO_THUMB, MO_COUNT
};
void drawMotif(Canvas& c, Motif m);
Motif relicMotif(uint16_t id);                                  // from words in the relic's name and description
void drawRelic(Canvas& c, uint16_t relic);                      // motif in a medallion that is unique to the id
void drawItem(Canvas& c, uint8_t itemKind, uint16_t item);      // any Offer
void drawWeapon(Canvas& c, uint16_t def, float ang = .79f);     // projects the real model; ang = tilt of the blade from upright
void drawArmor(Canvas& c, uint16_t def);
void drawStatus(Canvas& c, uint32_t bit);

// Decorations. Unit: pixels unless noted.
void drawVineTile(Canvas& c);          // white-line vine on black, repeats along x; canvas w = 4 h
void drawCorner(Canvas& c);            // black square with a skull medallion
void drawFrameCorner(Canvas& c, int style);   // 0 plain 1 leaf 2 gold vine 3 thorns 4 heavy; square, corner at (0,0)
void drawFleuron(Canvas& c);           // divider, canvas 8:1
void drawRibbonEnd(Canvas& c);         // left end of a banner, canvas 1.4:1
void drawPhial(Canvas& c, int layer);  // 0 back, 1 blood shape, 2 glass lines; canvas 1:1.9
float phialTop(); float phialBottom(); // blood range as fractions of the height
void drawThumb(Canvas& c);             // bloody thumb print
void drawSplat(Canvas& c, uint32_t seed);
void drawPaperTile(Canvas& c);         // seamless
constexpr float sheetMargin() { return 12; }   // logical units of shadow outside the paper edge
void drawSheet(Canvas& c, float k, uint32_t seed);   // whole deckle-edged sheet with shadow; k = pixels per logical unit
void drawMouse(Canvas& c, int button); // -1 none, 0 left, 1 right, 2 wheel

// ---- the wound man ---------------------------------------------------------------------------
struct WoundMark { V2 at; float ang, len; uint8_t kind; };      // part-local metres, already mirrored to the figure
struct FigPart {
    bool lost = false, disabled = false;
    uint8_t armor = 0;                 // 0 none 1 cloth/leather 2 mail 3 plate 4 gold
    uint8_t armorHp = 4;               // 0..4
    std::vector<WoundMark> wounds;
    uint64_t hash() const;
};
// Figure space: x -0.62..0.62, y (up) 0..1.86. Seen in a mirror: the actor's right side is on the right.
Rectangle figPartRect(PartId p);       // bounding box in figure space (y = bottom)
Aff figPartXf(PartId p);               // part-local -> figure space
V2 figStump(PartId p);                 // where blood comes from when the part is lost, figure space
void drawFigPart(Canvas& c, PartId p, const FigPart& s);        // canvas transform maps figure space
}  // namespace ui
