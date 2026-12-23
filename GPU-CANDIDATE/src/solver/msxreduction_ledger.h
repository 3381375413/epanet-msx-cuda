#ifndef MSX_REDUCTION_LEDGER_H
#define MSX_REDUCTION_LEDGER_H
#include <stdint.h>
int MSXreduction_begin(double end, double dt);
int MSXreduction_submitted(uint64_t rows, uint64_t token);
void MSXreduction_cpu(uint64_t rows, uint64_t coreWalked);
void MSXreduction_gpu(uint64_t rows);
void MSXreduction_cpuWall(double ms);
void MSXreduction_gpuFinishWall(double ms);
int MSXreduction_finish(int error);
void MSXreduction_close(void);
#endif
