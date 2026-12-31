// Кадры до коррекции, ограничения тока и перестановки каналов.
#include "host_env.h"
// Последовательность Холтона даёт неравномерный шаг без привязки к рядам.
static byte coordinate(int n, int base) {
  double x = 0, step = 1;
  while (n) {
    step /= base;
    x += (n%base)*step;
    n /= base;
  }
  return byte(x*256);
}
// Второй ролик показывает ручные палитры и индивидуальные параметры.
static void studioExamples() {
  const char* colors[WINDOW_COUNT] = {
    "24265873cbffffeaff", "00637c27ffd68d54ff", "ae1849ff6e52ffdf91",
    "ab122eff581affcc55", "272b8f03cdf3c3fffc", "932851ff92a9ffe7b5",
    "ff4d33ffe97e8dfad1", "3e1258c11e88ff735c", "12277b4069ff89ffe7"
  };
  const byte params[WINDOW_COUNT][2] = {
    {185,20},{164,200},{202,160},{100,190},{185,150},
    {165,210},{144,180},{170,152},{76,165}
  };
  for (int i=0;i<WINDOW_COUNT;++i) {
    auto& style = styles[WINDOW_FIRST+i];
    style.preset = 12;
    style.a = params[i][0];
    style.b = params[i][1];
    for (int j=0;j<9;++j)
      style.rgb[j/3][j%3] = 16*hexVal(colors[i][j*2])+hexVal(colors[i][j*2+1]);
  }
}
int main(int argc, char** argv) {
  bool night = argc>1 && strcmp(argv[1],"--evening")==0;
  if (argc>1 && !night) studioExamples();
  cfg.ledAm = 100;
  for (int i=0;i<100;++i) {
    // Квазирегулярная развеска с разбросом по обеим осям
    xy[i][0] = coordinate(i+1,2);
    xy[i][1] = coordinate(i+1,3);
  }
  recalcBounds();
  fwrite(xy,2,100,stdout);
  for (int f=0;f<(night?400:200);++f) {
    for (int mode=0;mode<(night?EVENING_COUNT:WINDOW_COUNT);++mode) {
      auto& e=effAt((night?EVENING_FIRST:WINDOW_FIRST)+mode);
      if (night) eveningFrame(EVENING_FIRST+mode,e.scale,2*f*e.speed,0);
      else windowFrame(mode,e.scale,2*f*e.speed,0);
      for (int i=0;i<100;++i) {
        putchar(leds[i].r);
        putchar(leds[i].g);
        putchar(leds[i].b);
      }
    }
  }
}
