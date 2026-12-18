"""Grid contact sheet of one run's snaps: grid.py <run> [cols] [width] -> work/snaps/<run>_grid.png"""
import glob, os, sys
from PIL import Image, ImageDraw
run = sys.argv[1]; cols = int(sys.argv[2]) if len(sys.argv) > 2 else 5; W = int(sys.argv[3]) if len(sys.argv) > 3 else 384
H = W * 9 // 16
files = sorted(glob.glob(f'work/snaps/{run}/*.png'))
rows = (len(files) + cols - 1) // cols
sheet = Image.new('RGB', (cols * W, rows * H))
for i, f in enumerate(files):
    im = Image.open(f).convert('RGB').resize((W, H)); d = ImageDraw.Draw(im)
    label = os.path.basename(f)[:-4]; d.rectangle((0, 0, 7 * len(label) + 6, 14), fill=(0, 0, 0)); d.text((3, 2), label, fill=(255, 255, 0))
    sheet.paste(im, ((i % cols) * W, (i // cols) * H))
out = f'work/snaps/{run}_grid.png'; sheet.save(out); print(out)
