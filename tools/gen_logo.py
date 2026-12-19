"""Render logo.png from the same design as logo.svg (preview asset)."""
import math
import os
from PIL import Image, ImageDraw, ImageFont

W, H = 640, 200
img = Image.new("RGB", (W, H), (0, 0, 0))
d = ImageDraw.Draw(img)

cx, cy, r = 100, 100, 62
# Ring with a gap (drawn as an arc).
d.arc([cx - r, cy - r, cx + r, cy + r], start=-55 + 0, end=305, fill=(0x2F, 0xD3, 0xC0), width=10)
# H bars and accent crossbar.
d.rounded_rectangle([cx - 30, cy - 34, cx - 20, cy + 34], radius=3, fill=(0xEA, 0xEF, 0xF7))
d.rounded_rectangle([cx + 20, cy - 34, cx + 30, cy + 34], radius=3, fill=(0xEA, 0xEF, 0xF7))
d.rectangle([cx - 20, cy - 6, cx + 20, cy + 6], fill=(0x2F, 0xD3, 0xC0))
d.ellipse([cx - 6, cy - 6, cx + 6, cy + 6], fill=(0, 0, 0))

font = ImageFont.truetype(r"C:\Windows\Fonts\DejaVuSans-Bold.ttf", 86)
d.text((200, 122), "HyNIX", font=font, fill=(0xEA, 0xEF, 0xF7), anchor="ls")
small = ImageFont.truetype(r"C:\Windows\Fonts\DejaVuSans.ttf", 17)
d.text((204, 158), "HYPERTRACT OPERATING SYSTEM", font=small, fill=(0x6F, 0x86, 0xA8), anchor="ls")

out = os.path.join(os.path.dirname(__file__), "..", "logo.png")
img.save(out)
print("wrote", os.path.abspath(out))
