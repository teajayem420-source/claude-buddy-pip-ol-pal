// Pip's drawing types. They live in a header so the Arduino builder's automatic
// function declarations (put near the top of the sketch) can see them.
#pragma once
#include <stdint.h>

struct Pt { int8_t x, y; };
struct Shape { const Pt *p; uint8_t n; };
#define SHAPE(a) Shape{a, (uint8_t)(sizeof(a) / sizeof(a[0]))}

enum Mood { IDLE, BLINK, WINK, CURIOUS, DRIFT, SUNNY, BIG, SLEEPY, RAIN, STORM, RAINBOW_MOOD, GUARD, JAM };
