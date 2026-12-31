#pragma once

enum EveningMode {
  Fireflies, Candles, Caustics, StarrySky, Holiday, Nebula, Frost, Hearth, Chorus, Neurons
};

// Независимая от порядка провода фаза. Не используем случайные числа на каждом кадре.
static byte skySeed(int x, int y) {
  uint32_t v = (x + 257u*y + 1u)*2654435761u;
  v ^= v >> 15;
  return (v*2246822519u) >> 24;
}

static int skyDist(int x, int y) {
  int a = abs(x), b = abs(y);
  return max(a,b) + min(a,b)*3/8;
}

// В одной области разреженной карты соседние лампы могут светиться вместе.
// Сетка ограничивает только стоимость дерева. Пустые области не становятся узлами.
struct SkyTree {
  static int cell(int x,int y) { return x*12/256 + 12*(y*12/256); }
  byte used[144] = {};
  uint16_t travel[144] = {};
  int longest = 1;

  void prepare() {
    byte points[144] = {};
    for (int i=0;i<cfg.ledAm;++i) {
      int x,y;
      fxPos(i,x,y);
      points[cell(x,y)] = 1;
    }
    if (!memcmp(used,points,sizeof(used))) return;
    memcpy(used,points,sizeof(used));
    // Прим от нижнего левого края. При равной длине выбираем по координатам.
    byte best[144];
    memset(best,255,sizeof(best));
    longest = 1;
    for (;;) {
      int u = -1;
      for (int j=0;j<144;++j)
        if (points[j] && (u<0 || best[j]<best[u])) u=j;
      if (u<0) break;
      if (best[u]==255) travel[u]=0;
      points[u]=0;
      longest=max(longest,(int)travel[u]);
      for (int j=0;j<144;++j) if (points[j]) {
        int dx=u%12-j%12, dy=u/12-j/12;
        int d=dx*dx+dy*dy;
        if (d<best[j]) {
          best[j]=d;
          travel[j]=travel[u]+skyDist(8*dx,8*dy);
        }
      }
    }
  }
};

static void eveningFrame(byte n, byte scale, uint32_t phase, byte fade) {
  const int mode = n-EVENING_FIRST;
  const FxStyle& s = styleAt(n);
  const int a=s.a, b=s.b, t=phase>>7;
  static SkyTree tree;
  if (mode==Frost || mode==Neurons) tree.prepare();

  struct Light { int x,y,v; };
  Light swarm[12];
  int count=3+scale/27;
  if (mode==Fireflies) {
    for (int j=0;j<count;++j) {
      int seed=skySeed(j,71);
      int x=fxEase((t*(3+j%3))/8+seed);
      int y=fxEase((t*(4+j%4))/8+73*j);
      int pulse=fxEase(t+seed);
      swarm[j]={x,y,255-(255-pulse)*b/255};
    }
  }

  for (int i=0;i<cfg.ledAm;++i) {
    int x,y;
    fxPos(i,x,y);
    int seed=skySeed(x,y);
    int v=0, hue=0;
    CRGB color(0,0,0);
    switch (mode) {
      case Fireflies: {
        for (int j=0;j<count;++j) {
          const Light& p=swarm[j];
          v+=glow(x-p.x,y-p.y,34+a/3)*p.v/255;
        }
        v=min(255,v+9);
        hue=v;
        color=CRGB(255,154+v/3,14+v/6);
        break;
      }
      case Candles: {
        int drift=fxEase(t*2+x*32/(16+scale)+y/6);
        int flame=(fxEase(t*5+seed)+fxEase(t*9+seed*3))/2;
        v=209+(flame-128)*a/512-drift*drift*b/131072;
        hue=constrain(v,0,255);
        color=CRGB(255,45+hue/2,hue*hue/1400);
        break;
      }
      case Caustics: {
        int u=x*(340-scale)/160, w=y*(340-scale)/160;
        int warp=(fxEase(w+t)-128)*b/300;
        int cross=(fxEase(u-t/2)-128)*b/320;
        int d1=fxEase(u+warp+t/2)-fxEase(w+cross-t);
        int d2=fxEase(u+w+t/2)-fxEase(u-w+warp-t/2);
        int width=31+a/2;
        v=min(255,28+glow(d1,0,width)*2/3+glow(d2,0,width)/2);
        hue=v;
        color=CRGB(v*v/300,95+v*3/5,255);
        break;
      }
      case StarrySky: {
        int flicker=fxEase(t*(2+seed%5)/2+seed);
        int weight=constrain((seed+scale-225)*6,0,255);
        v=10+weight*(190+(flicker-128)*a/512)/255;
        // Один редкий след, с паузой, когда голова уже за границей карты.
        if (b) {
          uint32_t clock=(phase*(uint32_t)(b+64))>>14;
          int age=clock&511;
          int offset=skySeed(clock>>9,9)-128;
          int dx=x-(288-2*age+offset/2), dy=y-(288-2*age-offset/2);
          int tail=(dx+dy)/2;
          v+=glow((dx-dy)/2,tail>0?tail/4:tail,34);
        }
        hue=seed;
        color=seed>228 ? CRGB(255,210,152) : CRGB(153,193,255);
        break;
      }
      case Holiday: {
        int size=12+scale/4;
        int group=(x/size+2*(y/size))%3;
        int wave=fxEase(t*2+group*85);
        int on=constrain(128+(wave-128)*256/(a+2),0,255);
        v=b/2+(255-b/2)*on/255;
        hue=group*127;
        color=group==0 ? CRGB(255,22,6) : group==1 ? CRGB(12,255,54) : CRGB(255,143,12);
        break;
      }
      case Nebula: {
        int dx=x-128,dy=y-128, radius=skyDist(dx,dy);
        int angle=t/3+radius*a/192;
        int cs=fxEase(angle)-127, sn=fxEase(angle+64)-127;
        int u=(dx*cs-dy*sn)/(60+scale);
        int w=(dx*sn+dy*cs)/(60+scale);
        hue=fxEase(u+t/2+(fxEase(w-t/3)-128)/2);
        int cloud=(hue+fxEase(w+u/2+t/3))/2;
        v=14+cloud*(215-radius)/220;
        if (seed>215) v+=fxEase(t+seed)*b/480;
        color=CRGB(39+hue*3/4,33+(255-hue)/2,255);
        break;
      }
      case Frost: {
        int cell=SkyTree::cell(x,y);
        int branch=tree.travel[cell]*170/tree.longest;
        int delay=branch+(skySeed(cell,17)*scale>>10);
        int cycle=t&511;
        int edge=12+a/4;
        int peak=370-b*3/4;
        int front=cycle<peak ? cycle*280/peak : (511-cycle)*280/(511-peak);
        v=6+constrain((front-delay)*240/edge,0,240);
        hue=fxEase(delay+seed/5);
        color=CRGB(104+hue/2,179+hue/4,255);
        break;
      }
      case Hearth: {
        int u=x*100/(52+scale);
        int wave=fxEase(t*2+u+(fxEase(t*3+y/3)-128)/4);
        int draft=(fxEase(t*4+u/3)-128)*b/640;
        int heat=145+wave/3+draft-y*170/(103+a);
        hue=constrain(heat,0,255);
        v=20+hue*9/10;
        color=CRGB(255,24+hue*2/5,hue*hue/2400);
        break;
      }
      case Chorus: {
        // Фаза группы постепенно вытесняет собственную, затем связь слабеет.
        int size=22+scale;
        int local=skySeed(x/size,y/size);
        int lock=fxEase(t/3+local/5)*a/255;
        int delta=((seed-local+384)&255)-128;
        int p=fxEase(t*2+local+delta*(255-lock)/255);
        v=9+p*(b+(255-b)*p/255)/265;
        hue=local;
        color=CRGB(125+local/2,255,52+local/4);
        break;
      }
      case Neurons: {
        int cell=SkyTree::cell(x,y);
        int travel=tree.travel[cell];
        int period=200-scale/2;
        int d=(int)((phase>>5)%period)-travel*3%period;
        if (d<0) d+=period;
        int width=14+a/4;
        int tail=min(d,(period-d)*3);
        v=5+b/4+glow(tail,0,width)*3/4;
        hue=travel*255/tree.longest;
        color=CRGB(32+hue*3/4,224-hue*2/3,255);
        break;
      }
    }
    if (s.preset) color=styledColor(n,hue,0);
    color=fxScale(color,constrain(v,0,255));
    leds[i]=fade ? blend(leds[i],color,40) : color;
  }
}
