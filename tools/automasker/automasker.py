"""ZT Auto Masker engine: one character image in, one transparent PNG per body part out (hidden areas painted in).

    python automasker.py <image> <job folder> [profile] [speed] [face]

profile: 5090 | 3060 | low   (default: the one in profile.txt next to this file)
speed:   quality (30 steps, the original) | balanced (20 steps) | fast (12 steps); the two faster ones
         use the deterministic DPM++ 2M Karras sampler, which holds up at low step counts
face:    full (face pass at the same steps) | quick (face pass at 8 steps)

Runs See-through (Apache-2.0, github.com/shitagaki-lab/see-through; weights OpenRAIL++ on Hugging Face),
then crops every layer back to the input image's exact size and position and writes:
    <job>/layers/NN <part>.png     back to front
    <job>/layers/order.txt         one file name per line, back to front
"""
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
HOME = HERE.parent
ST = HOME / 'see-through'

PROFILES = {
    # 24 GB and up: full precision, nothing swapped out of the GPU
    '5090': dict(script='inference/scripts/inference_psd.py', args=[], steps_arg='--inference_steps'),
    # 12 GB: full precision, model pieces swapped to system RAM while they wait (overlapped with compute
    # on a side CUDA stream by zt_infer.py)
    '3060': dict(script='inference/scripts/inference_psd.py', args=['--group_offload'], steps_arg='--inference_steps'),
    # 6-8 GB: full weights swapped block by block into the GPU, smaller working size
    'low': dict(script='inference/scripts/inference_psd_blockswap.py', args=['--resolution', '1024'], steps_arg='--num_inference_steps'),
}
SPEEDS = {'quality': (30, 'default'), 'balanced': (20, 'dpmpp_2m'), 'fast': (12, 'dpmpp_2m')}
OFFLOAD_BLOCKS = int(os.environ.get('ZTAM_OFFLOAD_BLOCKS', '1'))
FIX_ORDER = [('irides', 'eyewhite')]          # irides must sit above the eye whites


def log(msg):
    print(time.strftime('%H:%M:%S'), msg, flush=True)


def main():
    if len(sys.argv) < 3:
        print(__doc__); return 2
    img, job = Path(sys.argv[1].strip('"')), Path(sys.argv[2].strip('"'))
    prof = (sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] not in ('', 'auto') else
            (HOME / 'profile.txt').read_text().strip() if (HOME / 'profile.txt').is_file() else '3060')
    if prof not in PROFILES:
        prof = '3060'
    speed = (sys.argv[4] if len(sys.argv) > 4 else 'quality').lower()
    if speed not in SPEEDS:
        speed = 'quality'
    face = (sys.argv[5] if len(sys.argv) > 5 else 'full').lower()
    steps, sampler = SPEEDS[speed]
    job.mkdir(parents=True, exist_ok=True)
    from PIL import Image
    import numpy as np

    src = job / 'input.png'
    im = Image.open(img).convert('RGBA')
    W, H = im.size
    im.save(src)
    out = job / 'seethrough'
    shutil.rmtree(out, ignore_errors=True)
    models = (HOME / 'models.txt').read_text().strip() if (HOME / 'models.txt').is_file() else str(HOME / 'models')
    env = dict(os.environ, HF_HUB_CACHE=models, PYTHONUTF8='1', TORCH_HOME=str(HOME / 'models' / 'torch'),
               TMP=str(HOME / 'tmp'), TEMP=str(HOME / 'tmp'))
    (HOME / 'tmp').mkdir(exist_ok=True)
    p = PROFILES[prof]
    cmd = [sys.executable, str(HERE / 'zt_infer.py'), '--zt_script', p['script'], '--zt_blocks', str(OFFLOAD_BLOCKS), '--zt_stream', os.environ.get('ZTAM_OFFLOAD_STREAM', '0'),
           '--zt_sampler', sampler, '--zt_head_steps', str(8 if face == 'quick' else 0), '--',
           '--srcp', str(src.resolve()), '--save_to_psd', '--save_dir', str(out.resolve()), p['steps_arg'], str(steps)] + p['args']
    log('profile %s, speed %s (%d steps), face pass %s: running See-through (this is the long part)' % (prof, speed, steps, face))
    r = subprocess.run(cmd, cwd=ST, env=env)
    lay = out / 'input'
    if r.returncode != 0 or not lay.is_dir():
        log('See-through failed (exit %s). Out of GPU memory is the usual cause: try a lower profile.' % r.returncode)
        return 3

    # back-to-front order from the PSD, with known fixes
    order = []
    psd = out / 'input.psd'
    if psd.is_file():
        try:
            from psd_tools import PSDImage
            order = [l.name for l in PSDImage.open(psd).descendants() if not l.is_group()]
        except Exception as e:
            log('could not read layer order from the PSD (%s); using file order' % e)
    if not order:
        order = sorted(f.stem for f in lay.glob('*.png') if not f.stem.endswith('_depth'))
    for top, under in FIX_ORDER:
        if top in order and under in order and order.index(top) < order.index(under):
            order.remove(top); order.insert(order.index(under) + 1, top)

    # where the input sits inside See-through's square canvas
    sq = np.array(Image.open(lay / 'src_img.png').convert('RGBA'))
    ys, xs = np.nonzero(sq[..., 3] > 0)
    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1

    dst = job / 'layers'
    shutil.rmtree(dst, ignore_errors=True); dst.mkdir()
    names = []
    for i, n in enumerate(order):
        f = lay / (n + '.png')
        if not f.is_file():
            continue
        a = Image.open(f).convert('RGBA')
        if np.array(a)[..., 3].max() < 16:
            continue
        a = a.crop((x0, y0, x1, y1)).resize((W, H), Image.Resampling.LANCZOS)
        name = '%02d %s.png' % (len(names) + 1, n)
        a.save(dst / name)
        names.append(name)
    (dst / 'order.txt').write_text('\n'.join(names) + '\n', encoding='utf8')
    log('wrote %d layers to %s' % (len(names), dst))
    return 0


if __name__ == '__main__':
    sys.exit(main())
