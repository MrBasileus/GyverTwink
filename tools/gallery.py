"""Галерея всех режимов. Запуск из корня форка после pio run -e d1_mini."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess as sp
import tempfile
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('video', type=Path)
parser.add_argument('--images', type=Path, default=Path('docs/gallery'))
parser.add_argument('--fastled', type=Path, default=Path('.pio/libdeps/d1_mini/FastLED/src'))
args = parser.parse_args()
args.images.mkdir(exist_ok=True, parents=True)

# Порядок и подписи берём из того же списка, который виден в браузере.
app = Path('web/app.js').read_text()
names = json.loads(sp.check_output(['node'], input=(
    app[app.index('const PALETTE_NAMES'):app.index('];',app.index('const EFFECT_NAMES'))+2]
    + '\nconsole.log(JSON.stringify(EFFECT_NAMES))').encode()))
order = [n for i in range(11) for n in (i, i+11)] + [48,49] + list(range(22,48)) + list(range(50,54))
assert sorted(order) == list(range(len(names))) and len(order) == 54

with tempfile.TemporaryDirectory() as work:
    src = Path(work)/'src'
    shutil.copytree(args.fastled, src)
    assert 'FASTLED_VERSION 3005000' in (src/'FastLED.h').read_text()
    shutil.copyfile('tools/preview_fastled.h', src/'FastLED.h')
    exe = Path(work)/'frames'
    units = [src/(name+'.cpp') for name in ('colorpalettes','noise','colorutils','hsv2rgb')]
    sp.run(['g++','-std=c++17','-O2','-ffunction-sections','-Wl,--gc-sections',
            '-I',src,'-Ifirmware/GyverTwink','tools/gallery_frames.cpp',*units,'-o',exe],check=True)
    data = [sp.check_output([exe,str(n)]) for n in range(len(names))]
for n, raw in enumerate(data):
    assert len(raw) == 200+80*300 and raw[:200] == data[0][:200]
    moving = len({raw[k:k+300] for k in range(200,len(raw),300)}) > 1
    assert moving == (n < 50), names[n]
xy = [(36+round(data[0][i]*1.41),70+round(data[0][i+1]*0.98)) for i in range(0,200,2)]
path = sp.check_output(['fc-match','-f','%{file}','Noto Sans:style=Bold'],text=True)
font = ImageFont.truetype(path,22)

def tile(mode):
    base = Image.new('RGB',(432,352),'#101624')
    d = ImageDraw.Draw(base)
    d.rounded_rectangle((7,7,425,345),18,'#050912','#263048',2)
    d.text((24,37),f'{mode:02}',font=font,fill='#67e6c6',anchor='lm')
    size = 23
    while True:
        title = font.font_variant(size=size)
        if d.textlength(names[mode],font=title) < 344:
            break
        size -= 1
    d.text((64,37),names[mode],font=title,fill='#edf2ff',anchor='lm')
    return base

def draw(base, mode, frame):
    pic = base.copy()
    glow = Image.new('RGB',(216,176))
    g = ImageDraw.Draw(glow)
    d = ImageDraw.Draw(pic)
    for i,(x,y) in enumerate(xy):
        k = 200 + frame*300 + 3*i
        rgb = tuple(data[mode][k:k+3])
        g.ellipse((x//2-2,y//2-2,x//2+2,y//2+2),rgb)
        d.ellipse((x-4,y-4,x+4,y+4),tuple(max(12,c) for c in rgb))
        d.ellipse((x-1,y-1,x+1,y+1),tuple(max(12,min(255,c+max(rgb)//4)) for c in rgb))
    blur = ImageChops.add(glow.filter(ImageFilter.GaussianBlur(2.5)),
                          glow.filter(ImageFilter.GaussianBlur(7)))
    return ImageChops.add(pic,blur.resize(pic.size,Image.Resampling.BILINEAR))

command = ['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
           '-s','1296x704','-r','50/3','-i','-','-c:v','libx264','-threads','4',
           '-preset','fast','-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',args.video]
with sp.Popen(command,stdin=sp.PIPE) as pipe:
    for page in range(9):
        modes = order[page*6:page*6+6]
        bases = [tile(n) for n in modes]
        frames = []
        for f in range(80):
            wide = Image.new('RGB',(1296,704))
            tall = Image.new('RGB',(864,1056))
            for i,n in enumerate(modes):
                pic = draw(bases[i],n,f)
                wide.paste(pic,((i//2 if page<4 else i%3)*432,(i%2 if page<4 else i//3)*352))
                tall.paste(pic,(i%2*432,i//2*352))
            pipe.stdin.write(wide.tobytes())
            if f%4 == 0:
                frames.append(tall.resize((720,880),Image.Resampling.LANCZOS))
        frames[0].save(args.images/f'group-{page+1}.webp',save_all=True,
                       append_images=frames[1:],duration=240,loop=1,quality=78,method=2)
        print(page+1,modes,flush=True)
if pipe.returncode:
    raise SystemExit(pipe.returncode)
