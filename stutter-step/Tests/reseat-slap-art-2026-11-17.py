"""Deterministic material extension and original-knob reseating for SS-3.
Only five feathered circular seats in the SLAP plate may differ. No corner changes.
Run from work/. The original is immutable once captured.
"""
from pathlib import Path
from PIL import Image
import numpy as np
import hashlib, json
import argparse
parser=argparse.ArgumentParser()
parser.add_argument('--screen-output',action='store_true',help='Omit the OUTPUT seat when its control lives on the LCD.')
parser.add_argument('--report-dir',type=Path,help='Write new evidence without replacing the original audit evidence.')
args=parser.parse_args()
root=Path('stutter-step')
folder=root/'Tests/art-before-after-2026-11-17'
folder.mkdir(parents=True,exist_ok=True)
report_folder=args.report_dir or folder
report_folder.mkdir(parents=True,exist_ok=True)
target=root/'Assets/DeviceShell-fullbleed.png'
before=folder/'DeviceShell-before.png'
if not before.exists(): before.write_bytes(target.read_bytes())
src=Image.open(before).convert('RGBA'); a=np.array(src).astype(float); out=a.copy()
H,W=out.shape[:2]; yy,xx=np.mgrid[:H,:W]
# Solve a harmonic extension of the plate's own boundary lighting into the old
# seats. This has no seam/flat panel and leaves all pixels outside the seat masks intact.
allowed=np.zeros((H,W),bool)
def blend(layer,mask):
 global out,allowed
 out=out*(1-mask[...,None])+layer*mask[...,None]
 allowed|=mask>0
hole=np.zeros((H,W),bool)
for cx in (460,583,707,833):
 hole|=((xx-cx)/61.)**2+((yy-1119)/63.)**2<1
region=a[1054:1184,397:897].copy()
inside=hole[1054:1184,397:897]
# Initialize with adjacent mint; Jacobi relaxation converges to the surrounding
# acrylic illumination, including the gentle vertical falloff and edge shading.
region[inside]=np.mean(a[1060:1178,210:355],axis=(0,1))
for iteration in range(5000):
 neighbours=(region[:-2,1:-1]+region[2:,1:-1]+region[1:-1,:-2]+region[1:-1,2:])*.25
 centre=region[1:-1,1:-1];keep=inside[1:-1,1:-1]
 centre[keep]=neighbours[keep]
out[1054:1184,397:897]=region
allowed|=hole
# Move each existing knob intact; its circles and light direction stay unchanged.
for old,new in ((460,432),(583,540),(707,648),(833,756)):
 layer=np.roll(a,new-old,axis=1)
 d=np.sqrt(((xx-new)/58.)**2+((yy-1119)/61.)**2)
 mask=np.clip((1-d)/.09,0,1)
 blend(layer,mask)
# Round 3 restores OUTPUT to the screen; replay the existing material fill and
# four knob seats exactly, omitting only the later OUTPUT-seat compositing step.
if not args.screen_output:
 patch=src.crop((399,1057,521,1181)).resize((76,77),Image.Resampling.LANCZOS)
 layer=Image.fromarray(np.clip(np.rint(out),0,255).astype('uint8'))
 layer.paste(patch,(828,1084))
 layer=np.array(layer).astype(float)
 d=np.sqrt(((xx-866)/37.)**2+((yy-1122)/38.)**2)
 blend(layer,np.clip((1-d)/.1,0,1))
result=np.clip(np.rint(out),0,255).astype('uint8');original=np.array(src)
assert np.array_equal(result[~allowed],original[~allowed])
# Assert the exact historical full-window crop remains fully opaque, corners included.
assert np.all(result[64:64+1259,67:67+990,3]==255)
Image.fromarray(result).save(target,optimize=True)
(report_folder/'DeviceShell-after.png').write_bytes(target.read_bytes())
Image.fromarray((allowed*255).astype('uint8')).save(report_folder/'changed-region-mask.png')
changed=np.any(result!=original,axis=2)
report={'source_sha256':hashlib.sha256(before.read_bytes()).hexdigest(),'after_sha256':hashlib.sha256(target.read_bytes()).hexdigest(),
        'changed_pixels':int(changed.sum()),'outside_mask_changed':int(changed[~allowed].sum()),'window_crop_fully_opaque':True,
        'old_centres':[460,583,707,833],'new_centres':[432,540,648,756],'output_centre':None if args.screen_output else [866,1122]}
(report_folder/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
# Review crop does not invoke JUCE/the editor.
Image.fromarray(result).crop((160,1025,962,1206)).save(report_folder/'slap-after-detail.png')
print(json.dumps(report))
