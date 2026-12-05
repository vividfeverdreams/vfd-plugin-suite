#!/usr/bin/env python3
"""SH-3: deterministically repair only the smudged glass; preserve its rim and lighting."""
from pathlib import Path
from PIL import Image
import numpy as np
root = Path(__file__).resolve().parents[1]
folder = root / 'Tests/art-before-after-2026-11-17'
folder.mkdir(parents=True, exist_ok=True)
path = root / 'Assets/DeviceShell-editor.png'
before = folder / 'DeviceShell-editor-before.png'
if not before.exists():
    before.write_bytes(path.read_bytes())
im = Image.open(before).convert('RGB')
a = np.array(im)
x0,y0,x1,y1 = 205,213,922,475
block = a[y0:y1+1,x0:x1+1].astype(float)
h,w,_=block.shape
u=np.linspace(0,1,w)[None,:,None]
v=np.linspace(0,1,h)[:,None,None]
# Coons surface carries the existing glass colour and edge light through the blemish.
fill=(1-v)*block[0:1]+v*block[-1:]+(1-u)*block[:,0:1]+u*block[:,-1:]
fill-=((1-u)*(1-v)*block[0,0]+u*(1-v)*block[0,-1]+(1-u)*v*block[-1,0]+u*v*block[-1,-1])
d=np.minimum(np.arange(h)[:,None], np.arange(h)[::-1,None])
d=np.minimum(d,np.minimum(np.arange(w)[None,:],np.arange(w)[None,::-1]))
t=np.clip(d/18,0,1);t=(t*t*(3-2*t))[...,None]
a[y0:y1+1,x0:x1+1]=np.rint((1-t)*block+t*fill).clip(0,255).astype('uint8')
# Tighten the four existing rounded crop corners with row-matched shell material.
# The original file leaves a few black pixels inside the stated editor crop.
corner_mask=np.zeros(a.shape[:2],bool)
for y_start,y_end in [(73,100),(1363,1390)]:
    for y in range(y_start,y_end):
        for left,right in [(57,84),(1038,1065)]:
            for x in range(left,right):
                if a[y,x].max()<25:
                    candidates=np.flatnonzero(a[y,57:1065].max(axis=1)>=50)+57
                    source=candidates[np.argmin(np.abs(candidates-x))]
                    a[y,x]=a[y,source]
                    corner_mask[y,x]=True
Image.fromarray(a).save(path,optimize=True)
(folder/'DeviceShell-editor-after.png').write_bytes(path.read_bytes())
orig=np.array(im); mask=np.ones(orig.shape[:2],bool);mask[y0:y1+1,x0:x1+1]=False
mask[corner_mask]=False
assert np.array_equal(orig[mask],a[mask])
for x,y in [(57,73),(1064,73),(57,1389),(1064,1389)]:
    assert a[y,x].max()>=50
print('PASS: only glass repair and four corner masks changed; opaque shell material reaches every crop corner.')
