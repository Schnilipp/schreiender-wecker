// AUTO-GENERIERT von tools/make_dial.py - nicht von Hand aendern
#pragma once

#define DIAL_CX 180
#define DIAL_CY 180

#define EYE_W 34
#define EYE_H 20
#define EYE_L_X 130
#define EYE_L_Y 104
#define EYE_R_X 196
#define EYE_R_Y 104

#define MOUTH_X0 163
#define MOUTH_X1 197
#define MOUTH_TOP 192
#define MOUTH_BOTTOM_CLOSED 234
#define MOUTH_BOTTOM_OPEN 276
#define MOUTH_REG_X0 156
#define MOUTH_REG_Y0 186
#define MOUTH_REG_X1 204
#define MOUTH_REG_Y1 284

#define COL_WHITE 0xF79D
#define COL_RED 0xC8E4
#define COL_OUTLINE 0x0861
#define COL_LID 0x73AF
#define COL_SLATE_DARK 0x2146

struct GearDef { int16_t cx, cy, r; uint8_t teeth; uint16_t color; int8_t dir; };
#define GEAR_COUNT 4
static const GearDef GEAR_DEFS[GEAR_COUNT] = {
  {262, 238, 30, 10, 0x9D15, 1},
  {289, 204, 17, 7, 0x73AF, -1},
  {112, 262, 23, 8, 0x73AF, -1},
  {139, 286, 14, 6, 0x9D15, 1},
};
