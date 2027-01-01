"""Собрать галерею из кадров прошивки. Запуск из корня форка."""
import argparse
from pathlib import Path
import subprocess as sp
import tempfile
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('video', type=Path, help='Выходной MP4 вне репозитория')
parser.add_argument('--images', type=Path, default=Path('docs/gallery'))
args = parser.parse_args()
args.images.mkdir(exist_ok=True, parents=True)
pairs = [(30, 43), (29, 44), (33, 35), (39, 45), (34, 37),
         (38, 46), (31, 41), (32, 42), (40, 47), (36, 36)]
names = ['Снегопад', 'Северное сияние', 'Золотая пыль', 'Винтажные лампы',
         'Метеоритный дождь', 'Шампанское', 'Фейерверк', 'Лавовая лампа',
         'Капли на стекле', 'Светлячки', 'Свечи', 'Каустика', 'Звёздное небо',
         'Новогодняя классика', 'Космическая туманность', 'Морозные узоры',
         'Камин', 'Синхронизация светлячков', 'Нейронная сеть']

def font(size, style='Regular'):
    path = sp.check_output(['fc-match', '-f', '%{file}', 'Noto Sans:style='+style], text=True)
    return ImageFont.truetype(path, size)

title, label, small = font(34, 'Bold'), font(22, 'Bold'), font(21)
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / 'frames'
    sp.run(['g++', '-std=c++17', '-O2', 'tests/window_preview.cpp', '-o', exe], check=True)
    data = [sp.check_output([exe, *flags]) for flags in ([], ['--evening'], ['--studio'])]
xy = [(round(data[0][i]*2.05), round(data[0][i+1]*1.68)) for i in range(0, 200, 2)]

def layout(page, modes):
    bg = Image.new('RGB', (1280, 720), '#101624')
    d = ImageDraw.Draw(bg)
    d.text((44, 49), 'GyverTwink', font=title, fill='white', anchor='lm')
    d.text((1236, 49), 'Модель гирлянды   /   100 светодиодов', font=small, fill='#b1bed4', anchor='rm')
    for side, mode in enumerate(modes):
        x = 36 + side*616
        d.rounded_rectangle((x, 99, x+592, 640), 26, '#050912', '#263048', 2)
        d.text((x+30, 147), str(mode), font=label, fill='#67e6c6', anchor='lm')
        text = names[mode-29]
        if modes == (36, 36):
            text = 'Лава  ·  ' + ('Свои цвета' if side else 'Родные цвета')
        d.text((x+82, 146), text, font=title, fill='#edf2ff', anchor='lm')
        assert d.textlength(text, font=title) < 497, text
    for i in range(len(pairs)):
        x = 44+i*120
        d.rounded_rectangle((x,678,x+110,683), 2, '#63e3bf' if i == page else '#35415b')
    return bg

def render(base, modes, frame):
    pic = base.copy()
    glow = Image.new('RGB', (320,180))
    g = ImageDraw.Draw(glow)
    d = ImageDraw.Draw(pic)
    for side, mode in enumerate(modes):
        first, count = (29,9) if mode < 38 else (38,10)
        source = data[2 if side and modes == (36,36) else int(mode >= 38)]
        offset = 200 + ((frame+60)*count + mode-first)*300
        for i, (x,y) in enumerate(xy):
            x += 71 + side*616
            y += 180
            k = offset + 3*i
            rgb = tuple(source[k:k+3])
            # Ореол добавляется только к изображению, RGB берём из прошивки.
            g.ellipse((x//4-2,y//4-2,x//4+2,y//4+2), rgb)
            d.ellipse((x-6,y-6,x+6,y+6), tuple(max(17,c) for c in rgb))
            d.ellipse((x-2,y-2,x+2,y+2), tuple(max(17,min(255,c+max(rgb)//3)) for c in rgb))
    blur = ImageChops.add(glow.filter(ImageFilter.GaussianBlur(2.5)),
                          glow.filter(ImageFilter.GaussianBlur(7)))
    return ImageChops.add(pic, blur.resize(pic.size, Image.Resampling.BILINEAR))

command = ['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
           '-s','1280x720','-r','50/3','-i','-','-c:v','libx264','-threads','4',
           '-preset','fast','-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',args.video]
with sp.Popen(command, stdin=sp.PIPE) as pipe:
    for page, modes in enumerate(pairs):
        base = layout(page, modes)
        frames = []
        for n in range(80):
            pic = render(base, modes, n)
            pipe.stdin.write(pic.tobytes())
            if n == 32 and page == 0:
                pic.save(args.images/'cover.jpg', quality=92, subsampling=0)
            if page in (0, 2, 3) and n % 2 == 0:
                frames.append(pic.resize((800,450), Image.Resampling.LANCZOS))
        if frames:
            frames[0].save(args.images/f'{modes[0]}-{modes[1]}.webp', save_all=True,
                           append_images=frames[1:], duration=120, loop=1, quality=77, method=3)
if pipe.returncode:
    raise SystemExit(pipe.returncode)
