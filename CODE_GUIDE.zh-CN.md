## 阅读顺序

| 顺序 | 文件与入口 | 可以看到什么 |
| --- | --- | --- |
| 1 | [`msxqual.c`](GPU-FLOWFIX/src/solver/msxqual.c)，`transport`，第 1178 行 | 水质子步如何衔接 `beginStep`、`React`、`completeHandoffs`、`Advect` 和混合输运。第 1621 行处理停流后恢复时的物理反向。 |
| 2 | [`msxchem.c`](GPU-FLOWFIX/src/solver/msxchem.c)，`MSXchem_react`，第 272 行 | 先提交 GPU 任务，再运行 CPU OpenMP 边界循环，最后在 `finishCore` 等待 GPU 完成。CPU 边界反应的具体入口在第 986 行。 |
| 3 | [`msxresident_runtime.c`](GPU-FLOWFIX/src/solver/msxresident_runtime.c)，`beginStep`，第 852 行 | 观察 `completeHandoffs`、`submitCore` 和 `finishCore` 如何接收本步分区、管理批次并发布完成状态。 |
| 4 | [`msxsegment_storage.c`](GPU-FLOWFIX/src/solver/msxsegment_storage.c)，`MSXsegStorage_hybridRebalanceAll`，第 3107 行 | 管道端部与 Core 如何重新划分、水团如何在两侧交接，以及分区视图如何增量更新。固定容量和溢出规则见 [`msxresident_capacity.c`](GPU-FLOWFIX/src/solver/msxresident_capacity.c)。 |
| 5 | [`msxgpu.c`](GPU-FLOWFIX/src/solver/msxgpu.c)，`submitResidentCoreHydInternal`，第 3224 行 | CUDA stream 上的 ROS2、EQUIL 和 FORMULA 提交顺序。Active 批次展开及完成事件见 [`msxresident_core_cuda.cu`](GPU-FLOWFIX/src/solver/msxresident_core_cuda.cu)，CPU 的 ROS2 实现见 [`ros2.c`](GPU-FLOWFIX/src/solver/ros2.c)。 |
| 6 | [`msxreduction_ledger.c`](GPU-FLOWFIX/src/solver/msxreduction_ledger.c)，`MSXreduction_begin`，第 18 行 | 如何核对每步预期、提交及实际完成的 CPU/GPU 水团数。 |

看完主线后，可对照候选版的 [`msxpipe_mirror.c`](GPU-CANDIDATE/src/solver/msxpipe_mirror.c)。从 `MSXpipeMirror_plan`、`MSXpipeMirror_refresh` 和 `MSXpipeMirror_commit` 顺读，能看到 `PIPE_MIRROR` 如何由 GPU 执行全管道反应、CPU 按需读取镜像并提交输运阶段的字段变更。候选版也保留常规 Resident 路径，便于在同一份源码里对照两种模式。
