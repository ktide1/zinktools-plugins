"""ZT Auto Masker: runs a See-through inference script with ZinkTools speed settings applied at runtime.

    python zt_infer.py --zt_script <script.py> [--zt_blocks N] [--zt_stream 0|1] [--zt_sampler default|dpmpp_2m]
                       [--zt_head_steps N] -- <script arguments...>

Nothing in the See-through checkout is edited; the patches live only in this process:

* group offload (3060 / 5090 profiles): block transfers run on a side CUDA stream with pinned host memory,
  so the next block is copied while the current one computes (diffusers use_stream / record_stream).
  Same weights, same maths: the output is unchanged.
* sampler: "dpmpp_2m" switches the LayerDiff scheduler from DPM++ 2M SDE Karras to the deterministic
  DPM++ 2M Karras, which holds up far better at 12-20 steps.
* head steps: the separate face pass (eyes, mouth, brows...) can run with fewer steps than the body pass.
"""
import os
import runpy
import sys
import time


def take(argv, name, default):
    if name in argv:
        i = argv.index(name)
        v = argv[i + 1]
        del argv[i:i + 2]
        return v
    return default


def main():
    argv = sys.argv[1:]
    script = take(argv, '--zt_script', None)
    blocks = int(take(argv, '--zt_blocks', '1'))
    stream = take(argv, '--zt_stream', '1') == '1'
    sampler = take(argv, '--zt_sampler', 'default')
    head_steps = int(take(argv, '--zt_head_steps', '0'))
    if argv and argv[0] == '--':
        argv = argv[1:]
    if not script:
        print(__doc__)
        return 2

    import torch  # noqa: F401
    import diffusers
    from diffusers import DiffusionPipeline, DPMSolverMultistepScheduler
    import diffusers.pipelines.stable_diffusion_xl.pipeline_stable_diffusion_xl_img2img as sdxl_i2i

    # 1. overlapped offload
    orig_offload = DiffusionPipeline.enable_group_offload

    def enable_group_offload(self, onload_device, *a, **kw):
        kw['num_blocks_per_group'] = blocks
        if stream:
            kw.setdefault('use_stream', True)
            kw.setdefault('record_stream', True)
            kw.setdefault('non_blocking', True)
        try:
            r = orig_offload(self, onload_device, *a, **kw)
        except TypeError as e:   # an older diffusers without stream support
            print('[zt] streamed offload not available (%s); plain offload' % e, flush=True)
            r = orig_offload(self, onload_device, num_blocks_per_group=blocks)
        print('[zt] group offload: %d block(s) per group, stream=%s (%s)' % (blocks, stream, type(self).__name__), flush=True)
        return r
    DiffusionPipeline.enable_group_offload = enable_group_offload

    # 2 + 3. sampler and face-pass steps, at the point every LayerDiff pipeline asks for its timesteps
    orig_rt = sdxl_i2i.retrieve_timesteps
    calls = {}

    def retrieve_timesteps(scheduler, num_inference_steps=None, device=None, timesteps=None, sigmas=None, **kw):
        if isinstance(scheduler, DPMSolverMultistepScheduler):
            n = calls.get(id(scheduler), 0) + 1
            calls[id(scheduler)] = n
            if sampler == 'dpmpp_2m' and scheduler.config.algorithm_type != 'dpmsolver++':
                scheduler.register_to_config(algorithm_type='dpmsolver++', use_karras_sigmas=True)
                print('[zt] sampler: DPM++ 2M Karras', flush=True)
            if head_steps > 0 and n % 2 == 0 and num_inference_steps:
                print('[zt] face pass: %d steps (body pass used %d)' % (head_steps, num_inference_steps), flush=True)
                num_inference_steps = head_steps
            print('[zt] pass %d: %d steps' % (n, num_inference_steps), flush=True)
        return orig_rt(scheduler, num_inference_steps, device, timesteps=timesteps, sigmas=sigmas, **kw)
    sdxl_i2i.retrieve_timesteps = retrieve_timesteps

    script = os.path.abspath(script)
    sys.path.insert(0, os.path.dirname(script))
    sys.argv = [script] + argv
    t0 = time.time()
    try:
        runpy.run_path(script, run_name='__main__')
    finally:
        print('[zt] inference took %.1f s' % (time.time() - t0), flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
