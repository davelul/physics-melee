#include "rogue/items.h"
// Physics first: masses, lengths and centres of mass follow surviving originals where there are any.
// Energy decides damage, so a heavy weapon is good because it is heavy, not because a number says so.
namespace {
using Zones = std::vector<StrikeZone>;
constexpr Vector3 FRONT{1, 0, 0}, BACK{-1, 0, 0};

Zones operator+(Zones a, const Zones& b) { a.insert(a.end(), b.begin(), b.end()); return a; }
Zones edge(float y0, float y1, float s) { return {{Z_EDGE, {0, y0, 0}, {0, y1, 0}, {}, 0, s}}; }                       // both sides
Zones edge1(float x, float y0, float y1, float s) { return {{Z_EDGE, {x, y0, 0}, {x, y1, 0}, FRONT, 0, s}}; }           // front only
Zones curve(float x0, float y0, float x1, float y1, float s) { return {{Z_EDGE, {x0, y0, 0}, {x1, y1, 0}, FRONT, 0, s}}; }
Zones backEdge(float x, float y0, float y1, float s) { return {{Z_EDGE, {-x, y0, 0}, {-x, y1, 0}, BACK, 0, s}}; }
Zones tip(float y, float s, float len = .16f) { return {{Z_POINT, {0, y - len, 0}, {0, y, 0}, {}, 0, s}}; }
Zones tipAt(float x, float y, float s, float len = .16f) { return {{Z_POINT, {x, y - len, 0}, {x, y, 0}, {}, 0, s}}; }
Zones beak(float y, float len, float s) { return {{Z_POINT, {-.03f, y, 0}, {-.03f - len, y - .02f, 0}, BACK, 0, s}}; }
Zones ball(float y, float r) { return {{Z_BLUNT, {0, y, 0}, {0, y + .001f, 0}, {}, r, 0}}; }
Zones bar(float y0, float y1, float r) { return {{Z_BLUNT, {0, y0, 0}, {0, y1, 0}, {}, r, 0}}; }
Zones head(float x0, float x1, float y, float r) { return {{Z_BLUNT, {x0, y, 0}, {x1, y, 0}, {}, r, 0}}; }
Zones pommel(float y, float r = .025f) { return {{Z_BLUNT, {0, -y, 0}, {0, -y + .02f, 0}, {}, r, 0}}; }
Zones rim(float w, float h) { return {{Z_BLUNT, {-w, 0, .02f}, {w, 0, .02f}, {0, 0, 1}, .05f, 0}, {Z_BLUNT, {0, -h, .02f}, {0, h, .02f}, {0, 0, 1}, .05f, 0}}; }
}  // namespace

const std::vector<WeaponDef>& weaponDefs() {
    using namespace WeaponLook;
    static const std::vector<WeaponDef> d = {
        // id, name, desc, class, kg, length, com, two-handed, material, zones, speed, tier, cost, projSpeed, projMass, drawTime, look, onHit
        {0, "Never", "To hender, ti knoker, ingen plan.", WC_FIST, .4f, .15f, .05f, false, M_BONE, ball(.06f, .05f), 1.f, 0, 0, 0, 0, 0, FIST_HAND},
        {1, "Langsverd", "Ærlig stål for uærlige tider.", WC_SWORD2H, 1.5f, 1.08f, .13f, true, M_STEEL,
            edge(.12f, 1.02f, 1.f) + tip(1.08f, 1.f) + pommel(.22f), 1.f, 1, 28, 0, 0, 0, SW_CROSS},
        {2, "Kortsverd", "Kort nok til trange smug og korte krangler.", WC_SWORD1H, .9f, .72f, .1f, false, M_STEEL,
            edge(.08f, .66f, 1.f) + tip(.72f, 1.05f) + pommel(.1f), 1.12f, 1, 18, 0, 0, 0, SW_CROSS},

        // ---- daggers
        {3, "Rondelldolk", "Finner sprekken i rustningen, og så bunnen av mannen.", WC_DAGGER, .38f, .38f, .03f, false, M_STEEL,
            edge(.05f, .32f, .7f) + tip(.38f, 1.7f, .2f) + pommel(.08f), 1.45f, 1, 14, 0, 0, 0, DAG_RONDEL},
        {4, "Sakskniv", "Skjærer brød, skinn og naboer.", WC_DAGGER, .48f, .46f, .1f, false, M_IRON,
            edge1(.015f, .05f, .42f, 1.15f) + tip(.46f, 1.f, .12f), 1.38f, 1, 14, 0, 0, 0, DAG_SEAX},
        {5, "Slakterkniv", "Bred, tung og aldri skikkelig vasket.", WC_DAGGER, .7f, .4f, .17f, false, M_IRON,
            edge1(.05f, .08f, .39f, 1.3f), 1.25f, 1, 16, 0, 0, 0, DAG_CLEAVER},
        {6, "Sylen", "Én dråpe blod utenpå. Resten renner innover.", WC_DAGGER, .3f, .42f, .02f, false, M_STEEL,
            tip(.42f, 1.6f, .3f), 1.55f, 2, 32, 0, 0, 0, DAG_NEEDLE, ST_BLEED},

        // ---- one-handed swords
        {7, "Våpensverd", "En ridders følgesvenn. Ridderen fulgte ikke med.", WC_SWORD1H, 1.1f, .9f, .11f, false, M_STEEL,
            edge(.09f, .84f, 1.05f) + tip(.9f, 1.05f) + pommel(.11f), 1.05f, 2, 36, 0, 0, 0, SW_CROSS},
        {8, "Hoggsabel", "Halvt sverd, halvt øks, helt uten manerer.", WC_SWORD1H, 1.25f, .82f, .24f, false, M_STEEL,
            curve(.02f, .1f, .055f, .78f, 1.2f) + tipAt(.03f, .82f, .7f, .1f), .98f, 2, 42, 0, 0, 0, SW_FALCHION},
        {9, "Kårde", "For herrer som ønsker å drepe uten å skitne til mansjettene.", WC_SWORD1H, 1.0f, 1.12f, .07f, false, M_STEEL,
            edge(.35f, 1.05f, .55f) + tip(1.12f, 1.75f, .3f), 1.28f, 3, 72, 0, 0, 0, SW_RAPIER},
        {10, "Vikingsverd", "Hentet opp av en haug. Eieren protesterte svakt.", WC_SWORD1H, 1.15f, .88f, .15f, false, M_IRON,
            edge(.08f, .82f, 1.f) + tip(.88f, .6f, .1f) + pommel(.1f, .03f), 1.02f, 1, 24, 0, 0, 0, SW_VIKING},
        {11, "Ættesverdet", "Sju generasjoner har arvet det. Ingen av dem frivillig.", WC_SWORD1H, 1.1f, .94f, .12f, false, M_STEEL,
            edge(.09f, .88f, 1.4f) + tip(.94f, 1.3f) + pommel(.11f, .03f), 1.14f, 4, 128, 0, 0, 0, SW_VIKING},
        {12, "Beinsag", "Kirurgens siste argument. Hogger litt, sager mye.", WC_SWORD1H, .95f, .62f, .24f, false, M_IRON,
            edge1(.05f, .1f, .6f, 1.45f), 1.08f, 2, 40, 0, 0, 0, SW_BONESAW, ST_BLEED},

        // ---- two-handed swords
        {13, "Slagsverd", "Rydder plass. All plassen.", WC_SWORD2H, 2.7f, 1.45f, .2f, true, M_STEEL,
            edge(.28f, 1.38f, 1.05f) + tip(1.45f, 1.f) + pommel(.35f, .035f), .92f, 3, 88, 0, 0, 0, SW_ZWEI},
        {14, "Skarpretterens sverd", "Uten spiss, for ingen skal stikkes. Bare forkortes.", WC_SWORD2H, 2.2f, 1.08f, .3f, true, M_STEEL,
            edge(.14f, 1.06f, 1.55f) + pommel(.22f, .03f), .9f, 3, 84, 0, 0, 0, SW_EXECUTIONER},
        {15, "Halvmånen", "Kom med et skip fra verdens ende. Skipet kom tomt.", WC_SWORD2H, 1.25f, 1.02f, .2f, true, M_STEEL,
            curve(.0f, .1f, .045f, .96f, 1.7f) + tipAt(.045f, 1.02f, 1.2f, .12f), 1.16f, 4, 145, 0, 0, 0, SW_MOON},
        {16, "Flammebølgen", "Bølgene i eggen gjør såret stort og presten rådvill.", WC_SWORD2H, 2.5f, 1.38f, .22f, true, M_STEEL,
            edge(.24f, 1.32f, 1.35f) + tip(1.38f, 1.f), .94f, 4, 138, 0, 0, 0, SW_WAVY, ST_BLEED},

        // ---- axes
        {17, "Håndøks", "Til ved. Det meste er ved om man hogger hardt nok.", WC_AXE1H, .95f, .5f, .33f, false, M_IRON,
            edge1(.12f, .4f, .5f, 1.05f) + head(-.03f, -.02f, .45f, .025f), 1.05f, 1, 16, 0, 0, 0, AX_HAND},
        {18, "Skjeggøks", "Skjegget hekter skjold. Eggen tar resten av ansiktet.", WC_AXE1H, 1.15f, .66f, .42f, false, M_STEEL,
            edge1(.15f, .46f, .66f, 1.15f) + head(-.03f, -.02f, .58f, .028f), .98f, 2, 38, 0, 0, 0, AX_BEARDED},
        {19, "Vedøks", "Bonden sverger på at flekkene er tyttebær.", WC_AXE2H, 2.1f, .88f, .64f, true, M_IRON,
            edge1(.14f, .74f, .86f, 1.f) + head(-.05f, -.02f, .8f, .035f), .92f, 1, 24, 0, 0, 0, AX_WOOD},
        {20, "Daneøks", "Lang, tynn og sulten. Klyver hest med rytter.", WC_AXE2H, 1.9f, 1.32f, .92f, true, M_STEEL,
            edge1(.2f, 1.08f, 1.34f, 1.35f), .95f, 3, 86, 0, 0, 0, AX_DANE},
        {21, "Skogens dom", "To egger, så ingen bak deg føler seg glemt.", WC_AXE2H, 3.1f, 1.15f, .86f, true, M_STEEL,
            edge1(.2f, .88f, 1.18f, 1.25f) + backEdge(.2f, .88f, 1.18f, 1.25f), .82f, 4, 142, 0, 0, 0, AX_DOUBLE},

        // ---- maces and one-handed hammers
        {22, "Kjepp", "Et tre på vei ned i livet.", WC_MACE1H, 1.1f, .72f, .42f, false, M_WOOD, bar(.42f, .7f, .045f), 1.05f, 1, 8, 0, 0, 0, MA_CLUB},
        {23, "Stridsklubbe", "Kirken forbød prester å utgyte blod. Så de fant opp denne.", WC_MACE1H, 1.35f, .62f, .45f, false, M_STEEL,
            bar(.5f, .62f, .055f), 1.f, 2, 40, 0, 0, 0, MA_FLANGED},
        {24, "Morgenstjerne", "God morgen.", WC_MACE1H, 1.6f, .7f, .55f, false, M_IRON,
            ball(.63f, .07f) + tip(.76f, .7f, .06f), .93f, 2, 46, 0, 0, 0, MA_SPIKED, ST_BLEED},
        {25, "Ravnenebb", "Hammer foran, nebb bak. Hjelmen velger selv.", WC_MACE1H, 1.3f, .68f, .5f, false, M_STEEL,
            head(.02f, .08f, .64f, .025f) + beak(.64f, .13f, 1.5f), 1.02f, 3, 78, 0, 0, 0, MA_HAMMER},

        // ---- two-handed hammers
        {26, "Krigshammer", "Banker på. Venter ikke på svar.", WC_HAMMER2H, 2.6f, 1.15f, .84f, true, M_STEEL,
            head(.03f, .1f, 1.08f, .035f) + beak(1.08f, .15f, 1.35f) + tip(1.25f, 1.f, .1f), .92f, 3, 88, 0, 0, 0, HA_BEAK},
        {27, "Slegge", "Laget for stein. Skaller er mykere.", WC_HAMMER2H, 4.6f, .98f, .8f, true, M_IRON,
            head(-.1f, .1f, .9f, .06f), .76f, 2, 44, 0, 0, 0, HA_MAUL, ST_STUN},
        {28, "Helgenhodet", "St. Olavs hode på et skaft. Han velsigner bredt.", WC_HAMMER2H, 5.6f, 1.1f, .92f, true, M_STONE,
            ball(1.f, .13f), .72f, 3, 92, 0, 0, 0, HA_SAINT, ST_STUN},

        // ---- flails
        {29, "Sliul", "Tresker korn og kornets eiere.", WC_FLAIL, 1.5f, 1.05f, .5f, true, M_WOOD, ball(1.05f, .05f), 1.f, 1, 16, 0, 0, 0, FL_WOOD},
        {30, "Kjedeklubbe", "Vet ikke selv hvor den skal. Det gjør ikke skjoldet heller.", WC_FLAIL, 1.7f, .82f, .4f, false, M_IRON,
            ball(.82f, .055f), .96f, 2, 44, 0, 0, 0, FL_BALL},
        {31, "Angergiveren", "Pigger, kjetting og dårlig samvittighet.", WC_FLAIL, 2.2f, .95f, .5f, false, M_STEEL,
            ball(.95f, .07f), .9f, 4, 126, 0, 0, 0, FL_SPIKED, ST_BLEED},

        // ---- spears
        {32, "Spyd", "Menneskets eldste måte å si «ikke kom nærmere».", WC_SPEAR, 1.5f, 1.45f, .28f, false, M_IRON,
            tip(1.45f, 1.3f, .22f) + edge(1.24f, 1.4f, .8f), 1.02f, 1, 20, 0, 0, 0, SP_LEAF},
        {33, "Høygaffel", "Tre spisser. Bonden regner det som tre ærend.", WC_SPEAR, 1.7f, 1.35f, .4f, true, M_IRON,
            tip(1.35f, .95f, .26f) + tipAt(.09f, 1.34f, .95f, .24f) + tipAt(-.09f, 1.34f, .95f, .24f), .98f, 1, 14, 0, 0, 0, SP_FORK},
        {34, "Villsvinspyd", "Vingene hindrer dyret i å klatre opp skaftet. Folk også.", WC_SPEAR, 2.1f, 1.55f, .42f, true, M_STEEL,
            tip(1.55f, 1.55f, .28f) + edge(1.26f, 1.5f, 1.1f), .98f, 3, 76, 0, 0, 0, SP_WINGED, ST_BLEED},
        {35, "Nøkkens gaffel", "Fisket opp av tjernet. Tjernet vil ha den tilbake.", WC_SPEAR, 1.9f, 1.5f, .38f, true, M_STEEL,
            tip(1.5f, 1.5f, .24f) + tipAt(.08f, 1.46f, 1.5f, .2f) + tipAt(-.08f, 1.46f, 1.5f, .2f), 1.08f, 4, 134, 0, 0, 0, SP_TRIDENT, ST_FROZEN},

        // ---- polearms and scythes
        {36, "Hellebard", "Øks, spyd og krok. Et helt håndverkslaug på én stang.", WC_POLEARM, 2.6f, 1.75f, .82f, true, M_STEEL,
            edge1(.17f, 1.3f, 1.54f, 1.15f) + tip(1.75f, 1.3f, .2f) + beak(1.42f, .13f, 1.1f), .9f, 3, 90, 0, 0, 0, PO_HALBERD},
        {37, "Glefse", "En kniv som ville se mer av verden.", WC_POLEARM, 2.2f, 1.7f, .8f, true, M_STEEL,
            curve(.03f, 1.18f, .06f, 1.64f, 1.35f) + tipAt(.04f, 1.7f, 1.1f, .14f), 1.f, 3, 84, 0, 0, 0, PO_GLAIVE},
        {38, "Bardisj", "Halvmåneblad så langt at det har egen skygge.", WC_POLEARM, 3.f, 1.45f, .88f, true, M_IRON,
            edge1(.15f, .88f, 1.45f, 1.25f), .86f, 2, 58, 0, 0, 0, PO_BARDICHE},
        {39, "Ljå", "Innhøstingen er god i år.", WC_SCYTHE, 2.2f, 1.4f, .95f, true, M_IRON,
            Zones{{Z_EDGE, {.08f, 1.3f, 0}, {.62f, 1.18f, 0}, {-.2f, -.98f, 0}, 0, 1.35f}, {Z_POINT, {.45f, 1.24f, 0}, {.66f, 1.14f, 0}, FRONT, 0, 1.2f}},
            .9f, 2, 40, 0, 0, 0, SC_FARM},
        {40, "Mannens ljå", "Tilhører Ham. Han har merket at den er borte.", WC_SCYTHE, 2.f, 1.6f, 1.05f, true, M_STEEL,
            Zones{{Z_EDGE, {.06f, 1.52f, 0}, {.8f, 1.34f, 0}, {-.22f, -.97f, 0}, 0, 2.f}, {Z_POINT, {.62f, 1.4f, 0}, {.86f, 1.3f, 0}, FRONT, 0, 1.7f}},
            1.06f, 5, 240, 0, 0, 0, SC_DEATH, ST_BLEED},

        // ---- bows, crossbows, thrown
        {41, "Kortbue", "Rask på labben. Pilen også.", WC_BOW, .6f, .55f, .02f, true, M_WOOD, bar(-.4f, .4f, .02f), 1.15f, 1, 22, 42.f, .035f, .55f, BO_SHORT},
        {42, "Langbue", "Tolv år å lære, ett sekund å angre.", WC_BOW, .9f, .9f, .02f, true, M_WOOD, bar(-.7f, .7f, .02f), 1.f, 2, 52, 56.f, .06f, .95f, BO_LONG},
        {43, "Krigsbue", "Trenger to menns rygg. Lån en.", WC_BOW, 1.2f, .95f, .02f, true, M_HORN, bar(-.75f, .75f, .025f), .9f, 4, 130, 68.f, .095f, 1.25f, BO_WAR},
        {44, "Armbrøst", "Paven forbød den. Paven hadde aldri vært i Gropa.", WC_CROSSBOW, 3.2f, .75f, .3f, true, M_WOOD,
            head(-.3f, .3f, .6f, .03f), .95f, 3, 82, 72.f, .08f, 1.5f, XB_LIGHT},
        {45, "Beleiringsarmbrøst", "Egentlig festet til en mur. Muren er lagt igjen.", WC_CROSSBOW, 6.5f, .95f, .4f, true, M_IRON,
            head(-.42f, .42f, .78f, .04f), .7f, 5, 225, 95.f, .22f, 2.4f, XB_SIEGE, ST_STUN},
        {46, "Kastekniver", "Flere sjanser til å treffe noe viktig.", WC_THROWN, .28f, .28f, .12f, false, M_STEEL,
            edge(.06f, .22f, .7f) + tip(.28f, 1.3f, .12f), 1.4f, 1, 22, 21.f, .28f, .3f, TH_KNIFE},
        {47, "Kasteøkser", "Går rundt og rundt og ender alltid med et smell.", WC_THROWN, .65f, .42f, .3f, false, M_IRON,
            edge1(.1f, .32f, .42f, 1.1f), 1.12f, 2, 46, 17.f, .65f, .5f, TH_AXE, ST_BLEED},
        {48, "Kastespyd", "Gir avstand mellom venner og hold mellom ribbein.", WC_THROWN, .9f, 1.15f, .3f, false, M_IRON,
            tip(1.15f, 1.5f, .2f), 1.f, 3, 74, 24.f, .8f, .7f, TH_JAVELIN},

        // ---- shields (held in the left hand)
        {49, "Bokler", "Liten som en tallerken. Dask gjerne.", WC_SHIELD, .9f, .2f, .02f, false, M_STEEL, rim(.15f, .15f), 1.35f, 1, 16, 0, 0, 0, SH_BUCKLER},
        {50, "Rundskjold", "Lind, lær og et ønske om å leve.", WC_SHIELD, 2.8f, .44f, .02f, false, M_WOOD, rim(.4f, .4f), 1.f, 1, 24, 0, 0, 0, SH_ROUND},
        {51, "Drakeskjold", "Dekker alt fra hake til samvittighet.", WC_SHIELD, 3.6f, .6f, -.05f, false, M_WOOD, rim(.3f, .56f), .9f, 2, 46, 0, 0, 0, SH_KITE},
        {52, "Tårnskjold", "En dør uten hus.", WC_SHIELD, 6.8f, .68f, -.02f, false, M_IRON, rim(.33f, .64f), .68f, 3, 80, 0, 0, 0, SH_TOWER},
        {53, "Grytelokk", "Det luktet kål helt til slutten.", WC_SHIELD, 1.4f, .26f, .02f, false, M_IRON, rim(.22f, .22f), 1.2f, 1, 6, 0, 0, 0, SH_LID},

        // ---- the odd shelf
        {54, "Stekepanne", "Støpejern. Passer til egg, bacon og kjeve.", WC_MACE1H, 1.9f, .52f, .36f, false, M_IRON,
            Zones{{Z_BLUNT, {0, .34f, 0}, {0, .44f, 0}, {}, .12f, 0}}, .98f, 1, 12, 0, 0, 0, MA_PAN, ST_STUN},
        {55, "Ambolt på skaft", "Smeden var full. Smeden var et geni.", WC_HAMMER2H, 9.5f, 1.05f, .92f, true, M_IRON,
            head(-.18f, .22f, .98f, .08f), .56f, 4, 120, 0, 0, 0, HA_ANVIL, ST_STUN},
        {56, "Torsken", "Fersk da kampen startet.", WC_MACE1H, 4.2f, .95f, .5f, false, M_FAT, bar(.25f, .85f, .09f), .84f, 2, 30, 0, 0, 0, MA_FISH, ST_BLIND},
        {57, "Kirkeklokka", "Hver gang hun ringer, er det for noen.", WC_HAMMER2H, 7.2f, 1.12f, .95f, true, M_GOLD,
            ball(.98f, .17f), .64f, 5, 215, 0, 0, 0, HA_BELL, ST_STUN},
        {58, "Avhugget arm", "Gi en hånd. Den er fortsatt litt varm.", WC_MACE1H, 3.4f, .68f, .32f, false, M_BONE, bar(.2f, .64f, .05f), 1.f, 1, 5, 0, 0, 0, MA_ARM},
        {59, "Avhugget bein", "Forrige eier kom ikke langt.", WC_HAMMER2H, 8.f, .86f, .4f, true, M_BONE, bar(.3f, .84f, .075f), .7f, 1, 6, 0, 0, 0, HA_LEG},

        // ---- legends
        {60, "Solens tenner", "Vulkanglass i eik. Tar hodet av hester, sier de som ikke har hest lenger.", WC_SWORD1H, 1.9f, .9f, .46f, false, M_OBSIDIAN,
            Zones{{Z_EDGE, {.05f, .26f, 0}, {.05f, .88f, 0}, FRONT, 0, 1.95f}, {Z_EDGE, {-.05f, .26f, 0}, {-.05f, .88f, 0}, BACK, 0, 1.95f}},
            .94f, 4, 150, 0, 0, 0, SW_OBSIDIAN, ST_BLEED},
        {61, "Nordlys", "Smidd av en vinter som aldri tok slutt.", WC_SWORD2H, 1.7f, 1.2f, .16f, true, M_STEEL,
            edge(.14f, 1.12f, 1.55f) + tip(1.2f, 1.4f), 1.1f, 5, 235, 0, 0, 0, SW_ICE, ST_FROZEN},
        {62, "Gloheks", "Slukkes i menn. Tennes av dem.", WC_SWORD1H, 1.3f, .92f, .16f, false, M_STEEL,
            edge(.09f, .86f, 1.4f) + tip(.92f, 1.1f), 1.08f, 5, 220, 0, 0, 0, SW_EMBER, ST_BURN},
        {63, "Blodsugeren", "Drikker først. Du får det som blir igjen.", WC_SWORD1H, 1.2f, .96f, .14f, false, M_STEEL,
            edge(.1f, .9f, 1.5f) + tip(.96f, 1.6f), 1.12f, 5, 230, 0, 0, 0, SW_VAMPIRE, ST_BLEED},
        {64, "Kongens dom", "Forgylt, tungt og helt uten ankemulighet.", WC_SWORD2H, 3.2f, 1.42f, .28f, true, M_GOLD,
            edge(.2f, 1.34f, 1.6f) + tip(1.42f, 1.3f) + pommel(.3f, .04f), .96f, 5, 250, 0, 0, 0, SW_ROYAL},
        {65, "Storkløyveren", "Mester Rolfs favoritt. Halve grisen per hogg.", WC_AXE2H, 5.2f, 1.1f, .74f, true, M_IRON,
            edge1(.19f, .5f, 1.08f, 1.45f), .74f, 5, 210, 0, 0, 0, AX_BUTCHER, ST_BLEED},
        {66, "Ormtann", "To hull, tre skritt, farvel.", WC_DAGGER, .36f, .44f, .04f, false, M_HORN,
            curve(.0f, .06f, .03f, .38f, 1.3f) + tipAt(.02f, .44f, 1.8f, .18f), 1.5f, 4, 132, 0, 0, 0, DAG_SERPENT, ST_POISON},
        {67, "Himmelfall", "En stjerne falt i åkeren. Bonden satte skaft på den.", WC_HAMMER2H, 6.8f, 1.2f, 1.02f, true, M_OBSIDIAN,
            ball(1.08f, .13f), .8f, 5, 245, 0, 0, 0, HA_METEOR, ST_BURN | ST_STUN},
        {68, "Stormfuglen", "Gevir, sene og uvær. Pilene kommer frem først og brenner etterpå.", WC_BOW, 1.f, .92f, .02f, true, M_HORN,
            bar(-.72f, .72f, .025f), 1.15f, 5, 238, 78.f, .07f, .7f, BO_STORM, ST_BURN},
        {69, "Tvilling", "Den ene halvdelen av et par. Den andre leter etter deg.", WC_SWORD1H, .98f, .86f, .13f, false, M_STEEL,
            curve(.0f, .08f, .035f, .82f, 1.5f) + tipAt(.03f, .86f, 1.2f, .12f), 1.24f, 4, 124, 0, 0, 0, SW_MOON},
    };
    return d;
}

const std::vector<ArmorSet>& armorSets() {
    static const std::vector<ArmorSet> d = {
        {"", "", 99},
        {"Bøddelens drakt", "Avkuttede lemmer gir blod, og eggen biter 20 % hardere.", 3},
        {"Kongens gull", "Dobbelt så mye gull fra alt du dreper.", 3},
        {"Beinkledningen", "Mister du et lem, vokser det ut igjen mellom bølgene.", 3},
        {"Ridderens stål", "Rustningen tåler 35 % mer og vekten merkes knapt.", 4},
        {"Ulvens ham", "Du løper 15 % raskere og hogger 15 % kraftigere.", 3},
    };
    return d;
}

const std::vector<ArmorDef>& armorDefs() {
    using namespace ArmorLook;
    constexpr uint32_t HEAD = 1u << P_HEAD, CHEST = 1u << P_CHEST, BELLY = 1u << P_BELLY, HIPS = 1u << P_PELVIS;
    constexpr uint32_t UARMS = 1u << P_UARM_L | 1u << P_UARM_R, LARMS = 1u << P_LARM_L | 1u << P_LARM_R, HANDS = 1u << P_HAND_L | 1u << P_HAND_R;
    constexpr uint32_t THIGHS = 1u << P_THIGH_L | 1u << P_THIGH_R, SHINS = 1u << P_SHIN_L | 1u << P_SHIN_R, FEET = 1u << P_FOOT_L | 1u << P_FOOT_R;
    enum { NOSET, HANGMAN, KING, BONES, KNIGHT, WOLF };
    static const std::vector<ArmorDef> d = {
        // id, name, parts, material, thickness m, hardness, J before it shatters, kg per part, tier, cost, look, set
        {0, "Ingen", 0, M_NONE, 0, 0, 0, 0, 0, 0, 0},
        // cloth
        {1, "Lue av strie", HEAD, M_CLOTH, .006f, .15f, 50, .2f, 1, 4, HOOD},
        {2, "Vattert jakke", CHEST | BELLY | UARMS, M_CLOTH, .014f, .3f, 110, .7f, 1, 14, PADDED},
        {3, "Vatterte hoser", HIPS | THIGHS, M_CLOTH, .012f, .28f, 90, .5f, 1, 10, PADDED},
        {4, "Filler og bønner", CHEST | BELLY | HIPS, M_CLOTH, .005f, .12f, 30, .3f, 1, 3, PLAIN},
        // leather
        {5, "Lærhette", HEAD, M_LEATHER, .007f, .4f, 110, .5f, 1, 10, HOOD},
        {6, "Lærkyrass", CHEST | BELLY, M_LEATHER, .009f, .5f, 160, 1.6f, 1, 20, RIVETED},
        {7, "Armremmer", LARMS, M_LEATHER, .007f, .45f, 110, .4f, 1, 10, RIVETED},
        {8, "Lærhansker", HANDS, M_LEATHER, .005f, .4f, 70, .2f, 1, 8, PLAIN},
        {9, "Lærstøvler", SHINS | FEET, M_LEATHER, .007f, .45f, 110, .5f, 1, 12, PLAIN},
        {10, "Smedens forkle", CHEST | BELLY | HIPS | THIGHS, M_LEATHER, .010f, .55f, 190, 1.1f, 2, 32, APRON},
        // mail
        {11, "Brynjehette", HEAD, M_MAIL, .010f, .95f, 230, 1.6f, 2, 36, HOOD},
        {12, "Ringbrynje", CHEST | BELLY | UARMS, M_MAIL, .010f, .95f, 260, 2.2f, 2, 58, PLAIN},
        {13, "Brynjehoser", HIPS | THIGHS | SHINS, M_MAIL, .009f, .9f, 230, 1.4f, 2, 44, PLAIN},
        {14, "Brynjehansker", HANDS, M_MAIL, .008f, .85f, 170, .5f, 2, 22, PLAIN},
        // iron
        {15, "Jernhatt", HEAD, M_IRON, .0022f, 1.05f, 300, 1.7f, 2, 34, KETTLE},
        {16, "Nesehjelm", HEAD, M_IRON, .0024f, 1.1f, 320, 1.8f, 2, 38, NASAL},
        {17, "Lamellpanser", CHEST | BELLY, M_IRON, .0026f, 1.1f, 370, 3.4f, 2, 56, LAMELLAR},
        {18, "Jernskinner", LARMS | SHINS, M_IRON, .0022f, 1.05f, 260, 1.f, 2, 36, RIVETED},
        {19, "Bøttehjelm", HEAD, M_IRON, .003f, 1.2f, 420, 2.8f, 3, 62, GREAT_HELM},
        // steel, the knight's set
        {20, "Hundesnute", HEAD, M_STEEL, .0025f, 1.55f, 530, 2.6f, 4, 112, HOUNSKULL, KNIGHT},
        {21, "Ridderens brystplate", CHEST | BELLY, M_STEEL, .0026f, 1.55f, 630, 4.2f, 4, 140, FLUTED, KNIGHT},
        {22, "Ridderens armskinner", UARMS | LARMS, M_STEEL, .002f, 1.5f, 440, 1.3f, 3, 84, FLUTED, KNIGHT},
        {23, "Ridderens hansker", HANDS, M_STEEL, .0016f, 1.45f, 310, .6f, 3, 52, FLUTED, KNIGHT},
        {24, "Ridderens beinskinner", HIPS | THIGHS | SHINS, M_STEEL, .002f, 1.5f, 460, 1.7f, 4, 116, FLUTED, KNIGHT},
        {25, "Jernsko", FEET, M_STEEL, .0018f, 1.45f, 320, .9f, 3, 48, FLUTED, KNIGHT},
        // gold
        {26, "Kongekronen", HEAD, M_GOLD, .004f, .8f, 300, 2.4f, 4, 130, CROWN, KING},
        {27, "Gullharnisk", CHEST | BELLY, M_GOLD, .0045f, .85f, 490, 6.2f, 5, 210, FLUTED, KING},
        {28, "Gullhansker", HANDS | LARMS, M_GOLD, .003f, .8f, 260, 1.4f, 4, 96, FLUTED, KING},
        {29, "Gullskjørt", HIPS | THIGHS, M_GOLD, .003f, .8f, 310, 2.4f, 4, 104, LAMELLAR, KING},
        // bone and horn
        {30, "Hodeskallehjelm", HEAD, M_BONE, .008f, .6f, 210, 1.2f, 2, 34, SKULL, BONES},
        {31, "Ribbeinspanser", CHEST | BELLY, M_BONE, .010f, .6f, 250, 2.f, 3, 60, RIBS, BONES},
        {32, "Knokkelskinner", LARMS | SHINS, M_BONE, .008f, .58f, 190, .7f, 2, 32, RIBS, BONES},
        {33, "Hornhjelm", HEAD, M_HORN, .007f, .75f, 290, 1.9f, 3, 58, HORNED, WOLF},
        // the wolf's fur
        {34, "Ulveskinnskappe", CHEST | UARMS, M_LEATHER, .016f, .55f, 230, 1.2f, 3, 60, FUR, WOLF},
        {35, "Ulvelabber", SHINS | FEET, M_LEATHER, .014f, .5f, 170, .5f, 2, 34, FUR, WOLF},
        {36, "Klohansker", HANDS | LARMS, M_HORN, .008f, .7f, 210, .5f, 3, 46, SPIKED, WOLF},
        // the hangman
        {37, "Bøddelhette", HEAD, M_LEATHER, .010f, .6f, 210, .6f, 3, 50, EXECUTIONER_HOOD, HANGMAN},
        {38, "Bøddelforkle", CHEST | BELLY | HIPS | THIGHS, M_LEATHER, .013f, .65f, 270, 1.3f, 3, 72, APRON, HANGMAN},
        {39, "Bøddelhansker", HANDS | LARMS, M_LEATHER, .010f, .6f, 200, .5f, 2, 36, RIVETED, HANGMAN},
        // specials
        {40, "Piggpanser", CHEST | UARMS, M_IRON, .003f, 1.2f, 440, 3.2f, 3, 88, SPIKED},
        {41, "Svart harnisk", CHEST | BELLY | HIPS | UARMS, M_STEEL, .003f, 1.8f, 800, 3.6f, 5, 230, FLUTED},
    };
    return d;
}

const std::vector<RelicDef>& relicDefs() {
    static const std::vector<RelicDef> d = {
        {RL_NONE, "Ingen", "", 0, 0},
        {RL_WHETSTONE, "Slipestein", "Våpnene dine gjør 12 % mer skade.", 0, 5},
        {RL_THICK_HIDE, "Garvet hud", "Rustning og skinn stopper 15 % mer.", 0, 5},
        {RL_BLOOD_SAUSAGE, "Blodpølse", "Sårene dine blør 20 % saktere. Smaker av jern.", 0, 4},
        {RL_JESTER_FEET, "Gjøglerføtter", "Du løper 8 % raskere. Bjellene er dessverre fastsydd.", 0, 5},
        {RL_SMITH_ARM, "Smedens overarm", "12 % mer kraft i svingen. Den var ledig.", 0, 5},
        {RL_OX_HEART, "Oksehjerte", "20 % mer utholdenhet. Banker litt for høyt.", 0, 4},
        {RL_VULTURE, "Gribbens nebb", "25 % mer gull fra de døde.", 0, 4},
        {RL_QUIVER, "Bunnløst kogger", "10 ekstra piler før hver bølge.", 0, 3},
        {RL_PORRIDGE, "Rømmegrøt", "Du får tilbake 20 % mer blod mellom bølgene.", 0, 3},
        {RL_IRON_BOOTS, "Jernskodd støvel", "Sparkene dine slår folk overende og langt av gårde.", 0, 2},
        {RL_THORNS, "Piggmansjett", "Den som skader deg på kloss hold, blir stukket tilbake.", 0, 3},
        {RL_RATTLE_BONES, "Skrangleknokler", "Brekker du et bein, går eieren i bakken.", 0, 1},
        {RL_BLOOD_THIRST, "Blodtørst", "Hvert drap gir deg 4 % mer blod.", 0, 4},
        {RL_PICKPOCKET, "Lommetyvens hanske", "Bytte triller til deg av seg selv, og blir liggende lenger.", 0, 2},
        {RL_OILED_STEEL, "Hvalolje", "Våpnene slites halvparten så fort.", 0, 2},

        {RL_SPARE_PART, "Reservedeler", "Ett tapt lem vokser ut igjen mellom bølgene. Ikke spør hvem sitt.", 1, 2},
        {RL_BUTCHER_THUMB, "Slakterens tommel", "Hvert lem du hogger av, gir deg 6 % blod.", 1, 3},
        {RL_VAMPIRE_TOOTH, "Hoggtann", "Du drikker 6 % av blodet du tapper.", 1, 3},
        {RL_HEADHUNTER, "Halshuggerens ro", "Tiden holder pusten når et hode faller. Du får 6 gull for det.", 1, 2},
        {RL_POWDER_SKULL, "Kruttskalle", "Avhugde hoder eksploderer. Stå et annet sted.", 1, 3},
        {RL_THIRD_BLOW, "Alle gode ting", "Hvert tredje treff er et mesterhogg som går dypt.", 1, 2},
        {RL_SPLIT_ARROW, "Splittpil", "Hver pil blir til tre. Tresmeden gråter.", 1, 2},
        {RL_VENOM, "Hoggormspytt", "Kuttene dine forgifter.", 1, 3},
        {RL_EMBER, "Ulmende kull", "Treffene dine kan sette fyr på folk.", 1, 3},
        {RL_FROST, "Vintermarg", "Treffene dine kan fryse folk stive.", 1, 3},
        {RL_WIND_CLOAK, "Vindkappe", "Fiendens piler svinger unna deg.", 1, 2},
        {RL_CORPSE_THROWER, "Likkasteren", "Løse kroppsdeler nær deg kaster seg over fiendene.", 1, 3},
        {RL_SHADOW_EDGE, "Skyggeegg", "Raske sving kutter 35 cm lenger enn stålet rekker.", 1, 2},
        {RL_BERSERK, "Berserkerens kjeve", "Jo mindre blod du har, jo hardere slår du. Opptil 60 %.", 1, 2},
        {RL_LAST_WORD, "Siste ord", "Går du ned, slår et blodbrøl alle rundt deg overende.", 1, 1},
        {RL_GRAVITY, "Tyngdens lov", "Lander du fra et hopp, rister bakken alle nær deg i kne.", 1, 2},
        {RL_CHAIN_LIGHTNING, "Kjedelyn", "Treff kan slå gnister over i neste fiende.", 1, 3},
        {RL_RUST, "Rustmesteren", "Knust rustning spruter splinter i alle rundt.", 1, 2},
        {RL_THUNDER_ROLL, "Rullende torden", "Når du unnviker, dytter du unna alle på veien.", 1, 2},
        {RL_DOOM_BELL, "Dommedagsklokka", "Hvert 18. sekund ringer hun. Alle nær deg blir svimle.", 1, 2},

        {RL_PHOENIX, "Føniksfjær", "Reiser deg fra de døde én gang. Brenner opp etterpå.", 2, 3},
        {RL_KINGSLAYER, "Kongemorder", "Sjefer og forkjempere mister 50 % mer blod av treffene dine.", 2, 2},
        {RL_DEATH_DANCE, "Dødsdans", "Hvert drap i rekken gir 5 % mer skade, opptil 50 %.", 2, 2},
        {RL_JANUS, "Janusmynt", "Fire tilbud i stedet for tre, og første bytte er gratis.", 2, 1},
        {RL_GALLOWS_HUMOUR, "Galgenhumor", "Drapsrekker varer dobbelt så lenge, og publikum betaler bedre.", 2, 2},
        {RL_BLOOD_BOND, "Blodbånd", "Når du får blod, får medspillerne halvparten.", 2, 1},
        {RL_SKELETON_KEY, "Beinnøkkel", "Den første varen hos kremmeren er gratis hver gang.", 2, 1},
        {RL_LIMB_KING, "Lemmenes konge", "Hvert femte lem du tar, gir 2 % mer skade resten av løpet. Opptil 50 %.", 2, 1},
        {RL_TWIN_HANDS, "To høyrehender", "Bærer du to enhåndsvåpen, bruker du begge samtidig.", 2, 1},

        {RL_GLASS_CANNON, "Glassmannen", "70 % mer skade. Halvparten så mye beskyttelse, og du blør som en gris.", 3, 2},
        {RL_BLOOD_PACT, "Blodpakt", "35 % mer skade og 8 % blodtyveri, men du får aldri mer enn 75 % blod.", 3, 2},
        {RL_LEAD_EDGE, "Blyegg", "50 % mer skade, men våpnene er seige som sirup.", 3, 2},
        {RL_DWARF, "Dvergens forbannelse", "Du krymper. Raskere, vanskeligere å treffe, og i øyehøyde med mye rart.", 3, 1},
        {RL_GIANT, "Jotunblod", "Du vokser. 35 % sterkere, tregere, og umulig å bomme på.", 3, 1},
        {RL_BAD_BARGAIN, "Dårlig handel", "Dobbelt gull, men 30 % flere fiender vil ha deg død.", 3, 2},
        {RL_DEVIL_DIE, "Djevelens terning", "Hver bølge: dobbel skade, halvannen fart eller halvt skinn. Terningen velger.", 3, 1},
        {RL_THORN_CROWN, "Tornekrone", "Fiendene raser, men betaler 60 % mer. Du slår 20 % hardere.", 3, 1},
    };
    return d;
}

const std::vector<EnemyDef>& enemyDefs() {
    static const std::vector<EnemyDef> d = {
        // kind, name, height, bulk, strength, speed, skill, poise, weapons, offhand, armours, chance, gold, threat, minAct
        {AK_PEASANT, "Bonde", 1.72f, .95f, .75f, 2.6f, .15f, .5f, {33, 19, 22, 29, 5, 39, 54}, {53}, {1, 4}, .4f, 3, 1, 1},
        {AK_RAIDER, "Røver", 1.78f, 1.f, .95f, 3.2f, .35f, .7f, {17, 4, 18, 8, 10}, {50, 49}, {5, 6, 7, 9, 2}, .4f, 5, 2, 1},
        {AK_SWORDSMAN, "Sverdmann", 1.8f, 1.f, 1.05f, 3.f, .6f, 1.f, {7, 1, 10, 2, 13}, {50, 49}, {2, 6, 11, 15, 18, 8}, .5f, 7, 3, 1},
        {AK_ARCHER, "Bueskytter", 1.76f, .9f, .9f, 3.f, .5f, .5f, {41, 41, 42, 44}, {}, {5, 2, 9, 8}, .4f, 7, 3, 1},
        {AK_KNIGHT, "Ridder", 1.86f, 1.1f, 1.25f, 2.6f, .8f, 1.8f, {1, 13, 26, 23, 25, 36}, {51}, {20, 21, 22, 23, 24, 25, 19, 13}, .8f, 14, 6, 2},
        {AK_BRUTE, "Rise", 2.2f, 1.5f, 1.9f, 2.3f, .4f, 3.f, {27, 28, 21, 55, 38}, {}, {10, 31, 30, 32}, .45f, 16, 8, 1},
        {AK_FANATIC, "Flagellant", 1.78f, .88f, 1.f, 4.1f, .3f, .6f, {31, 30, 12, 39, 24}, {}, {4}, .3f, 6, 2, 1},
        {AK_SHIELDBEARER, "Skjoldbærer", 1.8f, 1.05f, 1.05f, 2.4f, .65f, 1.4f, {32, 2, 23, 7}, {52, 51, 50}, {11, 12, 16, 18, 13}, .55f, 10, 4, 1},
        {AK_BOSS_BUTCHER, "Mester Rolf, Slakteren", 2.35f, 1.65f, 2.3f, 2.7f, .55f, 5.f, {65}, {}, {37, 38, 39}, 1.f, 70, 30, 1},
        {AK_BOSS_TWINBLADE, "Tvillingen", 1.92f, .95f, 1.7f, 4.4f, .95f, 3.f, {69}, {69}, {7, 9, 36, 30}, 1.f, 110, 45, 2},
        {AK_BOSS_KING, "Kong Ragnvald den Døde", 2.15f, 1.3f, 2.2f, 3.f, .9f, 6.f, {64}, {}, {26, 27, 28, 29, 25}, 1.f, 180, 70, 3},
    };
    return d;
}

const std::vector<ClassDef>& classDefs() {
    static const std::vector<ClassDef> d = {
        // name, desc, weapon, second weapon or shield, armours, arrows
        {"Landsknekt", "Langsverd, vattert jakke og en regning ingen har betalt.", 1, 3, {2, 7, 9}, 0},
        {"Skjoldmøy", "Våpensverd og rundskjold. Står når andre ligger.", 7, 50, {5, 6, 9}, 0},
        {"Skogsmann", "Kortbue og sakskniv. Sier lite, treffer mye.", 41, 4, {5, 8, 9}, 30},
        {"Smed", "Slegge og forkle. Alt kan bankes flatt.", 27, 17, {10, 8}, 0},
        {"Berserk", "Daneøks og ingenting annet. Skjorta er brent.", 20, 17, {}, 0},
        {"Spydkar", "Spyd, skjold og tålmodighet.", 32, 50, {15, 2, 3}, 0},
        {"Tyv", "Kastekniver og en dolk til den som blir igjen.", 46, 3, {5, 8, 9}, 24},
        {"Botsmunk", "Kjedeklubbe, kutte og en lang liste over synder. Dine.", 30, 49, {4, 11}, 0},
        {"Skarpretter", "Bred egg, svart hette. Kommer aldri på besøk privat.", 14, 3, {37, 39}, 0},
        {"Kokk", "Stekepanne, grytelokk, slakterkniv. Middagen er servert.", 54, 53, {10, 1}, 0},
    };
    return d;
}

template <class T> static const T& pick(const std::vector<T>& v, uint16_t id) { return id < v.size() ? v[id] : v[0]; }
const WeaponDef& weaponDef(uint16_t id) { return pick(weaponDefs(), id); }
const ArmorDef& armorDef(uint16_t id) { return pick(armorDefs(), id); }
const RelicDef& relicDef(uint16_t id) { return pick(relicDefs(), id); }
const EnemyDef& enemyDef(ActorKind k) { for (auto& e : enemyDefs()) if (e.kind == k) return e; return enemyDefs()[0]; }
