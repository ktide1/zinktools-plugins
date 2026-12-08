"""Pack native-host RGB frames into one local JPEG filmstrip per preset."""
from pathlib import Path
import argparse
import numpy as np
from PIL import Image

parser = argparse.ArgumentParser()
parser.add_argument('frames', type=Path, help='Directory produced by the previews host mode')
args = parser.parse_args()
dest = Path(__file__).parent / 'assets'
dest.mkdir(exist_ok=True)
files = sorted(args.frames.glob('*.rgb'))
assert len(files) == 216
entries = []
for slot in range(216):
    frames = np.fromfile(args.frames / f'{slot}.rgb', dtype=np.uint8).reshape(16, 216, 384, 3)
    signals = frames.max(axis=3)
    # Frame the whole motion once so the preview camera never jumps to track a drop.
    level = max(4., np.percentile(signals.max(axis=0), 99) * .13)
    ys, xs = np.where(signals.max(axis=0) > level)
    x0,x1 = np.percentile(xs,[1,99]); y0,y1 = np.percentile(ys,[1,99])
    width = min(384, max(120,(x1-x0)*1.25,(y1-y0)*16/9*1.25))
    height = width*9/16
    left = np.clip((x0+x1-width)/2,0,384-width)
    top = np.clip((y0+y1-height)/2,0,216-height)
    bounds = tuple(map(round,(left,top,left+width,top+height)))
    # Preview exposure lifts faint spray and dust without clipping the flame cores.
    bright = np.percentile(signals[signals>2], 90)
    gain = np.clip(145/max(6,bright), 1, 4)
    lin = np.arange(256)/255
    lut = np.rint(255*gain*lin/(1+(gain-1)*lin)).astype(np.uint8)
    strip = Image.new('RGB',(4*256,4*144))
    scores = signals.reshape(16,-1).mean(axis=1)
    poster = int(np.argmax(scores))
    for k in range(16):
        img = Image.fromarray(lut[frames[(k+poster)%16]]).crop(bounds)
        strip.paste(img.resize((256,144),Image.Resampling.LANCZOS),((k%4)*256,(k//4)*144))
    name = f'p{slot:03}.jpg'
    strip.save(dest/name, quality=88, subsampling=0, optimize=True)
    entries.append(f'{1000+slot} RCDATA "assets/{name}"')
    poster_name = f's{slot:03}.jpg'
    strip.crop((0,0,256,144)).save(dest/poster_name, quality=90, subsampling=0)
    entries.append(f'{2000+slot} RCDATA "assets/{poster_name}"')
(dest.parent/'previews.rc').write_text('\n'.join(entries)+'\n',encoding='ascii')
