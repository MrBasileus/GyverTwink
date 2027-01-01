// Отдельный процесс для каждого режима сбрасывает фазу и состояние effects().
#include <cstdio>
#include <cstdlib>
#define PROGMEM
#include <FastLED.h>
#include "palettes.h"
using byte = uint8_t;
using boolean = bool;
using std::min;
using std::max;
template<class T> T constrain(T v, int lo, int hi) { return min(hi, max(lo, int(v))); }
long random(long n) { return random() % n; }
uint32_t clockMs;
uint32_t millis() { return clockMs; }
#define POWER_LIMIT_MA 0
#include "Timer.h"
#include "types.h"
Cfg cfg;
MM mm;
byte xy[100][2], curEff, forceEff;
CRGB leds[100];
Effects effs[ACTIVE_PALETTES*2], effsX[EXT_EFFECTS];
FxStyle styles[EVENING_FIRST];
Fire2 fire2;
WindowSettings windowFx;
EveningSettings evening;
CustomSettings customFx;
LightSettings lighting;
Timer forceTmr(30000, false);
byte limitedBright(byte b) { return b; }
void ledsShow(byte) {}
#include "effects.ino"

static byte coordinate(int n, int base) {
  double x = 0, step = 1;
  while (n) {
    step /= base;
    x += (n%base)*step;
    n /= base;
  }
  return byte(x*256);
}
int main(int argc, char** argv) {
  if (argc != 2 || unsigned(atoi(argv[1])) >= EFFECT_COUNT) return 1;
  curEff = atoi(argv[1]);
  cfg.ledAm = 100;
  fxDefaults(effsX);
  fire2Defaults(fire2);
  mm.minX = mm.minY = 255;
  mm.maxX = mm.maxY = 0;
  for (int i=0; i<100; ++i) {
    xy[i][0] = coordinate(i+1, 2);
    xy[i][1] = coordinate(i+1, 3);
    mm.minX = min(mm.minX, xy[i][0]);
    mm.minY = min(mm.minY, xy[i][1]);
    mm.maxX = max(mm.maxX, xy[i][0]);
    mm.maxY = max(mm.maxY, xy[i][1]);
  }
  mm.w = mm.maxX - mm.minX;
  mm.h = mm.maxY - mm.minY;
  fwrite(xy, 1, sizeof xy, stdout);
  static_assert(sizeof(CRGB)==3);
  for (int frame=0; frame<280; ++frame) {
    clockMs += 30;
    effects();
    if (frame>=120 && frame%2==0) fwrite(leds, 1, sizeof leds, stdout);
  }
}
