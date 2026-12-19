"""The Studio's Aurora cover: windows/assets/studio_cover.webp (1888x1333, back | front) ->
windows/assets/studio_cover.asset, embedded in the Windows Studio (needs Pillow 12).
Aurora's flat cover is back 0-425, spine 425-475, front 475-900; the art has no spine."""
import io, os, struct, sys
from PIL import Image, ImageChops

A = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'windows', 'assets')
art = Image.open(os.path.join(A, 'studio_cover.webp')).convert('RGB')
assert art.size == (1888, 1333)
back, front = art.crop((0, 0, 944, 1333)), art.crop((944, 0, 1888, 1333))

flat = Image.new('RGB', (900, 600), (4, 8, 3))
flat.paste(back.resize((425, 600), Image.LANCZOS), (0, 0))
flat.paste(front.resize((425, 600), Image.LANCZOS), (475, 0))
title = Image.new('RGB', (340, 28))                    # the front's title on one line, read top to bottom
for box, x, w in (((184, 420, 712, 518), 0, 151), ((172, 520, 756, 610), 161, 179)):
    word = front.crop(box).resize((w, 28), Image.LANCZOS)
    title.paste(word.point(lambda v: max(0, v - 50) * 255 // 205), (x, 0))      # drops the scenery behind the letters
flat.paste(ImageChops.lighter(title, Image.new('RGB', title.size, (4, 8, 3))).rotate(-90, expand=True), (436, 130))
for x in (425, 474):                                                                # thin green edges
    flat.paste((60, 130, 10), (x, 0, x + 1, 600))

tex = Image.new('RGBA', (1024, 640), (0, 0, 0, 255))   # the texture's pitch and padded height
tex.paste(flat, (0, 0))
f = io.BytesIO()
tex.save(f, 'DDS', pixel_format='DXT5')
data = bytearray(f.getvalue()[128:])
assert len(data) == 0xA0000
data[0::2], data[1::2] = data[1::2], data[0::2]        # 8in16, the Xbox 360 order

head = bytearray(0x800)                                # same values as a cover saved by Aurora 0.7b.2
struct.pack_into('>5I', head, 0, 0x52584541, 1, len(data), 1 << 2, 0)
struct.pack_into('>16I', head, 0x14 + 2 * 0x40, 0, len(data), 0x4221EE34, 3, 1, 0, 0, 0, 0xFFFF0000, 0xFFFF0000,
                 0x08000002, 0x54, 0x4AE383, 0xD10, 0, 0xA00)
open(os.path.join(A, 'studio_cover.asset'), 'wb').write(head + data)
if len(sys.argv) > 1: flat.save(sys.argv[1])
