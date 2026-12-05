#!/usr/bin/env python3
"""Deterministically continue the existing acrylic edge into the tiny cropped black corners.
Only background pixels inside the unchanged 21,7,518,691 design viewport are written.
"""
from pathlib import Path
from PIL import Image
from math import floor,ceil
root=Path(__file__).resolve().parents[1]
art=root/'Assets/DeviceShell-fullbleed.png';qa=root/'Tests/art-before-after-2026-11-17'
before=qa/'before.png'
if not before.exists():before.write_bytes(art.read_bytes())
im=Image.open(before).convert('RGB');out=im.copy()
x0,y0=floor(21*im.width/560),floor(7*im.height/720)
x1,y1=ceil(539*im.width/560),ceil(698*im.height/720)
count=0
for y in range(y0,y1):
    visible=[x for x in range(x0,x1) if max(im.getpixel((x,y)))>10]
    if not visible:raise RuntimeError('No original shell edge on crop row')
    left,right=visible[0],visible[-1]
    for x in range(x0,x1):
        if x<left or x>right:
            source=left+3 if x<left else right-3
            out.putpixel((x,y),im.getpixel((source,y)));count+=1
out.save(art);out.save(qa/'after.png')
(qa/'result.txt').write_text(f'{count} background pixels extended from original acrylic edge; every other decoded RGB pixel identical.\n')
print(count,'pixels changed')
