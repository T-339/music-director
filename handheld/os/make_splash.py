"""make_splash.py: the Music Director system's start-up picture, the same size and kind as OpenDingux's own
(640 x 480 greyscale; the firmware's fbsplash fits it to the screen).
    python3 make_splash.py out.png"""
import sys
from PIL import Image, ImageDraw, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
img = Image.new('L', (640, 480), 0)
d = ImageDraw.Draw(img)
try:
    big, small = ImageFont.truetype(FONT, 64), ImageFont.truetype(FONT, 30)
except OSError:
    big = small = ImageFont.load_default()

def centre(y, text, font, fill):
    w = d.textlength(text, font=font)
    d.text(((640 - w) / 2, y), text, font=font, fill=fill)

# four pads, as on the Pads screen
for i in range(4):
    x = 640 // 2 - 2 * 46 + i * 46 + 4
    d.rounded_rectangle([x, 110, x + 38, 148], radius=6, fill=255 if i != 2 else 140)
centre(185, 'Music', big, 255)
centre(255, 'Director', big, 255)
centre(375, 'Starting…', small, 130)
img.save(sys.argv[1])
