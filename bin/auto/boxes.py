"""boxes.py <capture.png> <x,y> ...  -> for each checkbox control (Wine screen coords of its top-left)
print the count of dark pixels in its tick-box glyph. Image origin = Flasher window origin (0,33), 2x."""
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L'); W, H = im.size
out = []
for a in sys.argv[2:]:
    x, y = map(int, a.split(','))
    px, py = (x - 0) * 2, (y - 33) * 2
    box = im.crop((px + 8, py + 6, px + 56, py + 44))      # generous area around the glyph
    dark = sum(1 for v in box.getdata() if v < 90)
    out.append(dark)
print(W, H, ' '.join(map(str, out)))
