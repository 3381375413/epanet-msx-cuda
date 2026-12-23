#ifndef MSXPIPE_MIRROR_H
#define MSXPIPE_MIRROR_H
#include <stdio.h>
#include "msxtypes.h"
#include "msxresident_core.h"
#include "msxresident_core_cuda.h"
enum { MSX_MIRROR_VOLUME=1, MSX_MIRROR_BULK_C=2, MSX_MIRROR_HISTORY=4, MSX_MIRROR_ALL=7 };
int MSXpipeMirror_enabled(void);
int MSXpipeMirror_failed(void);
int MSXpipeMirror_initialize(void);
int MSXpipeMirror_modelChange(void);
int MSXpipeMirror_plan(double);
int MSXpipeMirror_refresh(uint64_t);
int MSXpipeMirror_require(Pseg,uint32_t);
int MSXpipeMirror_mark(Pseg,uint32_t);
int MSXpipeMirror_commit(void);
int MSXpipeMirror_invalidate(int,const char*);
uint64_t MSXpipeMirror_epoch(void);
uint64_t MSXpipeMirror_runGeneration(void);
uint64_t MSXpipeMirror_fixedHostBytes(uint32_t);
void MSXpipeMirror_close(void);
void MSXpipeMirror_stepTime(double,double);
void MSXpipeMirror_submitted(uint64_t);
void MSXpipeMirror_gpuDone(uint64_t);
void MSXpipeMirror_cpuDone(uint64_t);
void MSXpipeMirror_created(Pseg);
void MSXpipeMirror_deleted(Pseg);
void MSXpipeMirror_noflowRead(void);
void MSXpipeMirror_event(const char*,Pseg);
void MSXpipeMirror_topology(const char*,int);
int MSXpipeMirror_capacityFailure(int,uint32_t,uint32_t,const char*);
int MSXpipeMirror_auditActive(MSXResidentGpu*);
#endif
