# gem5-markers

Turn Nugget-selected regions into gem5 checkpoints (CPU, and GPU via gem5 GPUFS).

## Pipeline

```
Frontier (real HW)                          ExCL (KVM host)                         gem5 (anywhere)
------------------                          ---------------                         ---------------
1. Nugget analysis build + run    ->  2. select regions (SimPoint/  ->  3. phase-bound build    ->  5. restore each
   (IR-interval BBVs, tapir GPU         notebook) -> phasebound-          with hooks/gem5-            checkpoint in
   library vectors)                     markers.csv (warmup,start,        checkpoint.c                timing/O3 +
                                        end per region)                4. run in gem5 FS, KVM CPU     GPU model, stats
                                                                          fast-forward -> m5 ckpt     between markers
```

- Markers are the existing Nugget phase-bound markers (basic block + execution count),
  so regions are the same ones validated on hardware.
- `hooks/gem5-checkpoint.c` is a drop-in for `toolchain/Nugget/hooks/phase-bound.c`:
  warmup marker -> `m5 checkpoint`; start -> `resetstats`+`workbegin`; end -> `workend`+`dumpstats`+`exit`.
  Uses address-based m5ops (required under KVM). `NUGGET_GEM5_MODE=off` runs the same binary on real hardware.
- GPU queue is drained before the checkpoint so no kernel/DMA is in flight.

## GPU side

- AMD (Frontier MI250X = gfx90a): gem5 GPUFS models MI200 (`configs/example/gpufs/mi200.py`) with
  KVM CPU fast-forward and checkpoint/restore. The GPU state is part of the same checkpoint.
- NVIDIA: gem5 has no NVIDIA GPU model. The per-region "GPU checkpoint" there is the region's
  kernel trace/launch list for Accel-Sim (as in the V100/A100 work).

## Status

- [x] gem5 v26.0.0.0 stable cloned at ~/work/gem5
- [ ] gem5 build (VEGA_X86 = X86 CPU + AMD GPU), m5 util (x86, addr ops)
- [ ] KVM access on an ExCL node (`/dev/kvm` is root:kvm 0660 on oswald00; hom not in `kvm`)
- [ ] disk image + kernel with ROCm for GPUFS (gem5-resources)
- [ ] hook built into one app's phase-bound executable, checkpoint taken, restored, stats checked

## Known constraints (gem5 v26.0)

- GPUFS checkpoints need `--disable-avx` (AVX state is not checkpointed); ROCm then takes non-AVX paths in the guest.
- Upstream `mi200.py` takes its checkpoint after the amdgpu driver loads but before the app starts.
  A checkpoint in the middle of a GPU app (live HSA queues) is what this repo needs, and it is untested upstream.
  First milestone: show a mid-app checkpoint restores and the app finishes with correct output.
- The hook is merged as bitcode by the Nugget pass; the final link needs `libm5.a` and `-I<gem5>/include`.
