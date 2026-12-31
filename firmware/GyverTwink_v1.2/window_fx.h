#pragma once

// Номера относительно WINDOW_FIRST. Вся геометрия в координатах fxPos.
enum WindowMode { Snow, Aurora, Dust, Bulbs, Meteors, Bubbles, Salute, Lava, Drops };

// Мягкое пятно с нулевой производной на границе.
static int glow(int x, int y, int radius) {
  int d = x*x + y*y, r = radius*radius;
  if (d >= r) return 0;
  int v = 255 - d*255/r;
  return (v*v + 127)/255;
}

static void windowFrame(byte mode, byte scale, uint32_t phase, byte fade) {
  struct Spot { int x, y, age; };
  Spot spots[18];
  const FxStyle& s = styles[WINDOW_FIRST+mode];
  int u1 = s.a, u2 = s.b;
  int count = 8 + scale/24;
  if (mode == Meteors || mode == Drops || mode == Salute) count = 3 + scale/64;
  if (mode == Lava) count = 6;
  if (mode == Aurora || mode == Bulbs) count = 0;
  // Положение вычисляем один раз на кадр. Периоды кратны степеням двойки.
  int t = phase >> 8;
  for (int j = 0; j < count; ++j) {
    uint32_t clock = phase * (5 + j%5);
    int shift = (mode == Meteors || mode == Salute) ? 8 : mode == Dust || mode == Lava ? 11 : 10;
    uint32_t cycle = (clock >> shift) + 99*j;
    int a = cycle & 255;
    int seed = j*71 + 43;
    int x = (seed + (cycle >> 8)*109) & 255;
    int y = a*3/2 - 64;
    switch (mode) {
      case Snow:
        x += (fxEase(t + seed)-128)/6 + (a-128)*(u2-96)/160;
        y = 255-y;
        break;
      case Dust:
        x = (seed & 255) + (fxEase(t/2 + seed)-128)*u2/640;
        y = ((j*113+30)&255) + (fxEase(a)-128)/4;
        break;
      case Bubbles:
        x += (fxEase(2*a + seed)-128)*u2/1536;
        break;
      case Meteors:
        y = 310 - 2*a;
        x += (y-128)*3/4;
        break;
      case Drops:
      case Salute:
        y = 49 + ((seed*31 + (cycle >> 8)*77) % 160);
        x = 25 + x*4/5;
        break;
      case Lava:
        x = 24 + (fxEase(t/4 + seed)-128)*u1/160 + 102;
        y = 128 + (fxEase(a)-128)*u2/128;
        break;
    }
    spots[j] = {x,y,a};
  }
  for (int i = 0; i < cfg.ledAm; ++i) {
    int x,y;
    fxPos(i,x,y);
    int v = 0, r = 0, g = 0, b = 0;
    for (int j = 0; j < count; ++j) {
      int dx = x-spots[j].x, dy = y-spots[j].y, a = spots[j].age;
      switch (mode) {
        case Meteors: {
          int tail = (dx*3 + dy*4)/5;
          int side = (dx*4 - dy*3)/5;
          v += glow(side, tail < 0 ? tail : tail/(1+u1/32), 14+u2*3/16);
          break;
        }
        case Drops:
        case Salute: {
          if (mode == Salute && a > 48) dy += (a-48)*(a-48)*u2/57600;
          int u = abs(dx), w = abs(dy);
          int dist = max(u,w) + min(u,w)*3/8;
          if (mode == Drops) {
            v += glow(dist-a*(64+u2)/192,0,16+u1*3/16)*fxEase(a/2+96)*(255-a)/65025;
          } else {
            // Взлёт, разлёт по лучам, оседание углей.
            int k = a-48;
            int light = k < 0 ? glow(dx,dy-k*5,36) :
              glow(dist-k*(256-k)*(64+u1)/19200,0,43)*(207-k)/207;
            if (k > 0) light = light*(140+fxEase((u-w)*3))/395;
            r += light*(j%3 == 1 ? 60 : 255)/255;
            g += light*(j%3 == 0 ? 145 : 65)/255;
            b += light*(j%3 == 0 ? 32 : 240)/255;
          }
          break;
        }
        case Lava: v += glow(dx,dy*3/4,66+scale/4); break;
        case Dust: v += glow(dx,dy,23+u1*3/16)*fxEase(a+64)/255; break;
        default: v += glow(dx,dy,(mode == Snow ? 25 : 15)+u1*3/16);
      }
    }
    v = min(v,255);
    switch (mode) {
      case Aurora: {
        int p = x*(100+scale)/256;
        int green = glow(y-45-fxEase(p+t/3)*u1/256,0,48+u2*3/8);
        int pink = glow(y-110-fxEase(p-t/4+80)*u1/256,0,37+u2*3/8);
        if (s.preset) {
          // Сохраняем индекс и огибающую яркости для выбранных палитр.
          v = (green*60+pink*240)/max(1,green+pink);
          r = 3 + pink/2;
          g = 12 + green*4/5 + pink/6;
          b = 21 + green/2 + pink*3/4;
        } else {
          r = 1 + green/14 + pink*3/5;
          g = 10 + green*9/10 + pink/10;
          b = 4 + green/4 + pink*3/10;
        }
        break;
      }
      case Bulbs:
        v = 31 + u2/2 + fxEase(t/3+x/2+y/3)/4 + fxEase(t/2+x*7+y*13)*scale/680;
        v = min(v,255);
        r = v; g = v*v/(214+2*u1); b = v*v/(480+15*u1);
        break;
      case Lava: r = 28+v; g = v*v/580; b = 45-v/7; break;
      case Snow: r = 5+v; g = 13+v; b = 31+v; break;
      case Dust: r = 31+v; g = 12+v*2/3; b = 2+v/7; break;
      case Meteors: r = 4+v; g = 7+v; b = 22+v*3/2; break;
      case Bubbles: r = 38+v; g = 16+v*4/5; b = 5+v/2; break;
      case Drops: r = 3+v/3; g = 9+v*3/4; b = 26+v; break;
      case Salute: b += 13; break;
    }
    CRGB color(min(r,255),min(g,255),min(b,255));
    if (s.preset) {
      if (mode == Salute) v = (b*255)/max(1,r+b);
      if (mode == Bulbs) v = constrain(v+128-u1,0,255);
      color = fxScale(styledColor(WINDOW_FIRST+mode,v,0), min(255,max(r,max(g,b))));
    }
    leds[i] = fade ? blend(leds[i],color,40) : color;
  }
}
