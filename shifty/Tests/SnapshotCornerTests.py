#!/usr/bin/env python3
"""Console-only material checks on Claude's PNGs; never opens a JUCE GUI.

Run from work/: python3 shifty/Tests/SnapshotCornerTests.py
An optional argument selects another --audit-ui output directory.
"""
from pathlib import Path
import sys

from PIL import Image


def matches(actual, material, dimmed):
    expected = tuple(round(c * 0.32) for c in material[:3]) if dimmed else material[:3]
    return (actual[3] == 255 and material[3] == 255 and max(material[:3]) >= 25
            and all(abs(a - b) <= 1 for a, b in zip(actual[:3], expected)))


def main():
    root = Path(__file__).resolve().parents[1]
    shots = Path(sys.argv[1]) if len(sys.argv) > 1 else root / 'Tests/Results/audit-2026-11-17'
    art = Image.open(root / 'Assets/DeviceShell-editor.png').convert('RGBA')
    corners = [('top-left', (57, 73)), ('top-right', (1064, 73)),
               ('bottom-left', (57, 1389)), ('bottom-right', (1064, 1389))]
    checks = failures = 0

    def expect(ok, description):
        nonlocal checks, failures
        checks += 1
        if not ok:
            failures += 1
            print('FAIL', description)

    # Positive and negative controls: dimmed acrylic passes, an opaque navy panel,
    # transparent pixel or black backdrop fails, even when INFO is open.
    for name, source in corners:
        material = art.getpixel(source)
        for dimmed in (False, True):
            expected = tuple(round(c * .32) for c in material[:3]) + (255,) if dimmed else material
            expect(matches(expected, material, dimmed), f'{name}: legitimate acrylic, INFO={dimmed}')
            for bad in [(0, 0, 0, 255), (16, 21, 43, 255), expected[:3] + (0,)]:
                expect(not matches(bad, material, dimmed), f'{name}: rejects {bad}, INFO={dimmed}')

    files = sorted(shots.glob('*.png'))
    expect(bool(files), f'PNG snapshots found in {shots}')
    for path in files:
        im = Image.open(path).convert('RGBA')
        w, h = im.size
        dimmed = '-info-top' in path.stem or '-info-bottom' in path.stem
        for (name, source), pixel in zip(corners, [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)]):
            actual, material = im.getpixel(pixel), art.getpixel(source)
            expect(matches(actual, material, dimmed),
                   f'{path.name} {name} pixel {pixel}: actual={actual}, shell={material}, INFO={dimmed}')
    print(f'Snapshot corners: {len(files)} PNGs, {checks} checks, {failures} failures.')
    return int(failures != 0)


if __name__ == '__main__':
    raise SystemExit(main())
