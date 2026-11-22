import sys
from PIL import Image
# usage: crop.py src.png out.png x y w h   (logical 1600x900 coords, image is 2x)
src, out, x, y, w, h = sys.argv[1], sys.argv[2], *map(int, sys.argv[3:7])
im = Image.open(src)
s = im.width / float(sys.argv[7]) if len(sys.argv) > 7 else im.width / 1600
im.crop((int(x*s), int(y*s), int((x+w)*s), int((y+h)*s))).save(out)
