"""make_atlas.py <light.ttf> <regular.ttf> <out>: glyphs and icons for the Manager as one 8-bit picture.
File (big endian): 'ATL1', width, height, then per glyph x y w h ox oy advance (int16), then the pixels."""
import struct, sys
from PIL import Image, ImageDraw, ImageFont

FIRST, LAST = 0x20, 0x17F
SIZES = [(sys.argv[1], 50), (sys.argv[2], 26), (sys.argv[2], 20)]
W, H = 1024, 1024

def icon(name):
    k = 8; im = Image.new('L', (96 * k, 96 * k)); d = ImageDraw.Draw(im)
    def s(*v): return [x * k for x in v]
    if name == 'pad':
        d.rounded_rectangle(s(12, 26, 84, 62), 17 * k, 255)
        d.polygon(s(13, 44, 6, 72, 12, 78, 20, 76, 34, 58, 62, 58, 76, 76, 84, 78, 90, 72, 83, 44), 255)
        d.ellipse(s(24, 35, 38, 49), 0); d.ellipse(s(52, 48, 63, 59), 0)
        d.rectangle(s(36, 51, 45, 55), 0); d.rectangle(s(38.5, 48.5, 42.5, 57.5), 0)
        for x, y in ((67, 33), (61, 39), (73, 39), (67, 45)): d.ellipse(s(x, y, x + 5, y + 5), 0)
    elif name == 'phones':
        d.arc(s(16, 14, 80, 78), 180, 360, 255, 7 * k)
        d.rectangle(s(16, 44, 23, 56), 255); d.rectangle(s(73, 44, 80, 56), 255)
        d.rounded_rectangle(s(14, 52, 32, 82), 5 * k, 255); d.rounded_rectangle(s(64, 52, 82, 82), 5 * k, 255)
    elif name == 'keyboard':
        d.rounded_rectangle(s(8, 28, 88, 70), 5 * k, 255)
        for y in (35, 46):
            for x in range(15, 80, 10): d.rectangle(s(x, y, x + 6, y + 6), 0)
        d.rectangle(s(28, 57, 68, 63), 0)
    elif name == 'mouse':
        d.rounded_rectangle(s(28, 12, 68, 84), 20 * k, 255); d.rounded_rectangle(s(45, 22, 51, 40), 3 * k, 0)
    elif name == 'search':
        d.ellipse(s(14, 14, 62, 62), outline=255, width=7 * k); d.line(s(56, 56, 80, 80), 255, 10 * k)
    elif name == 'speaker':
        d.polygon(s(12, 36, 28, 36, 48, 18, 48, 78, 28, 60, 12, 60), 255)
        for r in (14, 26, 38): d.arc(s(46 - r, 48 - r, 46 + r + 4, 48 + r), -45, 45, 255, 6 * k)
    elif name == 'dot':
        d.ellipse(s(2, 2, 94, 94), 255)
    return im.resize((96, 96), Image.LANCZOS)

atlas = Image.new('L', (W, H)); recs = []; x = y = 4; row = 0
atlas.paste(255, (0, 0, 3, 3))  # solid pixels for plain rectangles
def put(im, ox, oy, adv):
    global x, y, row
    w, h = im.size
    if x + w + 2 > W: x, y, row = 4, y + row + 2, 0
    assert y + h < H, 'atlas is full'
    atlas.paste(im, (x, y)); recs.append((x, y, w, h, ox, oy, adv)); x += w + 2; row = max(row, h)
for path, size in SIZES:
    f = ImageFont.truetype(path, size)
    for c in range(FIRST, LAST + 1):
        b = f.getbbox(chr(c)); w, h = max(b[2] - b[0], 1), max(b[3] - b[1], 1)
        im = Image.new('L', (w, h)); ImageDraw.Draw(im).text((-b[0], -b[1]), chr(c), 255, f)
        put(im, b[0], b[1], round(f.getlength(chr(c))))
for n in ('pad', 'phones', 'keyboard', 'mouse', 'search', 'speaker', 'dot'): put(icon(n), 0, 0, 96)
with open(sys.argv[3], 'wb') as o:
    o.write(b'ATL1' + struct.pack('>HH', W, H))
    for r in recs: o.write(struct.pack('>7h', *r))
    o.write(atlas.tobytes())
print(len(recs), 'glyphs, last row', y + row)
if len(sys.argv) > 4: atlas.save(sys.argv[4])
