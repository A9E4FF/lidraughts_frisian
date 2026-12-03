#!/usr/bin/env python3
# Generates the 12x12 (_144) board images from the 10x10 (_100) ones. Usage: bin/gen-board-images-144.py public/images/board
import sys, os, re
from PIL import Image
d = sys.argv[1]
# JPG: rebuild a 12x12 grid from the cells of the 10x10 image; cell (r,c) <- (r%10, c%10) keeps square colour parity
for f in sorted(os.listdir(d)):
    if f.endswith('_100.jpg'):
        src = Image.open(os.path.join(d, f)).convert('RGB')
        W, H = src.size
        cw, ch = W / 10, H / 10
        cell = 128
        out = Image.new('RGB', (12 * cell, 12 * cell))
        for r in range(12):
            for c in range(12):
                sr, sc = r % 10, c % 10
                box = (round(sc * cw), round(sr * ch), round((sc + 1) * cw), round((sr + 1) * ch))
                out.paste(src.crop(box).resize((cell, cell), Image.LANCZOS), (c * cell, r * cell))
        out = out.resize((W, W), Image.LANCZOS)
        out.save(os.path.join(d, f.replace('_100.jpg', '_144.jpg')), quality=88, progressive=True, optimize=True)
        print('jpg', f)
# SVG: tile the 10x10 drawing four times and crop to a 12x12 viewBox (10 is even, so parity holds)
sd = os.path.join(d, 'svg')
for f in sorted(os.listdir(sd)):
    if f.endswith('_100.svg'):
        s = open(os.path.join(sd, f)).read()
        s = re.sub(r'<\?xml[^>]*\?>', '', s).strip()
        m = re.match(r'<svg([^>]*)>(.*)</svg>\s*$', s, re.S)
        attrs, body = m.group(1), m.group(2)
        assert 'viewBox="0 0 10 10"' in attrs, f
        ns = ' '.join(re.findall(r'xmlns(?::\w+)?="[^"]*"', attrs))
        tiles = ''.join('<svg x="%d" y="%d" width="10" height="10" viewBox="0 0 10 10">%s</svg>' % (x, y, body) for (x, y) in [(0,0),(10,0),(0,10),(10,10)])
        out = '<svg %s viewBox="0 0 12 12" shape-rendering="crispEdges">%s</svg>\n' % (ns, tiles)
        open(os.path.join(sd, f.replace('_100.svg', '_144.svg')), 'w').write(out)
        print('svg', f)
