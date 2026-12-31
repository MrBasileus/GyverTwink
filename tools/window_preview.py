"""Из корня форка: python3 tools/window_preview.py путь.mp4 [--studio | --evening]"""
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from PIL import Image, ImageDraw, ImageFont

night = '--evening' in sys.argv
frames = 400 if night else 200
columns, rows = (2, 5) if night else (3, 3)
size = (360*columns, 320*rows)
with tempfile.TemporaryDirectory() as work:
    exe = Path(work) / 'frames'
    sp.run(['g++', '-std=c++17', '-O2', 'tests/window_preview.cpp', '-o', exe], check=True)
    data = sp.check_output([exe, *sys.argv[2:]])
assert len(data) == 200 + frames*columns*rows*300
names = ['Снегопад','Северное сияние','Золотая пыль','Винтажные лампы','Метеоритный дождь',
         'Шампанское','Фейерверк','Лавовая лампа','Капли на стекле']
if night:
    names = ['Светлячки','Свечи','Каустика','Звёздное небо','Новогодняя классика',
             'Космическая туманность','Морозные узоры','Камин','Синхронизация светлячков','Нейронная сеть']
font = ImageFont.truetype(sp.check_output(['fc-match','-f','%{file}','sans'],text=True), 20)
bg = Image.new('RGB',size,'#101824')
d = ImageDraw.Draw(bg)
points = []
for m,name in enumerate(names):
    x,y = m%columns*360,m//columns*320
    d.rounded_rectangle((x+5,y+5,x+355,y+315),14,fill='#040710')
    d.text((x+180,y+26),name,font=font,anchor='mm',fill='#dce8f8')
    for i in range(100):
        points.append((x+26+data[2*i]*307//255,y+56+data[2*i+1]*240//255))
cmd = ['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','%dx%d'%size,
       '-r','50/3','-i','-','-c:v','libx264','-threads','3','-crf','16','-pix_fmt','yuv420p',sys.argv[1]]
with sp.Popen(cmd, stdin=sp.PIPE) as pipe:
    for frame in range(frames):
        pic = bg.copy()
        draw = ImageDraw.Draw(pic)
        for i,(x,y) in enumerate(points):
            k = 200 + (len(points)*frame+i)*3
            rgb = data[k:k+3]
            for radius,factor in [(10,12),(7,5),(4,1)]:
                color = tuple(c//factor for c in rgb)
                draw.ellipse((x-radius,y-radius,x+radius,y+radius),fill=color)
        pipe.stdin.write(pic.tobytes())
if pipe.returncode:
    sys.exit(pipe.returncode)
