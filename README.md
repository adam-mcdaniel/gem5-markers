# gem5-markers

## Setup
### Prerequisites
Per gem5's README, you should look at [http://www.gem5.org/documentation/general_docs/building](http://www.gem5.org/documentation/general_docs/building) for what packages are required to compile gem5.

Additionally, for the full-system GPU simulations, you should ensure you have
KVM permissions. See more at [https://www.gem5.org/documentation/general_docs/using_kvm/](https://www.gem5.org/documentation/general_docs/using_kvm/). You do not need access to an AMD GPU to run configurations, but you might need one (or a docker container) to compile applications you'd like to run in gem5.

### Compiling gem5
For GPU simulations you will need to compile `VEGA_X86` using `scons -j$(nproc) build/VEGA_X86/gem5.opt` in the gem5 directory.

## Running GPU scripts

There are scripts in `gem5/configs/example` which will run GPU simulations
(e.g., `x86-mi300x-gpu.py`) based on the builtin gem5 stdlib components.

You can run from the root of gem5 directory by running
`build/VEGA_X86/gem5.opt configs/example/gem5_library/x86-mi300x-gpu.py
--image {IMAGE} --kernel {KERNEL}`.


To run GPU simulations, you will need to compile a disk image and kernel using
`gem5-resources`.

## Compiling GPU Disk Image + Kernel
In gem5-resources there are scripts you can use to compile a disk image and a
kernel for Ubuntu that has the AMD drivers and firmware required to run GPU
full-system (FS) simulations iwth the following:

```
cd gem5-resources/src/x86-ubuntu-gpu-ml/ && ./build.sh
```

Once done, the disk image and kernel will be in `gem5-resoruces/src/x86-ubuntu-gpu-ml`.

## Setting up GPU checkpoints
To make FS simulation less time consuming, you can setup checkpoints in your
GPU program. You should do this before the beginning of a GPU kernel/or after
a `deviceSynchronize()` call (because checkpoints don't save GPU state right
now). See below for an example, which generates a checkpoint in your gem5's
`m5out` folder. Please see [https://www.gem5.org/documentation/general_docs/m5ops/](https://www.gem5.org/documentation/general_docs/m5ops/) as a full reference.

### Example
```
#define GEM5
#ifdef GEM5
  m5op_addr = 0xFFFF0000;
#endif
int main() {
// ...
      map_m5_mem();
   newKernel<<<a,b,c>>>()
   #ifdef GEM5
     m5_checkpoint_addr()
     unmap_m5_addr() // use only when you are finished with `m5op` calls.
   #endif 
}
```

### Loading checkpoints
The stdlib scripts have a command-line argument `--checkpoint-directory`
which takes a directory with the checkpoint state (i.e., the folder starting
with `cpt.` and has `.pmem` files inside), which you can append the GPU config
files with.
