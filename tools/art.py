"""art.py <title screen .ppm (512 x 216, logo in the middle)> <main menu .ppm (logo on the left)> : icon and launcher pictures from the game's own title screen"""
import sys, struct, os
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance, ImageChops
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../symbian/data/')
A, B = [Image.open(f).convert('RGB') for f in sys.argv[1:3]]
def save565(im, name):
    w, h = im.size; p = [[float(v) for v in c] for c in im.getdata()]; out = bytearray()
    for y in range(h):
        for x in range(w):
            c = p[y * w + x]; q = []
            for k, n in enumerate((31, 63, 31)):
                v = max(0, min(255, c[k])); i = int(v * n / 255 + .5); q.append(i); e = v - i * 255 / n
                for dx, dy, f in ((1, 0, 7 / 16), (-1, 1, 3 / 16), (0, 1, 5 / 16), (1, 1, 1 / 16)):
                    if 0 <= x + dx < w and y + dy < h: p[(y + dy) * w + x + dx][k] += e * f
            out += struct.pack('<H', q[0] << 11 | q[1] << 5 | q[2])
    open(D + name, 'wb').write(out)
def cut(im, box):                                           # the coloured logo without the grey flag; what is enclosed by colour (eyes, teeth, letters) stays
    im = im.crop(box); w, h = im.size; m = Image.new('L', (w + 16, h + 16), 0); m.paste(Image.eval(Image.merge('RGB', im.split()).convert('HSV').split()[1], lambda s: 255 if s > 70 else 0), (8, 8))
    m = m.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.MinFilter(3)); ImageDraw.floodfill(m, (0, 0), 128); m = m.point(lambda v: 0 if v == 128 else 255).crop((8, 8, w + 8, h + 8))
    im = im.convert('RGBA'); im.putalpha(m); return im
def fit(im, w, h):                                          # premultiplied enlargement, so no grey edge
    r, g, b, a = im.split(); k = [ImageChops.multiply(c, a).resize((w, h), Image.LANCZOS) for c in (r, g, b)]; a2 = a.resize((w, h), Image.LANCZOS); return Image.merge('RGB', k), a2
def over(bg, lay, pos):
    rgb, a = lay; full = Image.new('RGB', bg.size); full.paste(rgb, pos); fa = Image.new('L', bg.size); fa.paste(a, pos); inv = ImageChops.invert(fa); return ImageChops.add(ImageChops.multiply(bg, Image.merge('RGB', (inv,) * 3)), full)
flag = A.crop((0, 0, 92, 110)).resize((320, 240), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2))
def tint(im, f): r, g, b = im.split(); W, H = im.size; o = Image.new('RGB', im.size); q = im.convert('L').load(); p = o.load(); [p.__setitem__((x, y), tuple(int(min(255, q[x, y] * c)) for c in f(x / W, y / H))) for y in range(H) for x in range(W)]; return o
def light(x, y): t = max(0, min(1, (x - .30) / .25)); d = .95 - .72 * t; return d * (1 - .15 * t), d * (1 - .1 * t), d * (1 + .5 * t)
logo = cut(A, (0, 0, 512, 216)); bx = logo.getbbox(); logo = logo.crop(bx); w = 150; h = round(w * logo.height * (240 / 216) / (logo.width * .625))
bg = over(tint(flag, light), fit(logo, w, h), (2, (240 - h) // 2)); save565(bg, 'ui0.bin'); bg.save(D + '../../build/ui0.png')
b2 = tint(flag.filter(ImageFilter.GaussianBlur(2)), lambda x, y: (.20, .22, .38)); p = Image.new('RGB', b2.size, (6, 8, 24)); m = Image.new('L', b2.size); d = ImageDraw.Draw(m); d.rounded_rectangle((6, 36, 313, 215), 5, fill=150); b2.paste(p, (0, 0), m); d = ImageDraw.Draw(b2); d.rounded_rectangle((6, 36, 313, 215), 5, outline=(70, 90, 170)); d.line((8, 31, 200, 31), fill=(255, 190, 40)); save565(b2, 'ui1.bin'); b2.save(D + '../../build/ui1.png')
l = cut(A, (0, 0, 512, 216)); l = l.crop(l.getbbox()); w = 68; h = round(w * l.height * (240 / 216) / (l.width * .625)); h = min(h, 68); rgb, a = fit(l, w, h); ic = Image.new('RGB', (68, 68)); im = Image.new('L', (68, 68)); un = Image.composite(rgb, rgb, a); ic.paste(un, (0, (68 - h) // 2)); im.paste(a, (0, (68 - h) // 2)); ic.save(D + 'icon.bmp'); im.save(D + 'icon_mask.bmp')
pv = Image.new('RGB', (320 * 2 + 140, 240), (90, 90, 90)); pv.paste(bg, (0, 0)); pv.paste(b2, (320, 0)); pv.paste(Image.composite(ic, Image.new('RGB', (68, 68), (40, 60, 90)), im).resize((136, 136), 0), (642, 50)); pv.save(D + '../../build/art.png')
