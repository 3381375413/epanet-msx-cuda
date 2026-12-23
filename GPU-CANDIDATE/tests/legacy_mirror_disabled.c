/* Only for legacy storage/ledger harnesses. PIPE_MIRROR is tested against
   the real DLL; entering it here must fail instead of supplying a fake mode. */
#include <stdlib.h>
#include "msxpipe_mirror.h"
extern MSXproject MSX;
int MSXpipeMirror_enabled(void){if(MSX.GpuCoreMode==MSX_RESIDENT_PIPE_MIRROR)abort();return 0;}
int MSXpipeMirror_failed(void){abort();return 1;}
int MSXpipeMirror_invalidate(int error,const char *stage){(void)stage;abort();return error;}
uint64_t MSXpipeMirror_fixedHostBytes(uint32_t slots){(void)slots;abort();return 0;}
void MSXpipeMirror_created(Pseg s){(void)s;abort();}
void MSXpipeMirror_deleted(Pseg s){(void)s;abort();}
void MSXpipeMirror_topology(const char *phase,int k){(void)phase;(void)k;abort();}
void MSXpipeMirror_event(const char *phase,Pseg s){(void)phase;(void)s;abort();}
int MSXpipeMirror_capacityFailure(int k,uint32_t n,uint32_t c,const char *p){(void)k;(void)n;(void)c;(void)p;abort();return 1;}
void MSXpipeMirror_stepTime(double end,double dt){(void)end;(void)dt;abort();}
void MSXpipeMirror_submitted(uint64_t n){(void)n;abort();}
void MSXpipeMirror_gpuDone(uint64_t n){(void)n;abort();}
void MSXpipeMirror_cpuDone(uint64_t n){(void)n;abort();}
