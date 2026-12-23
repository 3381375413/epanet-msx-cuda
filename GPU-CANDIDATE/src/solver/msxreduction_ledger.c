#include <stdio.h>
#include "msxpipe_mirror.h"
#include <stdlib.h>
#include <string.h>
#include "msxtypes.h"
#include "msxresident_runtime.h"
#include "msxsegment_storage.h"
#include "msxreduction_ledger.h"
#include "msxgpu.h"
extern MSXproject MSX;
static struct {
    FILE *steps, *demand, *maintenance;
    uint64_t step, n, c, g, cpu, gpu, walked, floor, excess, extra, token;
    double end, dt, reactStart, cpuWall, gpuFinishWall;
    int pending;
} L;

int MSXreduction_begin(double end, double dt)
{
    MSXResidentLayout layout;
    uint32_t k;
    if (!MSXresidentRuntime_isResident()) return 0;
    if (L.pending || dt <= 0 || end <= 0 ||
        MSXresident_getLayout(&layout) != MSX_RESIDENT_OK)
        return ERR_GPU_SEGMENT_PACK_FAILED;
    if (!L.steps) {
        const char *diagnostic = getenv("MSX_REDUCTION_DEMAND");
        L.steps = fopen("reaction_steps.csv", "wb");
        if (!L.steps) return ERR_OPEN_OUT_FILE;
        L.maintenance=fopen("state_maintenance.csv","wb");
        if (!L.maintenance) return ERR_OPEN_OUT_FILE;
        fputs("schema_version,step_id,partition_refresh_cumulative,partition_core_rows_cumulative,incremental_published_cumulative,incremental_fallback_cumulative\n",L.maintenance);
        fputs("schema_version,step_id,start_sec,end_sec,dt,N,C_expected,G_expected,C_done,G_done,guard_floor,capacity_excess,unclassified_extra,core_walked_for_boundary,token,empty_react,error,react_wall_ms,cpu_pipe_wall_ms,gpu_finish_wall_ms\n", L.steps);
        if (diagnostic && !strcmp(diagnostic, "1")) {
            L.demand = fopen("pipe_demand.csv", "wb");
            if (!L.demand) return ERR_OPEN_OUT_FILE;
            fputs("schema_version,step_id,end_sec,dt,link_index,N,core,cpu,guard,capacity,flow,guard_floor,capacity_excess,unclassified_extra,whole_cpu\n", L.demand);
        }
    }
    ++L.step; L.end=end; L.dt=dt; L.pending=1;
    if(MSXpipeMirror_enabled())MSXpipeMirror_stepTime(end,dt);
    L.n=L.c=L.g=L.cpu=L.gpu=L.walked=L.floor=L.excess=L.extra=L.token=0;
    for (k=1; k<=layout.nLinks; ++k) {
        uint64_t n, core, cpu, floor, excess, extra, guard=layout.guard[k];
        if (MSX.Link[k].len==0.0) continue;
        if (MSX.Link[k].nsegs<0) return ERR_GPU_SEGMENT_PACK_FAILED;
        n=(uint64_t)MSX.Link[k].nsegs;
        core=(uint64_t)MSXsegStorage_hybridCoreCount((int)k);
        if (core>n || (MSXresidentRuntime_linkFallback(k) && core))
            return ERR_GPU_SEGMENT_PACK_FAILED;
        cpu=n-core; floor=n<2*guard?n:2*guard;
        excess=n>2*guard+layout.admissionLimit[k]?n-2*guard-layout.admissionLimit[k]:0;
        extra=cpu>floor?cpu-floor:0;
        L.n+=n; L.c+=cpu; L.g+=core; L.floor+=floor; L.excess+=excess; L.extra+=extra;
        /* Capacity excess is a demand bound, not an observed refusal reason.
           Until a writer supplies that reason all extra CPU remains unclassified. */
        if (L.demand) fprintf(L.demand,"1,%llu,%.17g,%.17g,%u,%llu,%llu,%llu,%llu,%u,%.17g,%llu,%llu,%llu,%d\n",
            (unsigned long long)L.step,end,dt,k,(unsigned long long)n,(unsigned long long)core,
            (unsigned long long)cpu,(unsigned long long)guard,layout.admissionLimit[k],MSX.Q[k],
            (unsigned long long)floor,(unsigned long long)excess,(unsigned long long)extra,
            MSXresidentRuntime_linkFallback(k));
    }
    L.cpuWall=L.gpuFinishWall=0;
    L.reactStart=MSXgpu_wallTimeMs();
    return ferror(L.steps)||(L.demand && ferror(L.demand))?ERR_OPEN_OUT_FILE:0;
}
int MSXreduction_submitted(uint64_t rows,uint64_t token)
{
    if (!L.pending) return 0;
    if (L.token || rows!=L.g || !token) return ERR_GPU_SEGMENT_PACK_FAILED;
    L.token=token;if(MSXpipeMirror_enabled())MSXpipeMirror_submitted(rows);return 0;
}
void MSXreduction_cpu(uint64_t rows,uint64_t coreWalked)
{ if (L.pending) { L.cpu+=rows; L.walked+=coreWalked;if(MSXpipeMirror_enabled())MSXpipeMirror_cpuDone(rows); } }
void MSXreduction_gpu(uint64_t rows)
{ if (L.pending) {L.gpu+=rows;if(MSXpipeMirror_enabled())MSXpipeMirror_gpuDone(rows);} }
void MSXreduction_cpuWall(double ms)
{ if (L.pending) L.cpuWall=ms; }
void MSXreduction_gpuFinishWall(double ms)
{ if (L.pending) L.gpuFinishWall=ms; }
int MSXreduction_finish(int error)
{
    uint64_t refresh, coreRows, published, fallback;
    if (!L.pending) return error;
    if (!error && (!L.token || L.c+L.g!=L.n || L.cpu!=L.c || L.gpu!=L.g))
        error=ERR_GPU_SEGMENT_PACK_FAILED;
    fprintf(L.steps,"2,%llu,%.17g,%.17g,%.17g,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%.9g,%.9g,%.9g\n",
        (unsigned long long)L.step,L.end-L.dt,L.end,L.dt,(unsigned long long)L.n,
        (unsigned long long)L.c,(unsigned long long)L.g,(unsigned long long)L.cpu,
        (unsigned long long)L.gpu,(unsigned long long)L.floor,(unsigned long long)L.excess,
        (unsigned long long)L.extra,(unsigned long long)L.walked,(unsigned long long)L.token,L.n==0,error,
        MSXgpu_wallTimeMs()-L.reactStart,L.cpuWall,L.gpuFinishWall);
    MSXsegStorage_reductionMetrics(&refresh,&coreRows);
    MSXsegStorage_hybridIncrementalMetrics(&published,&fallback);
    fprintf(L.maintenance,"1,%llu,%llu,%llu,%llu,%llu\n",(unsigned long long)L.step,
        (unsigned long long)refresh,(unsigned long long)coreRows,
        (unsigned long long)published,(unsigned long long)fallback);
    L.pending=0;
    if (ferror(L.steps)||(L.demand && ferror(L.demand))) return ERR_OPEN_OUT_FILE;
    if (error) { fflush(L.steps); if (L.demand) fflush(L.demand); }
    return error;
}
void MSXreduction_close(void)
{
    if (L.pending) (void)MSXreduction_finish(ERR_GPU_SEGMENT_PACK_FAILED);
    if (L.steps && fclose(L.steps)) MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if (L.demand && fclose(L.demand)) MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if (L.maintenance && fclose(L.maintenance)) MSX.ErrCode=ERR_OPEN_OUT_FILE;
    memset(&L,0,sizeof(L));
}
