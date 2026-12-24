#include "ui/font.h"
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>

namespace ui {
namespace {
// Stroke language, coordinates in 1/1000 em, y up:
//  M x y  L x y  H x  V y  Q cx cy x y  C ... x y    path
//  A cx cy rx ry deg0 deg1   elliptic arc as its own stroke
//  D x y   pen dot (diamond)     P k  pen width factor     N deg  pen angle     B d  back to defaults
struct Def { const char* ch; const char* text; const char* black; };
const Def DEFS[] = {
    {"a", "M 95 400 C 160 465 335 480 335 335 V 90 Q 337 40 392 45 M 335 290 C 200 290 85 240 85 140 C 85 10 270 15 335 120",
          "M 60 425 L 145 487 L 235 420 V 115 L 277 65 M 225 300 L 80 222 V 125 L 140 62 L 230 125"},
    {"b", "M 85 715 V 50 M 85 350 C 140 450 385 500 385 245 C 385 10 180 10 85 65", "M 35 765 L 75 715 V 130 L 155 60 L 300 145 V 400 L 220 487 L 90 395"},
    {"c", "M 365 395 C 300 465 80 480 80 240 C 80 5 270 10 370 90", "M 292 405 L 215 487 L 75 400 V 145 L 165 60 L 300 140"},
    {"d", "M 370 715 V 95 Q 372 40 428 45 M 370 390 C 300 465 80 470 80 230 C 80 5 270 5 370 115", "M 110 745 L 305 400 V 145 L 160 60 L 75 145 V 400 L 210 487 L 290 440"},
    {"e", "M 82 252 L 372 262 C 385 495 80 505 80 240 C 80 5 285 10 378 95", "M 80 235 L 292 345 V 420 L 215 487 L 75 400 V 145 L 165 60 L 300 140"},
    {"f", "M 330 690 C 280 735 160 730 160 585 V 32 M 50 440 H 290", "M 330 695 L 255 755 L 130 660 V 50 M 20 475 H 270"},
    {"g", "M 370 390 C 300 465 80 475 80 255 C 80 40 270 30 370 140 M 370 450 V 5 C 370 -205 170 -210 85 -140", "M 225 487 L 75 400 V 185 L 155 100 L 290 180 M 225 487 L 290 440 V -40 L 195 -140 L 60 -75"},
    {"h", "M 85 715 V 32 M 85 330 C 165 480 365 510 365 320 V 32", "M 35 765 L 75 715 V 110 L 112 62 M 90 395 L 215 487 L 305 415 V 115 L 345 65"},
    {"i", "M 45 420 L 100 448 V 90 Q 102 38 160 45 D 98 630", "M 35 478 L 80 425 V 115 L 122 65 P 0.85 M 50 690 L 105 632"},
    {"j", "M 65 420 L 120 448 V -50 C 120 -195 30 -200 -15 -170 D 118 630", "M 45 478 L 90 425 V -40 L 0 -140 P 0.85 M 60 690 L 115 632"},
    {"k", "M 85 715 V 32 M 335 445 L 95 205 M 165 275 L 385 35", "M 35 765 L 75 715 V 110 L 112 62 M 85 300 L 215 487 L 300 420 L 175 290 M 150 290 L 230 265 L 275 110 L 322 65"},
    {"l", "M 95 715 V 90 Q 97 38 160 45", "M 35 765 L 78 715 V 115 L 120 65"},
    {"m", "M 85 448 V 32 M 85 330 C 150 480 330 510 330 320 V 32 M 330 330 C 395 480 575 510 575 320 V 32",
          "M 35 478 L 78 425 V 110 L 112 65 M 90 395 L 215 487 L 300 415 V 110 L 334 65 M 312 395 L 437 487 L 522 415 V 115 L 564 65"},
    {"n", "M 85 448 V 32 M 85 330 C 165 480 365 510 365 320 V 32", "M 35 478 L 78 425 V 110 L 112 65 M 90 395 L 215 487 L 305 415 V 115 L 347 65"},
    {"o", "A 235 240 155 208 90 450", "M 190 487 L 75 400 V 145 L 190 60 L 305 145 V 400 L 190 487"},
    {"p", "M 85 448 V -205 M 85 360 C 140 455 385 500 385 245 C 385 10 180 10 85 65", "M 35 478 L 78 425 V -190 M 90 395 L 220 487 L 300 400 V 145 L 185 60 L 85 120"},
    {"q", "M 375 448 V -205 M 375 390 C 300 465 80 475 80 235 C 80 5 270 5 375 110", "M 290 440 L 215 487 L 75 400 V 145 L 160 60 L 290 140 M 292 480 V -190"},
    {"r", "M 85 448 V 32 M 85 320 C 135 430 215 480 300 435", "M 35 478 L 78 425 V 110 L 118 65 M 90 390 L 195 487 L 270 425"},
    {"s", "M 318 400 C 250 465 90 465 95 355 C 100 235 335 255 335 130 C 335 0 130 10 72 85", "M 285 425 L 210 487 L 85 415 V 335 L 285 220 V 130 L 165 60 L 55 125"},
    {"t", "M 165 590 V 130 C 165 25 245 20 318 70 M 50 440 H 305", "M 115 625 L 125 540 V 125 L 180 62 L 265 120 M 20 475 H 260"},
    {"u", "M 38 425 L 85 448 V 160 C 85 -5 265 -5 352 130 M 352 448 V 90 Q 354 38 410 45", "M 35 478 L 78 425 V 130 L 155 60 L 285 150 M 250 478 L 295 425 V 115 L 337 65"},
    {"v", "M 35 445 L 205 40 L 365 445", "M 35 478 L 78 425 V 135 L 165 60 L 300 160 V 400 L 225 487"},
    {"w", "M 35 445 L 170 40 L 300 430 L 435 40 L 570 445", "M 35 478 L 78 425 V 135 L 150 60 L 285 150 M 250 478 L 295 425 V 135 L 370 60 L 510 160 V 400 L 435 487"},
    {"x", "M 45 445 L 355 35 M 350 445 L 45 35", "M 60 478 L 130 425 L 220 115 L 290 62 M 295 440 L 220 480 L 135 100 L 50 62 M 60 275 H 285"},
    {"y", "M 40 445 L 210 50 M 365 445 L 200 40 C 160 -80 120 -190 30 -175", "M 35 478 L 78 425 V 135 L 155 60 L 285 150 M 245 478 L 292 425 V 60 L 190 -90 L 70 -140"},
    {"z", "M 65 438 H 335 L 60 42 H 350", "M 55 465 H 280 L 80 75 H 300 M 90 270 H 270"},
    {"A", "M 35 32 L 275 675 L 520 32 M 125 235 H 435", "M 40 90 L 130 60 C 210 180 170 560 60 640 L 160 730 C 330 690 390 560 390 420 V 120 L 440 62 M 150 330 H 385"},
    {"B", "M 95 655 V 38 M 95 655 H 240 C 420 655 420 370 240 365 H 95 M 240 365 C 480 365 480 38 240 38 H 95",
          "M 60 640 L 130 690 V 70 M 130 690 L 260 725 L 390 640 V 500 L 255 400 M 180 400 H 260 L 415 300 V 150 L 270 60 L 40 90"},
    {"C", "M 535 575 C 430 710 85 710 85 345 C 85 -25 430 -10 545 115", "M 440 590 L 380 720 L 230 680 C 60 610 70 160 220 90 L 330 60 L 465 160 N 90 P 0.8 M 285 650 V 130"},
    {"D", "M 95 655 V 38 M 95 655 H 230 C 620 655 620 38 230 38 H 95", "M 50 600 L 130 690 L 240 725 C 520 650 520 160 270 60 L 60 100 M 175 690 V 90"},
    {"E", "M 440 652 H 95 V 40 H 455 M 95 355 H 390", "M 430 610 L 360 715 L 220 670 C 80 600 80 180 210 100 L 320 60 L 455 160 M 160 385 L 340 400 L 400 350"},
    {"F", "M 440 652 H 95 V 32 M 95 350 H 385", "M 60 560 L 130 690 L 260 660 L 440 715 M 200 670 V 130 L 140 60 L 40 110 M 130 390 H 390"},
    {"G", "M 545 575 C 430 710 85 710 85 345 C 85 -35 450 -10 545 90 V 300 H 390", "M 455 590 L 380 720 L 230 680 C 60 610 70 160 220 90 L 330 60 L 460 130 V 330 L 400 385 L 330 340 N 90 P 0.8 M 285 650 V 130"},
    {"H", "M 95 675 V 32 M 535 675 V 32 M 95 355 H 535", "M 40 640 L 115 715 L 165 640 V 115 L 100 62 M 200 400 L 290 350 L 380 400 M 365 650 L 430 715 V 115 L 490 62"},
    {"I", "M 100 675 V 32", "M 45 650 L 110 705 L 185 650 M 118 680 V 85 M 50 105 L 118 55 L 190 110"},
    {"J", "M 230 675 V 130 C 230 -20 90 0 30 60", "M 40 620 L 110 700 L 215 660 V 90 L 110 -40 L 20 30"},
    {"K", "M 95 675 V 32 M 475 665 L 105 300 M 220 400 L 535 32", "M 40 640 L 120 715 L 175 640 V 115 L 110 60 M 180 400 L 340 715 L 430 640 L 260 410 M 240 400 L 345 370 L 390 130 L 465 62"},
    {"L", "M 95 675 V 40 H 440", "M 60 600 L 130 690 L 250 725 L 330 640 M 185 690 V 130 L 100 75 M 60 80 L 260 60 L 440 130"},
    {"M", "M 85 32 L 120 665 L 345 120 L 570 665 L 610 32", "M 40 100 L 120 60 C 190 200 170 520 60 640 L 140 720 L 325 630 V 150 M 325 630 L 465 720 L 590 630 V 120 L 640 62"},
    {"N", "M 95 32 V 660 L 530 45 V 675", "M 40 100 L 120 60 C 190 200 180 500 60 640 L 145 720 L 420 100 M 440 90 V 640 L 495 720"},
    {"O", "A 350 345 265 315 90 450", "M 250 715 C 40 640 40 160 240 60 C 490 130 500 600 250 715 N 90 P 0.8 M 262 620 V 160"},
    {"P", "M 95 655 V 32 M 95 655 H 250 C 460 655 460 310 250 310 H 95", "M 50 610 L 130 690 V -20 M 130 690 L 270 725 L 410 630 V 420 L 270 320 L 180 370"},
    {"Q", "A 350 345 265 315 90 450 M 380 160 L 620 -60", "M 250 715 C 40 640 40 160 240 60 C 490 130 500 600 250 715 M 260 130 L 380 60 L 500 -40"},
    {"R", "M 95 655 V 32 M 95 655 H 250 C 445 655 445 345 250 345 H 95 M 255 345 L 485 32", "M 50 610 L 130 690 V 120 L 60 60 M 130 690 L 270 725 L 400 640 V 480 L 260 375 L 180 385 M 260 375 L 375 300 V 120 L 440 60"},
    {"S", "M 400 590 C 320 700 85 700 95 510 C 105 325 420 375 420 190 C 420 0 160 -5 70 115", "M 430 600 L 360 725 L 190 700 L 90 590 L 120 460 L 370 320 L 415 200 L 330 90 L 200 60 L 40 160 "},
    {"T", "M 35 650 H 505 M 270 650 V 32", "M 45 540 V 625 L 145 700 L 290 655 L 470 725 M 270 660 V 140 L 180 60 L 60 125"},
    {"U", "M 90 675 V 250 C 90 -40 520 -40 520 250 V 675", "M 40 640 L 120 715 L 165 640 V 150 L 260 60 L 420 150 M 350 640 L 430 715 V 115 L 485 62"},
    {"V", "M 35 675 L 280 40 L 520 675", "M 40 640 L 120 715 L 175 630 V 160 L 260 60 C 430 150 470 480 390 715 L 320 640"},
    {"W", "M 35 675 L 215 40 L 390 640 L 570 40 L 745 675", "M 40 640 L 110 715 L 160 630 V 150 L 235 60 L 370 160 V 640 L 320 700 M 370 150 L 450 60 C 620 150 650 480 570 715 L 510 640"},
    {"X", "M 55 670 L 490 32 M 480 670 L 45 32", "M 60 640 L 130 715 L 360 120 L 440 62 M 430 660 L 350 700 L 150 110 L 60 62 M 100 385 H 400"},
    {"Y", "M 35 670 L 260 330 L 480 670 M 260 340 V 32", "M 40 640 L 120 715 L 165 630 V 440 L 265 350 L 400 440 M 340 640 L 410 715 V 150 L 280 20 L 120 -30"},
    {"Z", "M 65 650 H 470 L 55 42 H 490", "M 60 590 L 130 690 L 400 680 L 90 90 L 250 80 L 440 60 M 110 385 H 390"},
    {"0", "A 245 345 165 315 90 450", "M 225 700 L 80 600 V 160 L 225 60 L 370 160 V 600 L 225 700"},
    {"1", "M 80 560 L 215 670 V 32", "M 50 560 L 175 690 V 115 L 220 62"},
    {"2", "M 85 545 C 110 700 395 710 385 500 C 375 330 160 190 75 42 H 415", "M 70 560 L 200 700 L 335 610 V 470 L 85 130 M 60 85 L 170 120 L 270 60 L 385 130"},
    {"3", "M 90 600 C 170 710 380 680 370 510 C 365 390 270 360 190 360 C 300 365 405 310 400 190 C 395 0 150 0 65 105", "M 70 600 L 200 700 L 330 620 V 480 L 200 390 L 350 290 V 150 L 200 60 L 50 140"},
    {"4", "M 330 32 V 665 L 55 215 H 440", "M 285 60 V 700 L 60 270 M 50 235 H 400"},
    {"5", "M 390 650 H 130 L 105 370 C 210 440 405 400 400 215 C 395 -5 150 0 65 95", "M 350 670 H 120 V 400 L 230 445 L 355 350 V 160 L 205 60 L 50 140"},
    {"6", "M 375 625 C 220 700 85 510 85 260 C 85 -40 405 -30 405 215 C 405 440 150 440 90 260", "M 320 700 L 80 520 V 150 L 215 60 L 355 150 V 310 L 230 400 L 90 320"},
    {"7", "M 65 648 H 405 C 300 480 200 260 175 32", "M 60 590 L 140 680 H 350 V 600 L 190 330 V 50"},
    {"8", "A 240 505 140 155 90 450 A 240 190 168 165 90 450", "M 215 710 L 90 620 V 500 L 340 300 V 150 L 215 60 L 80 150 V 300 L 330 500 V 620 L 215 710"},
    {"9", "M 100 60 C 270 10 400 200 400 440 C 400 730 85 730 85 490 C 85 270 330 260 398 440", "M 100 60 L 350 230 V 610 L 215 700 L 80 610 V 450 L 200 355 L 340 430"},
    {"Æ", "M 35 32 L 350 652 H 690 M 380 652 V 40 H 700 M 380 355 H 640 M 150 235 H 380", "M 40 90 L 130 60 C 210 180 170 560 60 640 L 160 730 L 370 620 V 120 M 150 330 H 380 M 370 640 L 520 715 L 620 610 M 380 400 L 520 415 L 580 360 M 370 130 L 480 60 L 630 160"},
    {"æ", "M 85 400 C 150 465 320 480 320 325 V 180 M 320 285 C 200 290 80 240 80 140 C 80 5 270 10 330 150 M 322 255 L 600 262 C 610 495 320 505 320 240 C 320 5 520 10 605 95",
          "M 60 425 L 140 487 L 225 420 V 135 M 215 300 L 80 222 V 125 L 140 62 L 225 125 M 225 235 L 437 345 V 420 L 360 487 L 225 395 M 225 145 L 315 60 L 445 140"},
    {"Ø", "A 350 345 265 315 90 450 P 0.6 M 110 -20 L 590 710", "M 250 715 C 40 640 40 160 240 60 C 490 130 500 600 250 715 P 0.6 M 40 -20 L 450 790"},
    {"ø", "A 235 240 155 208 90 450 P 0.6 M 70 -5 L 400 485", "M 190 487 L 75 400 V 145 L 190 60 L 305 145 V 400 L 190 487 P 0.6 M 50 0 L 330 550"},
    {".", "D 60 50", "P 0.9 M 40 88 L 95 32"},
    {",", "D 70 50 P 0.7 M 95 40 L 45 -85", "P 0.9 M 40 88 L 95 32 L 45 -95"},
    {":", "D 60 50 D 60 385", "P 0.9 M 40 88 L 95 32 M 40 430 L 95 374"},
    {";", "D 70 50 P 0.7 M 95 40 L 45 -85 B 0 D 70 385", "P 0.9 M 40 88 L 95 32 L 45 -95 M 40 430 L 95 374"},
    {"!", "M 70 690 L 72 205 D 70 50", "M 45 740 L 95 690 L 80 240 P 0.9 M 50 88 L 105 32"},
    {"?", "M 65 590 C 110 710 330 700 320 540 C 310 400 180 390 180 205 D 178 50", "M 50 600 L 170 710 L 300 620 V 500 L 180 380 V 240 P 0.9 M 150 88 L 205 32"},
    {"-", "M 60 240 H 260", "M 50 290 L 130 250 H 210"},
    {"–", "M 60 240 H 430", "M 50 270 H 380"},
    {"—", "M 60 240 H 720", "M 50 270 H 680"},
    {"'", "P 0.8 M 60 715 L 50 540", "P 0.8 M 55 745 L 45 570"},
    {"’", "P 0.8 M 80 700 Q 90 620 40 540", "P 0.8 M 40 745 L 95 690 L 45 570"},
    {"\"", "P 0.8 M 60 715 L 50 540 M 180 715 L 170 540", "P 0.8 M 55 745 L 45 570 M 195 745 L 185 570"},
    {"“", "P 0.8 M 90 715 Q 40 640 60 550 M 210 715 Q 160 640 180 550", "P 0.8 M 95 745 L 40 650 L 95 590 M 235 745 L 180 650 L 235 590"},
    {"”", "P 0.8 M 80 700 Q 90 620 40 540 M 200 700 Q 210 620 160 540", "P 0.8 M 40 745 L 95 690 L 45 570 M 180 745 L 235 690 L 185 570"},
    {"«", "P 0.8 M 210 400 L 70 240 L 210 80 M 370 400 L 230 240 L 370 80", "P 0.7 M 190 420 L 60 270 L 190 120 M 350 420 L 220 270 L 350 120"},
    {"»", "P 0.8 M 70 400 L 210 240 L 70 80 M 230 400 L 370 240 L 230 80", "P 0.7 M 60 420 L 190 270 L 60 120 M 220 420 L 350 270 L 220 120"},
    {"(", "M 230 740 C 60 560 60 100 230 -110", "P 0.8 M 220 760 L 90 600 V 60 L 220 -110"},
    {")", "M 60 740 C 230 560 230 100 60 -110", "P 0.8 M 60 760 L 190 600 V 60 L 60 -110"},
    {"[", "P 0.8 M 230 720 H 90 V -100 H 230", "P 0.8 M 230 740 H 90 V -100 H 230"},
    {"]", "P 0.8 M 60 720 H 200 V -100 H 60", "P 0.8 M 60 740 H 200 V -100 H 60"},
    {"/", "P 0.8 M 40 -60 L 340 740", "P 0.7 M 40 -60 L 340 760"},
    {"\\", "P 0.8 M 40 740 L 340 -60", "P 0.7 M 40 760 L 340 -60"},
    {"|", "P 0.8 M 70 760 V -150", "P 0.7 M 70 760 V -150"},
    {"_", "M 40 -80 H 440", "M 40 -80 H 440"},
    {"+", "M 60 280 H 430 M 245 95 V 465", "P 0.8 M 50 290 H 390 M 220 120 V 460"},
    {"=", "M 60 360 H 430 M 60 190 H 430", "P 0.8 M 50 370 H 390 M 50 190 H 390"},
    {"<", "M 400 470 L 80 280 L 400 90", "P 0.8 M 350 480 L 70 290 L 350 100"},
    {">", "M 80 470 L 400 280 L 80 90", "P 0.8 M 70 480 L 350 290 L 70 100"},
    {"*", "P 0.8 M 180 700 V 440 M 65 635 L 295 505 M 295 635 L 65 505", "P 0.7 M 180 740 V 460 M 60 670 L 300 530 M 300 670 L 60 530"},
    {"%", "A 160 510 95 145 90 450 A 510 150 95 145 90 450 P 0.8 M 520 690 L 150 -10", "P 0.7 M 150 700 L 70 620 V 510 L 150 430 L 230 510 V 620 L 150 700 M 450 310 L 370 230 V 130 L 450 50 L 530 130 V 230 L 450 310 M 480 720 L 110 20"},
    {"&", "M 560 330 C 500 100 380 10 240 15 C 30 25 30 270 180 350 C 330 430 380 500 350 590 C 310 700 140 680 160 530 C 180 400 400 170 570 32",
          "M 440 330 L 300 90 L 200 60 L 70 150 V 270 L 290 480 V 620 L 200 710 L 110 620 V 520 L 380 130 L 470 62"},
    {"#", "P 0.8 M 180 690 L 110 20 M 370 690 L 300 20 M 50 470 H 450 M 40 240 H 430", "P 0.7 M 180 690 L 110 20 M 370 690 L 300 20 M 50 470 H 450 M 40 240 H 430"},
    {"@", "A 400 270 330 340 -50 300 P 0.8 A 390 270 130 155 0 360 M 530 420 V 200 C 530 90 680 100 725 260", "P 0.6 A 400 300 330 340 -50 300 A 390 300 130 155 0 360 M 530 450 V 200 L 620 140 L 725 260"},
    {"§", "P 0.9 M 320 610 C 270 700 110 690 115 580 C 120 450 350 440 350 300 C 350 200 250 170 200 180 M 230 480 C 100 470 70 390 75 340 C 80 210 320 200 315 60 C 310 -60 130 -60 80 20",
          "P 0.7 M 320 620 L 220 700 L 110 610 L 340 370 L 220 230 M 220 470 L 70 330 L 310 90 L 210 0 L 80 70"},
    {"°", "P 0.7 A 140 590 85 90 90 450", "P 0.6 A 140 620 85 90 90 450"},
    {"·", "D 60 250", "P 0.9 M 40 298 L 95 242"},
    {"•", "P 1.9 D 80 250", "P 1.4 M 50 320 L 130 235"},
    {"…", "D 60 50 D 250 50 D 440 50", "P 0.9 M 40 88 L 95 32 M 240 88 L 295 32 M 440 88 L 495 32"},
    {"×", "M 80 430 L 370 130 M 370 430 L 80 130", "P 0.8 M 70 440 L 340 140 M 340 440 L 70 140"},
    {"½", "P 0.75 M 60 590 L 160 680 V 350 M 520 700 L 130 -10 M 370 270 C 390 360 560 350 550 250 C 540 170 420 90 370 10 H 580", "P 0.6 M 60 590 L 160 690 V 350 M 520 710 L 130 0 M 380 270 L 460 340 L 550 270 V 220 L 370 40 H 580"},
    {"→", "M 50 250 H 560 M 400 400 L 570 250 L 400 100", "P 0.8 M 50 270 H 540 M 390 420 L 550 270 L 390 120"},
    {"←", "M 90 250 H 600 M 250 400 L 80 250 L 250 100", "P 0.8 M 90 270 H 580 M 240 420 L 80 270 L 240 120"},
    {"↑", "M 230 30 V 620 M 70 460 L 230 640 L 390 460", "P 0.8 M 230 50 V 640 M 70 480 L 230 660 L 390 480"},
    {"↓", "M 230 640 V 50 M 70 210 L 230 30 L 390 210", "P 0.8 M 230 660 V 70 M 70 230 L 230 50 L 390 230"},
    {"†", "M 200 720 V 32 M 60 520 H 340", "P 0.8 M 180 760 V 30 M 40 540 H 320"},
    {"~", "M 60 220 C 160 350 270 130 390 260", "P 0.8 M 50 250 L 140 330 L 260 230 L 360 310"},
    {"$", "P 0.9 M 370 560 C 310 670 90 660 95 510 C 100 350 385 370 385 200 C 385 30 150 20 65 130 M 230 740 V -40", "P 0.8 M 370 590 L 220 690 L 90 580 L 360 270 L 340 130 L 210 60 L 50 150 M 220 770 V -20"},
    {"€", "M 480 580 C 400 700 150 700 150 345 C 150 -20 400 -10 490 105 M 40 410 H 400 M 40 280 H 380", "P 0.8 M 430 600 L 330 690 L 150 560 V 180 L 330 60 L 440 150 M 40 430 H 360 M 40 310 H 340"},
};
// Accented letters: base + mark. Marks are centred over the letter. 0 ring 1 dots 2 acute 3 grave 4 circumflex 5 tilde 6 cedilla
struct Comp { const char* ch; char base; int mark; };
const Comp COMPS[] = {{"å", 'a', 0}, {"Å", 'A', 0}, {"ä", 'a', 1}, {"Ä", 'A', 1}, {"ö", 'o', 1}, {"Ö", 'O', 1}, {"ü", 'u', 1}, {"Ü", 'U', 1}, {"ë", 'e', 1},
    {"é", 'e', 2}, {"É", 'E', 2}, {"á", 'a', 2}, {"ó", 'o', 2}, {"ú", 'u', 2}, {"è", 'e', 3}, {"à", 'a', 3}, {"ò", 'o', 3}, {"ê", 'e', 4}, {"â", 'a', 4}, {"ô", 'o', 4}, {"ñ", 'n', 5}, {"ç", 'c', 6}};

struct Pen { float ang, w, t; };
const Pen PENS[FACE_COUNT] = {{29 * DEG2RAD, 94, 30}, {29 * DEG2RAD, 138, 42}, {36 * DEG2RAD, 84, 26}, {41 * DEG2RAD, 158, 24}};

Path strokes(const char* s, Pen base) {
    Path out; Pen pen = base; Pts cur;
    auto flush = [&] { if (cur.size() > 1) out.nib(cur, pen.ang, pen.w, pen.t); cur.clear(); };
    auto num = [&] { while (*s == ' ') s++; char* e; float v = strtof(s, &e); s = e; return v; };
    V2 at{};
    while (*s) {
        while (*s == ' ') s++;
        char c = *s; if (!c) break; s++;
        switch (c) {
            case 'M': flush(); at.x = num(); at.y = num(); cur = {at}; break;
            case 'L': at.x = num(); at.y = num(); cur.push_back(at); break;
            case 'H': at.x = num(); cur.push_back(at); break;
            case 'V': at.y = num(); cur.push_back(at); break;
            case 'Q': { V2 q{num(), 0}; q.y = num(); V2 e{num(), 0}; e.y = num(); Pts b = bezier(at, Vector2Lerp(at, q, 2 / 3.f), Vector2Lerp(e, q, 2 / 3.f), e, 10); cur.insert(cur.end(), b.begin() + 1, b.end()); at = e; break; }
            case 'C': { V2 q{num(), 0}; q.y = num(); V2 r{num(), 0}; r.y = num(); V2 e{num(), 0}; e.y = num(); Pts b = bezier(at, q, r, e, 20); cur.insert(cur.end(), b.begin() + 1, b.end()); at = e; break; }
            case 'A': { flush(); V2 o{num(), 0}; o.y = num(); float rx = num(), ry = num(), a = num(), b = num(); cur = arc(o, rx, ry, a, b, 40); flush(); break; }
            case 'D': { flush(); at.x = num(); at.y = num(); float k = pen.w * .22f; cur = {{at.x - k, at.y + k}, {at.x + k, at.y - k}}; flush(); break; }
            case 'P': { flush(); float k = num(); pen.w = base.w * k; pen.t = base.t * (k > 1 ? k : 1); break; }
            case 'N': flush(); pen.ang = num() * DEG2RAD; break;
            case 'B': flush(); num(); pen = base; break;
        }
    }
    flush();
    return out;
}
constexpr int BANDS = 20;             // y from -200 to 800
struct Glyph { char32_t ch; Path p[FACE_COUNT]; float w[FACE_COUNT]{}; float l[FACE_COUNT][BANDS], r[FACE_COUNT][BANDS]; };
struct Db {
    std::vector<Glyph> g; std::map<char32_t, int> idx;
    std::vector<int16_t> gap[FACE_COUNT];
    Db() {
        auto put = [&](const char* ch, Path (&p)[FACE_COUNT]) {
            Glyph q; q.ch = utf8(ch)[0];
            for (int f = 0; f < FACE_COUNT; f++) { q.p[f] = std::move(p[f]); finish(q, f); }
            idx[q.ch] = (int)g.size(); g.push_back(std::move(q));
        };
        for (auto& d : DEFS) {
            Path p[FACE_COUNT];
            for (int f = 0; f < FACE_COUNT; f++) p[f] = strokes(f == F_BLACK ? d.black : d.text, PENS[f]);
            put(d.ch, p);
        }
        for (auto& c : COMPS) {
            Path p[FACE_COUNT];
            for (int f = 0; f < FACE_COUNT; f++) {
                const Glyph& b = g[idx[(char32_t)c.base]];
                p[f] = b.p[f]; if (f == F_ITALIC) p[f] = strokes(DEFS[&b - &g[0]].text, PENS[f]);
                V2 lo, hi; p[f].bounds(lo, hi);
                bool cap = c.base < 'a';
                float x = (lo.x + hi.x) / 2 - (f == F_BLACK && !cap ? 10 : 0), y = hi.y, k = PENS[f].w / 94 * (f == F_BLACK ? .62f : 1);
                Pen q = PENS[f]; q.w *= f == F_BLACK ? .55f : .72f;
                switch (c.mark) {
                    case 0: p[f].nib(arc({x, y + 78 + 12 * k}, 62 + 10 * k, 62 + 8 * k, 0, 360, 24), q.ang, q.w * .72f, q.t); break;
                    case 1: for (float s : {-1.f, 1.f}) { V2 o{x + s * 88, y + 95}; p[f].nib({{o.x - 16, o.y + 16}, {o.x + 16, o.y - 16}}, q.ang, q.w, q.t); } break;
                    case 2: p[f].nib({{x - 30, y + 50}, {x + 60, y + 150}}, q.ang - .8f, q.w * .8f, q.t); break;
                    case 3: p[f].nib({{x + 30, y + 50}, {x - 60, y + 150}}, q.ang, q.w * .8f, q.t); break;
                    case 4: p[f].nib({{x - 85, y + 45}, {x, y + 135}, {x + 85, y + 45}}, q.ang, q.w * .8f, q.t); break;
                    case 5: p[f].nib(bezier({x - 100, y + 60}, {x - 40, y + 170}, {x + 40, y + 10}, {x + 100, y + 110}), q.ang, q.w * .8f, q.t); break;
                    default: p[f].nib({{x + 5, 20}, {x + 40, -90}, {x - 60, -140}}, q.ang, q.w * .8f, q.t);
                }
            }
            put(c.ch, p);
        }
        const size_t n = g.size();
        for (int f = 0; f < FACE_COUNT; f++) gap[f].assign(n * n, INT16_MIN);
    }
    // Move the ink to x = 0 and measure how far it stays from its own left/right edge at every height.
    void finish(Glyph& q, int f) {
        if (f == F_ITALIC) for (auto& c : q.p[f].c) for (auto& v : c) v = {v.x * .93f + v.y * .19f, v.y};
        V2 lo, hi; q.p[f].bounds(lo, hi);
        for (auto& c : q.p[f].c) for (auto& v : c) v.x -= lo.x;
        q.w[f] = hi.x - lo.x;
        float shear = f == F_ITALIC ? .19f : 0;
        for (int b = 0; b < BANDS; b++) { q.l[f][b] = 1e9f; q.r[f][b] = 1e9f; }
        for (auto& c : q.p[f].c) for (size_t k = 0; k < c.size(); k++) {
            V2 a = c[k], e = c[(k + 1) % c.size()];
            int n = 1 + (int)(fabsf(e.y - a.y) / 12);
            for (int i = 0; i <= n; i++) {
                V2 v = Vector2Lerp(a, e, (float)i / n); int b = std::clamp((int)((v.y + 200) / 50), 0, BANDS - 1);
                float s = (v.y - 250) * shear;
                q.l[f][b] = std::min(q.l[f][b], v.x - s); q.r[f][b] = std::min(q.r[f][b], q.w[f] - v.x + s);
            }
        }
    }
};
const Db& db() { static Db d; return d; }
}  // namespace

std::u32string utf8(const std::string& s) {
    std::u32string o;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = (uint8_t)s[i]; int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size()) { i++; continue; }          // skip bytes of a truncated name
        char32_t v = n == 1 ? c : c & (0xFF >> (n + 1));
        bool ok = true;
        for (int k = 1; k < n; k++) { uint8_t d = (uint8_t)s[i + k]; ok &= (d >> 6) == 2; v = v << 6 | (d & 63); }
        if (!ok) { i++; continue; }
        o.push_back(v == 0xA0 ? U' ' : v); i += n;
    }
    return o;
}
std::string utf8enc(char32_t c) {
    std::string o;
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    return o;
}
std::string upper(const std::string& s) {
    std::string o;
    for (char32_t c : utf8(s)) { if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) c -= 32; o += utf8enc(c); }
    return o;
}
int glyphIndex(char32_t c) { auto& m = db().idx; auto i = m.find(c); return i == m.end() ? -1 : i->second; }
int glyphCount() { return (int)db().g.size(); }
char32_t glyphChar(int i) { return db().g[i].ch; }
const Path& glyphPath(Face f, int g) { return db().g[g].p[f]; }
float glyphWidth(Face f, int g) { return g < 0 ? 400 : db().g[g].w[f]; }
float spaceWidth(Face f) { return f == F_BLACK ? 250.f : f == F_BOLD ? 235.f : 225.f; }
float glyphGap(Face f, int a, int b) {
    if (a < 0 || b < 0) return 80;
    Db& d = const_cast<Db&>(db()); int16_t& c = d.gap[f][a * d.g.size() + b];
    if (c != INT16_MIN) return c;
    const Glyph &A = d.g[a], &B = d.g[b];
    // The white area between the letters should look equal, and no two strokes may touch.
    const float want = f == F_BLACK ? 112.f : f == F_BOLD ? 112.f : 118.f, touch = f == F_BLACK ? 48.f : 56.f, deep = 110;
    float sum = 0, n = 0, least = 1e9f;
    for (int k = 0; k < BANDS; k++) {
        float r = A.r[f][k], l = B.l[f][k];
        for (int j = std::max(0, k - 1); j <= std::min(BANDS - 1, k + 1); j++) least = std::min(least, r + B.l[f][j]);
        if (r > 1e8f && l > 1e8f) continue;
        float w = k >= 4 && k <= 14 ? 1.f : .25f;
        sum += w * (std::min(r, deep) + std::min(l, deep)); n += w;
    }
    float g = std::max(want - (n ? sum / n : 0), touch - least);
    auto digit = [](char32_t c) { return c >= '0' && c <= '9'; };
    if (digit(A.ch) && digit(B.ch)) g = std::max(g, 60.f);
    if ((digit(A.ch) && (B.ch == '.' || B.ch == ':')) || (digit(B.ch) && (A.ch == '.' || A.ch == ':'))) g = std::max(g, 48.f);   // addresses
    return c = (int16_t)std::clamp(g, -260.f, 160.f);
}
std::vector<Placed> layout(Face f, float size, const std::string& s, float* width) {
    std::vector<Placed> o; float x = 0, k = size / 1000; int prev = -2;
    for (char32_t c : utf8(s)) {
        if (c == ' ' || c == '\n' || c == '\t') { if (prev != -2) x += 70 * k; x += spaceWidth(f) * k; prev = -2; continue; }
        int g = glyphIndex(c);
        if (prev != -2) x += glyphGap(f, prev, g) * k;
        o.push_back({g, x}); x += glyphWidth(f, g) * k; prev = g;
    }
    if (width) *width = x;
    return o;
}
float measure(Face f, float size, const std::string& s) { float w; layout(f, size, s, &w); return w; }
std::vector<std::string> wrap(Face f, float size, const std::string& s, float width) {
    std::vector<std::string> out; std::string line, word;
    auto word_ = [&] {
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (line.empty() || measure(f, size, t) <= width) line = t; else { out.push_back(line); line = word; }
        word.clear();
    };
    for (char c : s) {
        if (c == ' ') word_();
        else if (c == '\n') { word_(); out.push_back(line); line.clear(); }
        else word += c;
    }
    word_(); if (!line.empty()) out.push_back(line);
    return out;
}
}  // namespace ui
