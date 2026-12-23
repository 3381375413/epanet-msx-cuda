# EPANET-MSX CUDA

This repository contains an EPANET-MSX implementation for multispecies water-quality simulation with concurrent CPU and GPU pipe reactions. In the main configuration, OpenMP processes boundary parcels on the CPU while CUDA processes GPU-resident core parcels. The solver completes the required state handoffs before CPU transport advances the network.

| Source directory | Implementation |
| --- | --- |
| [`GPU-FLOWFIX`](GPU-FLOWFIX) | Resident CPU/GPU reaction processing with GPU Active batching, FP64 and FP32 chemistry, and flow reversal handling across zero-flow intervals. Start here. |
| [`GPU-CANDIDATE`](GPU-CANDIDATE) | Experimental `PIPE_MIRROR` path. CUDA handles all pipe reactions and the CPU reads and updates a working mirror as needed for transport. Full qualification and production integration are pending. |

See the [Chinese source guide](CODE_GUIDE.zh-CN.md) for the water-quality step, CPU/GPU scheduling, state handoffs and CUDA entry points. Each snapshot includes the EPANET 2.2 hydraulic engine and the relevant component tests. The [SHA-256 manifest](source_sha256.csv) identifies the snapshot files.

## Build on Windows

Use a Visual Studio C++ toolchain, CMake and the NVIDIA CUDA Toolkit. Run an out-of-source build from the repository root.

```powershell
cmake -S GPU-FLOWFIX -B build/flowfix -A x64
cmake --build build/flowfix --config Release
cmake --install build/flowfix --config Release
```

For MSX inputs that specify `COMPILER VC`, copy [`runvc.bat`](runvc.bat) into the simulation working directory before launching `runepanetmsx.exe`.

## Licenses

The source directories retain their original license and attribution files. See the [EPANET-MSX license](GPU-FLOWFIX/license.txt), [EPANET-MSX authors](GPU-FLOWFIX/Doc/AUTHORS), [EPANET engine license](GPU-FLOWFIX/EPANET2.2/SRC_engines/LICENSE), and [EPANET engine contributors](GPU-FLOWFIX/EPANET2.2/SRC_engines/CONTRIBUTORS).
