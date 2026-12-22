// Pip, the cloud buddy, on a Waveshare ESP32-S3-Touch-LCD-1.28 round watch.
// Pip's mood comes from the Claude Code status line on your PC (a UDP packet "mood|saying").
// With no news from the PC for a few minutes, Pip floats on its own and shows the clock.
//
// Library needed: "GFX Library for Arduino" (by moononournation), from the Arduino Library Manager.

#include <WiFi.h>
#include <WiFiUdp.h>
#include <time.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Preferences.h>
#include "config.h"
#include "pip_types.h"
#include "detect.h"   // Pip's gadget detector (signature tables from SquachWatch-CYD, GPL-3.0)
#include "festive.h"   // holidays and outfits, generated from pip-festive.json by make-watch-festive.ps1

// ---------- display ----------
Arduino_DataBus *bus   = new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCK, PIN_LCD_MOSI, PIN_LCD_MISO);
Arduino_GFX     *panel = new Arduino_GC9A01(bus, PIN_LCD_RST, 0 /* rotation */, true /* IPS */);
Arduino_Canvas  *gfx   = new Arduino_Canvas(240, 240, panel);   // draw off-screen, then flush: no flicker

constexpr uint16_t C(uint32_t h) {
  return (uint16_t)((((h >> 16) & 0xF8) << 8) | (((h >> 8) & 0xFC) << 3) | ((h & 0xFF) >> 3));
}

// ---------- Pip's pixel grid ----------
// 32 x 26 grid of 6-pixel blocks = 192 x 156, centered on the 240 x 240 round screen.
const int P = 6, GW = 32, GH = 26, OX = 5, OY = 4, X0 = 24, Y0 = 40;
bool M[16][22];   // cloud body mask, built from overlapping circles

const uint16_t DARK = C(0x2b5d46);
const uint16_t SKIN_NORMAL[3] = {C(0x6cc79a), C(0x4fa87e), C(0x93dcb7)};   // body, edge, highlight
const uint16_t SKIN_RAIN[3]   = {C(0x86b7b4), C(0x628f8d), C(0xa8d0cd)};
const uint16_t SKIN_STORM[3]  = {C(0x5e7f78), C(0x435e58), C(0x7a9a92)};
const uint16_t YELLOW = C(0xf5c842), ORANGE = C(0xf2a541), PALE = C(0xfff2a8);
const uint16_t DROP = C(0x5aa7e8), DROP2 = C(0x8cc4f0), PINK = C(0xe87c8a);
const uint16_t RAINBOW[6] = {C(0xe8605a), C(0xf2a541), C(0xf5d547), C(0x66bb6a), C(0x4fa3e0), C(0x8f6bd6)};


const Pt EYE_N[]     = {{7,9},{8,9},{7,10},{8,10},{13,9},{14,9},{13,10},{14,10}};
const Pt EYE_BLINK[] = {{7,10},{8,10},{13,10},{14,10}};
const Pt EYE_WINK[]  = {{7,9},{8,9},{7,10},{8,10},{13,10},{14,10}};
const Pt EYE_HAPPY[] = {{7,9},{8,9},{6,10},{9,10},{13,9},{14,9},{12,10},{15,10}};
const Pt EYE_XX[]    = {{7,8},{8,9},{7,10},{14,8},{13,9},{14,10}};
const Pt M_FLAT[]    = {{10,12},{11,12},{12,12}};
const Pt M_SMILE[]   = {{9,11},{13,11},{10,12},{11,12},{12,12}};
const Pt M_OPEN[]    = {{10,12},{11,12},{12,12},{10,13},{12,13}};
const Pt M_FROWN[]   = {{10,12},{11,12},{12,12},{9,13},{13,13}};
const Pt M_TINY[]    = {{11,12}};
const Pt FEET[]      = {{7,15},{8,15},{13,15},{14,15}};
const Pt BOLT[]      = {{0,0},{-1,1},{-2,2},{-1,2},{0,2},{-1,3},{-2,4},{-3,5}};
const Pt SPARK[]     = {{0,-1},{-1,0},{0,0},{1,0},{0,1}};

const char *GLYPH_Z[] = {"###", ".#.", "###"};
const char *GLYPH_Q[] = {".##.", "#..#", "..#.", ".#..", "....", ".#.."};


// security alert: determined brows, growling teeth, rumble marks and a shield
const Pt BROWS[]       = {{6,7},{7,7},{8,8},{13,8},{14,7},{15,7}};
const Pt GROWL_MOUTH[] = {{9,12},{10,12},{11,12},{12,12},{13,12},{9,13},{10,13},{11,13},{12,13},{13,13}};
const Pt GROWL_TEETH[] = {{10,12},{12,12},{11,13},{9,13},{13,13}};
const Pt RUMBLE_A[]    = {{2,8},{3,9},{2,10},{29,16},{30,17},{29,18}};
const Pt RUMBLE_B[]    = {{3,8},{2,9},{3,10},{30,16},{29,17},{30,18}};
const char *GLYPH_SHIELD[] = {"#####", "#o!o#", "#o!o#", "#ooo#", ".#!#.", "..#.."};
const Mood IDLE_CYCLE[] = {IDLE, CURIOUS, WINK, DRIFT, BLINK};
const char *IDLE_SAYS[] = {"hi! just floating", "what are we making?", "*wink*", "drifting by", "*blink*"};

void buildMask() {
  const float c[5][3] = {{11, 9, 6.2f}, {5.5f, 11, 4.3f}, {16.5f, 11, 4.3f}, {14, 6, 4.2f}, {8, 6.5f, 3.6f}};
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 22; x++) {
      bool in = false;
      if (y <= 14)
        for (int k = 0; k < 5; k++) {
          float dx = x + 0.5f - c[k][0], dy = y + 0.5f - c[k][1];
          if (dx * dx + dy * dy <= c[k][2] * c[k][2]) in = true;
        }
      M[y][x] = in;
    }
}
bool inM(int x, int y) { return y >= 0 && y < 16 && x >= 0 && x < 22 && M[y][x]; }

void px(int x, int y, uint16_t c) {
  if (x < 0 || y < 0 || x >= GW || y >= GH) return;
  gfx->fillRect(X0 + x * P, Y0 + y * P, P, P, c);
}
void shape(Shape s, int ox, int oy, uint16_t c) { for (int i = 0; i < s.n; i++) px(s.p[i].x + ox, s.p[i].y + oy, c); }
void glyph(const char **g, int rows, int x, int y, uint16_t c) {
  for (int j = 0; j < rows; j++)
    for (int i = 0; g[j][i]; i++)
      if (g[j][i] == '#') px(x + i, y + j, c);
}

// ---------- weather sky behind Pip (fills the whole round screen) ----------
// Grid cells that cover the 240 x 240 screen: x -4..35, y -7..33. Row 23 is the horizon.
const int SX0 = -4, SX1 = 36, SY0 = -7, SY1 = 34, HORIZON = 23;
struct Scene { uint32_t sky[3]; uint32_t ground[3]; };
const Scene SC_DAY     = {{0x9fd8f5, 0xb8e3f8, 0xd2eef9}, {0x7cc46b, 0x5aa64f, 0x4a8f42}};
const Scene SC_SUNNY   = {{0x7fcbf5, 0xa6dcf8, 0xffe8a3}, {0x86cf6f, 0x5aa64f, 0x4a8f42}};
const Scene SC_NIGHT   = {{0x1d2747, 0x26315a, 0x313d6b}, {0x2f5a43, 0x24402f, 0x1c3326}};
const Scene SC_RAIN    = {{0x76838f, 0x8a96a1, 0x9fa9b3}, {0x6c8a74, 0x5f7d68, 0x4e6a57}};
const Scene SC_STORM   = {{0x343b4e, 0x3f475b, 0x4b5468}, {0x4a5f52, 0x3d5246, 0x30443a}};
const Scene SC_FLASH   = {{0x6e7790, 0x7b849c, 0x8891a8}, {0x5d7566, 0x4f6658, 0x40564a}};
const Scene SC_RAINBOW = {{0xa9dcf2, 0xc6e8f5, 0xe3f3f8}, {0x7cc46b, 0x5aa64f, 0x4a8f42}};
const Scene SC_ALERT   = {{0x4a2238, 0x6b2d3f, 0x8f3d45}, {0x5a4a3a, 0x463a30, 0x372d25}};
const Scene SC_ALERT2  = {{0x5a2a42, 0x7d3548, 0xa3474d}, {0x5a4a3a, 0x463a30, 0x372d25}};
const char *GLYPH_CLOUDLET[] = {".###.", "#####"};
const char *GLYPH_MOON[] = {".##", "#..", "#..", ".##"};
const Pt STARS[] = {{9,3},{14,1},{19,4},{28,2},{30,8},{6,8},{12,10},{23,9},{3,13},{29,14},{8,-3},{17,-5},{25,-2},{33,4},{-2,6},{21,-4}};

void cellsAny(int x, int y, int w, int h, uint16_t c) { gfx->fillRect(X0 + x * P, Y0 + y * P, w * P, h * P, c); }
void pxAny(int x, int y, uint16_t c) { gfx->fillRect(X0 + x * P, Y0 + y * P, P, P, c); }
void glyphAny(const char **g, int rows, int x, int y, uint16_t c) {
  for (int j = 0; j < rows; j++)
    for (int i = 0; g[j][i]; i++)
      if (g[j][i] == '#') pxAny(x + i, y + j, c);
}

// today's festive event (or nullptr), set in render()
const FestiveEvent *gFest = nullptr;
bool calmMood(Mood m) { return m == IDLE || m == BLINK || m == WINK || m == CURIOUS || m == DRIFT || m == SUNNY || m == BIG; }
const Scene SC_FNIGHT = {{0x1d2747, 0x26315a, 0x313d6b}, {0x2f5a43, 0x24402f, 0x1c3326}};   // festive night: stars, no moon

void drawSky(Mood m, uint32_t f) {
  const Scene *s = &SC_DAY;
  if (m == SUNNY || m == BIG) s = &SC_SUNNY;
  if (m == SLEEPY) s = &SC_NIGHT;
  if (m == RAIN) s = &SC_RAIN;
  if (m == STORM) s = (f % 9 == 0) ? &SC_FLASH : &SC_STORM;
  if (m == RAINBOW_MOOD) s = &SC_RAINBOW;
  if (m == GUARD) s = (f % 4 == 0) ? &SC_ALERT2 : &SC_ALERT;
  if (gFest && calmMood(m)) s = gFest->sky == 2 ? &SC_FNIGHT : gFest->sky == 1 ? &SC_SUNNY : &SC_DAY;

  int skyRows = HORIZON - SY0, band = (skyRows + 2) / 3;
  for (int i = 0; i < 3; i++) {
    int y = SY0 + i * band, h = min(band, HORIZON - y);
    if (h > 0) cellsAny(SX0, y, SX1 - SX0, h, C(s->sky[i]));
  }
  cellsAny(SX0, HORIZON, SX1 - SX0, 1, C(s->ground[0]));
  cellsAny(SX0, HORIZON + 1, SX1 - SX0, SY1 - HORIZON - 1, C(s->ground[1]));
  const int tufts[] = {-2, 2, 9, 17, 25, 30, 34};
  for (int x : tufts) { pxAny(x, HORIZON - 1, C(s->ground[0])); pxAny(x + 1, HORIZON + 2, C(s->ground[2])); pxAny(x + 3, HORIZON + 6, C(s->ground[2])); }

  bool clear = (s == &SC_DAY || s == &SC_SUNNY || s == &SC_RAINBOW);
  if (clear) {   // little clouds drifting across
    glyphAny(GLYPH_CLOUDLET, 2, (int)((f / 4 + 3) % 46) - 10, -3, C(0xf4fbff));
    glyphAny(GLYPH_CLOUDLET, 2, (int)((f / 6 + 22) % 46) - 10, 8, C(0xeaf6fb));
  }
  if (s == &SC_NIGHT || s == &SC_FNIGHT) {
    if (s == &SC_NIGHT) glyphAny(GLYPH_MOON, 4, 2, -2, C(0xf3efd0));
    for (unsigned i = 0; i < sizeof(STARS) / sizeof(STARS[0]); i++)
      if ((f + i) % 5 != 0) pxAny(STARS[i].x, STARS[i].y, C(0xfff6c8));
  }
  if (s == &SC_RAIN || s == &SC_STORM || s == &SC_FLASH) {   // background rain and puddles
    uint16_t streak = C(s == &SC_RAIN ? 0xb5c0ca : 0x8a93a8);
    for (int i = 0, x = SX0 + 1; x < SX1; i++, x += 4) {
      int y = SY0 + (int)((f * 3 + i * 7) % skyRows);
      pxAny(x, y, streak); pxAny(x, y + 1, streak);
    }
    uint16_t pud = C(0x8fb3c9);
    cellsAny(4, HORIZON + 1, 5, 1, pud); cellsAny(21, HORIZON + 1, 6, 1, pud); cellsAny(10, HORIZON + 4, 7, 1, pud);
    if (f % 2) { pxAny(3, HORIZON, pud); pxAny(27, HORIZON, pud); } else { pxAny(9, HORIZON, pud); pxAny(20, HORIZON, pud); }
  }
}

// festive effects behind Pip: drifting confetti/snow, or twinkles
const int8_t TWINKLES[][2] = {{3,3},{9,1},{27,2},{29,8},{2,12},{30,15},{24,0},{6,6},{28,20},{1,19},{15,0},{20,2}};
void drawFestiveBack(const FestiveEvent *e, uint32_t f) {
  if (!e->nFx) return;
  if (e->effect == 1)
    for (int i = 0; i < 11; i++) px(1 + i * 3, (int)((f * 2 + i * 7) % GH), C(e->fx[(i + f / 3) % e->nFx]));
  if (e->effect == 2)
    for (int i = 0; i < 12; i++) {
      uint16_t c = C(e->fx[i % e->nFx]);
      if ((f + i) % 3 != 0) px(TWINKLES[i][0], TWINKLES[i][1], c);
      if ((f + i) % 4 == 0) shape(SHAPE(SPARK), TWINKLES[i][0], TWINKLES[i][1], c);
    }
}
// outfit on Pip (moves with him) and the power-up aura
void drawFestiveFront(const FestiveEvent *e, uint32_t f, int fx, int fy) {
  if (e->effect == 3 && e->nFx)
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 22; x++) {
        if (!M[y][x]) continue;
        const int8_t nb[3][2] = {{-1,0},{1,0},{0,-1}};
        for (auto &n : nb) {
          int ax = x + n[0], ay = y + n[1];
          if (!inM(ax, ay) && (ax + ay + (int)f) % 3 == 0) px(ax + fx, ay + fy, C(e->fx[(ax + f) % e->nFx]));
        }
      }
  for (int i = 0; i < e->nPx; i++) {
    const FestivePx &p = e->px[i];
    if (p.atPip) px(p.x + fx, p.y + fy, C(p.color)); else px(p.x, p.y, C(p.color));
  }
}

void drawPip(Mood m, uint32_t f) {
  drawSky(m, f);
  if (gFest && calmMood(m)) drawFestiveBack(gFest, f);
  int dx = 0, dy = (f % 4 < 2) ? 0 : 1;
  const uint16_t *skin = SKIN_NORMAL;
  Shape eyes = SHAPE(EYE_N), mouth = SHAPE(M_FLAT);

  if (m == DRIFT) { const int8_t d[8] = {-2, -1, 0, 1, 2, 1, 0, -1}; dx = d[f % 8]; }
  if (m == BIG)   dy = (f % 2) ? -1 : 1;
  if (m == RAIN)  skin = SKIN_RAIN;
  if (m == STORM) { skin = SKIN_STORM; dy = f % 2; dx = (f % 3 == 0) ? 1 : 0; }
  if (m == GUARD) { dx = (f % 2) ? -1 : 0; dy = 0; }   // shaking with a growl

  // behind Pip: rainbow arc or sun
  if (m == RAINBOW_MOOD) {
    float cx = OX + 11, cy = OY + 13;
    for (int y = 0; y < cy; y++)
      for (int x = 0; x < GW; x++) {
        int b = (int)floorf(15.5f - hypotf(x + 0.5f - cx, y + 0.5f - cy));
        if (b >= 0 && b < 6) px(x, y, RAINBOW[(b + f) % 6]);
      }
  }
  if (m == SUNNY) {
    px(26, 2, YELLOW); px(27, 2, YELLOW); px(26, 3, YELLOW); px(27, 3, YELLOW);
    if (f % 2) { px(25, 1, ORANGE); px(28, 1, ORANGE); px(25, 4, ORANGE); px(28, 4, ORANGE); }
    else       { px(27, 0, ORANGE); px(24, 3, ORANGE); px(29, 3, ORANGE); px(27, 5, ORANGE); }
  }

  // body with darker edge and a soft highlight on the upper left
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 22; x++) {
      if (!M[y][x]) continue;
      bool edge = !inM(x - 1, y) || !inM(x + 1, y) || !inM(x, y - 1) || !inM(x, y + 1);
      uint16_t c = edge ? skin[1] : skin[0];
      if (!edge && (!inM(x, y - 2) || !inM(x - 2, y)) && x < 12 && y < 10) c = skin[2];
      px(x + OX + dx, y + OY + dy, c);
    }

  // face
  switch (m) {
    case BLINK:   if (f % 6 == 0) eyes = SHAPE(EYE_BLINK); break;
    case WINK:    if (f % 4 < 2)  eyes = SHAPE(EYE_WINK);  break;
    case CURIOUS: mouth = SHAPE(M_TINY); glyph(GLYPH_Q, 6, OX + 19 + dx, OY - 3 + (int)(f % 2), SKIN_NORMAL[1]); break;
    case SUNNY:   eyes = SHAPE(EYE_HAPPY); mouth = SHAPE(M_SMILE); break;
    case BIG:     eyes = SHAPE(EYE_HAPPY); mouth = SHAPE(M_OPEN); break;
    case SLEEPY:  eyes = SHAPE(EYE_BLINK); mouth = SHAPE(M_TINY); break;
    case RAIN:    mouth = SHAPE(M_FROWN); break;
    case STORM:   eyes = SHAPE(EYE_XX); mouth = SHAPE(M_OPEN); break;
    case RAINBOW_MOOD: eyes = SHAPE(EYE_HAPPY); mouth = SHAPE(M_SMILE); break;
    case GUARD:   mouth = SHAPE(GROWL_MOUTH); break;
    default: break;
  }
  int fx = OX + dx, fy = OY + dy;
  shape(eyes, fx, fy, DARK);
  shape(mouth, fx, fy, DARK);
  shape(SHAPE(FEET), fx, fy, DARK);
  if (m == BIG) px(11 + fx, 13 + fy, PINK);
  if (m == GUARD) {
    shape(SHAPE(BROWS), fx, fy, DARK);
    shape(SHAPE(GROWL_TEETH), fx, fy, C(0xf4fbf7));
    if (f % 2) shape(SHAPE(RUMBLE_A), 0, 0, C(0xf0b8a0)); else shape(SHAPE(RUMBLE_B), 0, 0, C(0xf0b8a0));
    uint16_t rim = C(0xa8741a), fill = (f % 2) ? YELLOW : C(0xffe27a), mark = C(0xc0392b);
    for (int j = 0; j < 6; j++)
      for (int i = 0; GLYPH_SHIELD[j][i]; i++) {
        char ch = GLYPH_SHIELD[j][i];
        if (ch != '.') px(OX + 21 + i, OY + 6 + dy + j, ch == '#' ? rim : ch == 'o' ? fill : mark);
      }
  }
  if (m == RAIN) { px(7 + fx, 11 + fy + (int)(f % 2), DROP); px(14 + fx, 11 + fy + (int)((f + 1) % 2), DROP); }
  if (gFest) drawFestiveFront(gFest, f, fx, fy);   // Pip keeps his outfit on in every mood

  // effects around Pip
  if (m == SLEEPY) {
    int k = f % 6;
    glyph(GLYPH_Z, 3, OX + 18, OY + 2 - k, C(0x7d8fa8));
    if (k > 2) glyph(GLYPH_Z, 3, OX + 21, OY - 2 - (k - 3), C(0x9aaac0));
  }
  if (m == RAIN) {
    const int xs[5] = {3, 7, 11, 15, 19};
    for (int i = 0; i < 5; i++) {
      int y = OY + 17 + (int)((f * 2 + i * 3) % 6);
      px(OX + xs[i], y, DROP); px(OX + xs[i], y + 1, DROP2);
    }
  }
  if (m == STORM && f % 3 != 2) {
    int sx = (f % 2) ? OX + 15 : OX + 8, sy = OY + 16;
    shape(SHAPE(BOLT), sx, sy, YELLOW);
    px(sx - 3, sy + 5, PALE);
    if (f % 2 == 0) shape(SHAPE(BOLT), OX + 19, OY + 15, YELLOW);
  }
  if (m == BIG) {
    if (f % 2) { shape(SHAPE(SPARK), 2, 2, YELLOW);  shape(SHAPE(SPARK), 28, 4, YELLOW); }
    else       { shape(SHAPE(SPARK), 3, 18, YELLOW); shape(SHAPE(SPARK), 27, 15, YELLOW); }
  }
}

// ---------- mood from the PC ----------
WiFiUDP udp;
char pcMood[16] = "idle";
char pcSay[64] = "";
uint32_t lastPacket = 0;
bool havePacket = false;

Mood parseMood(const char *s) {
  if (!strcmp(s, "guard"))   return GUARD;
  if (!strcmp(s, "rainbow")) return RAINBOW_MOOD;
  if (!strcmp(s, "storm"))   return STORM;
  if (!strcmp(s, "rain"))    return RAIN;
  if (!strcmp(s, "sleepy"))  return SLEEPY;
  if (!strcmp(s, "big"))     return BIG;
  if (!strcmp(s, "sunny"))   return SUNNY;
  return IDLE;   // "idle" or anything unknown: Pip floats through its idle looks
}

void readPackets() {
  int len;
  while ((len = udp.parsePacket()) > 0) {
    char buf[96];
    int n = udp.read(buf, sizeof(buf) - 1);
    if (n <= 0) continue;
    buf[n] = 0;
    char *bar = strchr(buf, '|');
    if (bar) { *bar = 0; strlcpy(pcSay, bar + 1, sizeof(pcSay)); } else { pcSay[0] = 0; }
    strlcpy(pcMood, buf, sizeof(pcMood));
    lastPacket = millis();
    havePacket = true;
  }
}

// ---------- screen ----------
void centerText(const char *s, int y, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  int w = strlen(s) * 6 * size, x = (240 - w) / 2;
  gfx->setTextColor(C(0x1c2a24));   // dark shadow so text reads on any sky
  gfx->setCursor(x + 1, y + 1);
  gfx->print(s);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(s);
}

uint32_t frameNo = 0;

// ---------- detector screens ----------
// BOOT button (or a tap): Pip <-> log.  Hold BOOT for a second: Scan <-> Home.
//   Scan: hops every Wi-Fi channel and hears the most, but the watch leaves your Wi-Fi (no PC moods).
//   Home: stays on your Wi-Fi so Pip's PC moods still arrive; hears Bluetooth and your Wi-Fi channel.
Preferences prefs;
bool scanMode = false, scanApplied = false;
int screen = 0, logTop = 0;                 // 0 = Pip, 1 = log
Catch alertNow; uint32_t alertUntil = 0;
const int PIN_BOOT = 0, TP_SDA = 6, TP_SCL = 7, TP_RST = 13;
bool touchOk = false;

void touchBegin() {
  pinMode(TP_RST, OUTPUT); digitalWrite(TP_RST, LOW); delay(10); digitalWrite(TP_RST, HIGH); delay(60);
  Wire.begin(TP_SDA, TP_SCL, 400000);
  Wire.beginTransmission(0x15); Wire.write(0xFE); Wire.write(0x01);   // keep the touch chip awake
  touchOk = Wire.endTransmission() == 0;
}
// 0 none, 1 tap, 2 swipe up, 3 swipe down
int touchGesture() {
  if (!touchOk) return 0;
  static uint32_t last = 0; static bool down = false;
  if (millis() - last < 40) return 0;
  last = millis();
  Wire.beginTransmission(0x15); Wire.write(0x01);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(0x15, 2) != 2) return 0;
  uint8_t g = Wire.read(), fingers = Wire.read();
  if (!fingers) { down = false; return 0; }
  if (down) return 0;
  if (g == 0x01) { down = true; return 3; }   // finger moved up: content scrolls down
  if (g == 0x02) { down = true; return 2; }
  if (g == 0x05) { down = true; return 1; }
  return 0;
}

void setScan(bool on) {
  scanMode = on; prefs.putBool("scan", on);
  Detect::setScanMode(on); scanApplied = true;
}

void handleInput() {
  static uint32_t pressedAt = 0; static bool held = false;
  bool p = digitalRead(PIN_BOOT) == LOW;
  if (p && !pressedAt) { pressedAt = millis(); held = false; }
  if (p && pressedAt && !held && millis() - pressedAt > 900) { held = true; setScan(!scanMode); }
  if (!p && pressedAt) {
    if (!held) { if (alertUntil > millis()) alertUntil = 0; else { screen = 1 - screen; logTop = 0; } }
    pressedAt = 0;
  }
  int g = touchGesture();
  if (g == 1) { if (alertUntil > millis()) alertUntil = 0; else { screen = 1 - screen; logTop = 0; } }
  if (screen == 1 && g == 2) logTop = max(0, logTop - 4);
  if (screen == 1 && g == 3) logTop = min(max(0, Detect::count() - 4), logTop + 4);
}

void ageText(uint32_t ms, char *out, size_t n) {
  uint32_t s = ms / 1000;
  if (s < 60) snprintf(out, n, "%lus", (unsigned long)s);
  else if (s < 3600) snprintf(out, n, "%lum", (unsigned long)(s / 60));
  else snprintf(out, n, "%luh", (unsigned long)(s / 3600));
}
void signalBars(int x, int y, int8_t rssi, uint16_t c) {
  int bars = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
  for (int i = 0; i < 4; i++) gfx->fillRect(x + i * 4, y + 6 - i * 2, 3, 2 + i * 2, i < bars ? c : C(0x3a4a44));
}

void drawLog() {
  gfx->fillScreen(C(0x10201a));
  gfx->fillCircle(120, 120, 119, C(0x162b23));
  char title[32]; snprintf(title, sizeof(title), "PIP'S LOG  %d", Detect::count());
  centerText(title, 22, 1, C(0x9de0c0));
  centerText(scanMode ? "SCAN" : "HOME", 34, 1, scanMode ? C(0xf5d547) : C(0x7cf0b0));
  int n = Detect::count();
  if (!n) {
    centerText("nothing yet!", 104, 2, C(0xd8efe4));
    centerText("Pip is listening...", 128, 1, C(0x8fb3a4));
  }
  const int rowX[6] = {40, 26, 22, 22, 26, 40}, rowW[6] = {160, 188, 196, 196, 188, 160};
  for (int r = 0; r < 6 && logTop + r < n; r++) {
    const Catch &c = Detect::at(logTop + r);
    int y = 50 + r * 26, x = rowX[r], w = rowW[r];
    uint16_t col = C(Detect::typeColor(c.type));
    gfx->fillRoundRect(x, y, w, 23, 5, C(0x1f3a2f));
    gfx->fillRect(x + 4, y + 5, 4, 13, col);
    gfx->setTextSize(1); gfx->setTextColor(col); gfx->setCursor(x + 12, y + 3); gfx->print(Detect::typeLabel(c.type));
    char what[30]; strlcpy(what, c.what, (w - 50) / 6 + 1);
    gfx->setTextColor(C(0xc8ddd4)); gfx->setCursor(x + 12, y + 13); gfx->print(what);
    char age[8]; ageText(millis() - c.last, age, sizeof(age));
    gfx->setTextColor(C(0x8fb3a4)); gfx->setCursor(x + w - 6 - strlen(age) * 6, y + 13); gfx->print(age);
    signalBars(x + w - 20, y + 2, c.rssi, col);
  }
  if (n > 6) { char more[24]; snprintf(more, sizeof(more), "%d-%d of %d  swipe", logTop + 1, min(n, logTop + 6), n); centerText(more, 210, 1, C(0x8fb3a4)); }
  gfx->flush();
}

// Pip's alarm: worried brows, an open mouth, a big "!" and what he found
const char *GLYPH_BANG[] = {"##", "##", "##", "##", "..", "##"};
void drawAlert(uint32_t f) {
  uint32_t col = Detect::typeColor(alertNow.type);
  gfx->fillScreen(0x0000);
  drawSky(GUARD, f);
  int dx = (f % 2) ? -1 : 1, fx = OX + dx, fy = OY + 1;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 22; x++) {
      if (!M[y][x]) continue;
      bool edge = !inM(x - 1, y) || !inM(x + 1, y) || !inM(x, y - 1) || !inM(x, y + 1);
      px(x + fx, y + fy, edge ? SKIN_NORMAL[1] : SKIN_NORMAL[0]);
    }
  shape(SHAPE(EYE_N), fx, fy, DARK); shape(SHAPE(BROWS), fx, fy, DARK);
  shape(SHAPE(M_OPEN), fx, fy, DARK); shape(SHAPE(FEET), fx, fy, DARK);
  glyph(GLYPH_BANG, 6, OX + 23, OY + (int)(f % 2) - 1, C(col));
  if (f % 2) { shape(SHAPE(RUMBLE_A), 0, 0, C(col)); } else { shape(SHAPE(RUMBLE_B), 0, 0, C(col)); }
  centerText(Detect::typeLabel(alertNow.type), 16, 2, C(col));
  char what[29]; strlcpy(what, alertNow.what, sizeof(what));
  centerText(what, 38, 1, C(0xffffff));
  char line[29]; strlcpy(line, Detect::pipLine(alertNow.type), sizeof(line));
  centerText(line, 196, 1, C(0xffffff));
  signalBars(112, 212, alertNow.rssi, C(col));
  gfx->flush();
}

void render() {
  if (alertUntil > millis()) { drawAlert(frameNo); return; }
  if (screen == 1) { drawLog(); return; }
  bool linked = havePacket && (millis() - lastPacket < PIP_MOOD_TIMEOUT_MS);
  struct tm now;
  bool haveTime = getLocalTime(&now, 0);

  Mood m;
  const char *say;
  if (linked && parseMood(pcMood) != IDLE) {
    m = parseMood(pcMood);
    say = pcSay;
  } else if (haveTime && now.tm_hour < 6) {
    m = SLEEPY; say = "drifting off...";
  } else {
    int i = (millis() / 4000) % 5;   // new idle look every 4 seconds
    m = IDLE_CYCLE[i]; say = IDLE_SAYS[i];
  }

  // festive day? (overlapping holidays take turns each minute)
  gFest = nullptr;
  if (haveTime) {
    const FestiveEvent *found[4]; int n = 0;
    for (unsigned i = 0; i < sizeof(FESTIVE_DAYS) / sizeof(FESTIVE_DAYS[0]) && n < 4; i++) {
      const FestiveDay &d = FESTIVE_DAYS[i];
      if (d.y == now.tm_year + 1900 && d.m == now.tm_mon + 1 && d.d == now.tm_mday) found[n++] = &FESTIVE[d.ev];
    }
    if (n) gFest = found[now.tm_min % n];
  }
  if (gFest && calmMood(m)) say = gFest->say;

  gfx->fillScreen(0x0000);
  drawPip(m, frameNo);

  if (haveTime) {
    char clock[6];
    strftime(clock, sizeof(clock), "%H:%M", &now);
    centerText(clock, 14, 2, C(0xffffff));
  }
  // small dot under the clock: green when the PC has checked in recently
  gfx->fillCircle(120, 35, 3, C(0x1c2a24));
  gfx->fillCircle(120, 35, 2, linked ? C(0x7cf0b0) : C(0x8a948f));

  char line[29];
  strlcpy(line, say, sizeof(line));   // fits the round screen's width at the bottom
  centerText(line, 204, 1, C(0xffffff));

  // detector status: Scan or Home, and how many gadgets he's heard in the last 5 minutes
  char st[30];
  snprintf(st, sizeof(st), "%s  %d near", scanMode ? "SCAN" : "HOME", Detect::nearbyNow(300000));
  centerText(st, 190, 1, scanMode ? C(0xf5d547) : C(0x7cf0b0));

  gfx->flush();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_BL, HIGH);

  gfx->begin();
  buildMask();
  gfx->fillScreen(0x0000);
  centerText("Pip is waking up...", 116, 1, C(0xb8c4bd));
  gfx->flush();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(PIP_WIFI_SSID, PIP_WIFI_PASSWORD);
  configTzTime(PIP_TZ, "pool.ntp.org", "time.nist.gov");
  udp.begin(PIP_PORT);

  pinMode(PIN_BOOT, INPUT_PULLUP);
  touchBegin();
  prefs.begin("pip", false);
  scanMode = prefs.getBool("scan", false);
  Detect::begin(false);   // starts on home Wi-Fi to set the clock; Scan mode takes over after that
}

uint32_t lastFrame = 0;

void loop() {
  readPackets();
  handleInput();
  Detect::loop();
  if (scanMode && !scanApplied) {   // give the clock up to 20 s to set before leaving home Wi-Fi
    struct tm t;
    if (getLocalTime(&t, 0) || millis() > 20000) { Detect::setScanMode(true); scanApplied = true; }
  }
  Catch c;
  if (alertUntil < millis() && Detect::popAlert(c)) { alertNow = c; alertUntil = millis() + 8000; }
  if (millis() - lastFrame >= 320) {
    lastFrame = millis();
    render();
    frameNo++;
  }
  delay(5);
}
