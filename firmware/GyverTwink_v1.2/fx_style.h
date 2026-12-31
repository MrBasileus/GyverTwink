#pragma once

// В ручном градиенте последняя точка плавно переходит в первую.
// Для жара, шума и яркости крайние точки остаются разными.
static CRGB styledColor(byte n, byte index, byte fallback) {
  const FxStyle& s = styleAt(n);
  if (s.preset != 12) {
    byte pal = s.preset && s.preset <= ACTIVE_PALETTES ? s.preset-1 : fallback;
    int frac = (index & 15) * 16;
    int mix = s.smooth ? constrain(128 + (frac-128)*255/s.smooth, 0, 255) : (frac >= 128 ? 255 : 0);
    byte pos = (index & 240) + ((mix+8) >> 4);
    return ColorFromPalette(paletteArr[pal], pos, 255, LINEARBLEND);
  }
  int count = constrain((int)s.count,2,8);
  bool loop = isGradient(n) || n == 23 || n == 25;
  int p = loop ? index*count*255/256 : index*(count-1);
  int k = p/255, f = p%255;
  int next = k+1 < count ? k+1 : 0;
  const byte* a = s.rgb[k];
  const byte* b = s.rgb[next];
  int mix = s.smooth ? constrain(128 + (f-128)*255/s.smooth,0,255) : (f >= 128 ? 255 : 0);
  return CRGB(a[0]+(b[0]-a[0])*mix/255, a[1]+(b[1]-a[1])*mix/255, a[2]+(b[2]-a[2])*mix/255);
}
