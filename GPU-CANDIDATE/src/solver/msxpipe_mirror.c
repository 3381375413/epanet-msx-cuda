#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "msxpipe_mirror.h"
#include "msxresident_runtime.h"
#include "msxsegment_storage.h"
#include "msxresident_alloc.h"
#include "msxgpu.h"
#include "msxresident_hash.h"
extern MSXproject MSX;
typedef struct {Pseg segment;uint64_t id;uint32_t generation;} Dirty;
static struct {
    int initialized,failed,firstError,inTransport;
    uint64_t run,model,epoch,plannedVersion,commit;
    MSXResidentHandoffItem *item;
    MSXResidentHandoffResult *result;
    MSXResidentHandoffTarget *target;
    uint32_t cap,selected,dirtyCount,dirtyCap;
    Dirty *dirty;
    FILE *ledger,*trace,*cpuTrace,*identity;
    int readFaultUsed,writeFaultUsed;
    uint64_t eventSequence;
    struct {int link;uint64_t parcel,required,configured,mirrorEpoch;uint32_t slot,expectedGeneration,actualGeneration,requiredFields,actualFields;const char *resource;} failure;
    uint64_t hits,noflow,patches;
    uint64_t rows,submitted,gpuDone,cpuDone,created,deleted,volumeOnly,stateUpdated,mirrorBytes,patchBytes,patchStart;
    double end,dt;
    int timing;
    double planMs,refreshMs,transportMs,commitMs,transportStart;
} M;
static uint64_t RunSequence,ModelSequence=1;
int MSXpipeMirror_enabled(void){return MSX.GpuCoreMode==MSX_RESIDENT_PIPE_MIRROR;}
int MSXpipeMirror_failed(void){return MSXpipeMirror_enabled()&&M.failed;}
uint64_t MSXpipeMirror_epoch(void){return M.epoch;}
uint64_t MSXpipeMirror_runGeneration(void){return M.run;}
void MSXpipeMirror_stepTime(double end,double dt){M.end=end;M.dt=dt;}
void MSXpipeMirror_submitted(uint64_t n){M.submitted+=n;}
void MSXpipeMirror_gpuDone(uint64_t n){M.gpuDone+=n;}
void MSXpipeMirror_cpuDone(uint64_t n){M.cpuDone+=n;if(n)MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"cpu_completion");}
void MSXpipeMirror_created(Pseg s){if(M.inTransport){++M.created;MSXpipeMirror_event("created",s);}}
void MSXpipeMirror_deleted(Pseg s){if(M.inTransport){++M.deleted;MSXpipeMirror_event("deleted",s);}}
void MSXpipeMirror_noflowRead(void){++M.noflow;}
uint64_t MSXpipeMirror_fixedHostBytes(uint32_t slots)
{return (uint64_t)2*slots*sizeof(Dirty)+MSXresidentAlloc_headerBytes();}
int MSXpipeMirror_invalidate(int error,const char *stage)
{
    if(!MSXpipeMirror_enabled())return error;
    if(!M.failed){
        FILE *f=fopen("pipe_mirror_failure.json","wb");
        M.firstError=error;M.failed=1;
        if(f){fprintf(f,"{\"complete\":false,\"error\":%d,\"stage\":\"%s\",\"run_generation\":%llu,\"model_revision\":%llu,\"reaction_epoch\":%llu,\"last_commit\":%llu,\"time_sec\":%.17g,\"link\":%d,\"parcel\":%llu,\"slot\":%u,\"expected_generation\":%u,\"actual_generation\":%u,\"mirror_epoch\":%llu,\"required_fields\":%u,\"actual_fields\":%u,\"resource\":\"%s\",\"required\":%llu,\"configured\":%llu,\"gpu_original_code\":%d,\"gpu_original_pipe\":%d,\"gpu_original_species\":%d,\"gpu_original_iter\":%d}\n",
            error,stage?stage:"unknown",(unsigned long long)M.run,(unsigned long long)M.model,
            (unsigned long long)M.epoch,(unsigned long long)M.commit,M.end,M.failure.link,(unsigned long long)M.failure.parcel,
            M.failure.slot,M.failure.expectedGeneration,M.failure.actualGeneration,(unsigned long long)M.failure.mirrorEpoch,M.failure.requiredFields,M.failure.actualFields,M.failure.resource?M.failure.resource:"not_applicable",(unsigned long long)M.failure.required,(unsigned long long)M.failure.configured,
            MSX.GpuError.code,MSX.GpuError.pipe,MSX.GpuError.species,MSX.GpuError.iter);fclose(f);}
        fprintf(stderr,"PIPE_MIRROR_ERROR,stage=%s,error=%d,epoch=%llu\n",stage?stage:"unknown",error,(unsigned long long)M.epoch);
    }
    MSX.ErrCode=M.firstError;return M.firstError;
}
void MSXpipeMirror_close(void)
{
    MSXresidentAlloc_free(M.dirty);
    if(M.ledger&&fclose(M.ledger))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if(M.trace&&fclose(M.trace))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if(M.cpuTrace&&fclose(M.cpuTrace))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if(M.identity&&fclose(M.identity))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    memset(&M,0,sizeof(M));
}
int MSXpipeMirror_modelChange(void)
{
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    if(M.initialized)return ERR_PIPE_MIRROR_MODEL_FROZEN;
    if(ModelSequence==UINT64_MAX)return ERR_GPU_SEGMENT_PACK_FAILED;
    ++ModelSequence;return 0;
}
int MSXpipeMirror_initialize(void)
{
    int i,e;
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    /* Reject incompatible combinations before MSXqual_init changes CPU state. */
    if(MSX.Solver!=ROS2||MSX.GpuSolver!=ROS2||MSX.SegmentStorage!=SEG_STORAGE_HYBRID||
       MSX.GpuReactScope!=GPU_PIPE_SEGMENT||MSX.Coupling!=NO_COUPLING||MSX.DispersionFlag||
       !MSX.GpuReact||!MSX.GpuOde||!MSX.GpuEquil||!MSX.GpuFormula||MSX.GpuCoreGuard!=0||
       MSX.GpuCoreCapacityMode||MSX.GpuCoreOverflow||!MSX.GpuCoreCapacityFile[0])return ERR_GPU_UNSUPPORTED_FEATURE;
    for(i=1;i<=MSX.Nobjects[SPECIES];++i)if(MSX.Species[i].type==WALL)return ERR_GPU_UNSUPPORTED_FEATURE;
#ifndef EPANETMSX_CUDA_ENABLED
    return ERR_GPU_NOT_ENABLED;
#else
    e=MSXgpu_validateStrict();if(e)return e;
    MSXpipeMirror_close();
    if(RunSequence==UINT64_MAX)return ERR_GPU_SEGMENT_PACK_FAILED;
    M.run=++RunSequence;M.model=ModelSequence;M.initialized=1;
    return 0;
#endif
}
int MSXpipeMirror_capacityFailure(int k,uint32_t need,uint32_t have,const char *phase)
{
    memset(&M.failure,0,sizeof(M.failure));M.failure.resource="pipe_rows";
    M.failure.link=k;M.failure.required=need;M.failure.configured=have;
    return MSXpipeMirror_invalidate(ERR_PIPE_RING_CAPACITY,phase);
}
void MSXpipeMirror_event(const char *phase,Pseg s)
{
    const char *enabled=getenv("MSX_PIPE_MIRROR_CPU_TRACE");int j;uint32_t fields;
    if(!enabled||strcmp(enabled,"1")||!s)return;
    fields=M.inTransport&&s->mirrorEpoch==M.epoch?s->mirrorValid:MSX_MIRROR_VOLUME;
    if(!M.cpuTrace){M.cpuTrace=fopen("pipe_mirror_cpu_trace.csv","wb");
        if(!M.cpuTrace){MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"cpu_trace_open");return;}
        fputs("event,epoch,phase,link,parcel,generation,valid_fields,dirty,revision,volume,hstep,hresponse,uresponse,dresponse",M.cpuTrace);
        for(j=0;j<=MSX.Nobjects[SPECIES];++j)fprintf(M.cpuTrace,",c%d,lastc%d",j,j);
        fputc('\n',M.cpuTrace);
    }
    fprintf(M.cpuTrace,"%llu,%llu,%s,%d,%llu,%u,%u,%u,%llu,%.17g,%.17g,%.17g,%.17g,%.17g",
        (unsigned long long)++M.eventSequence,(unsigned long long)M.epoch,phase,s->ownerLink?s->ownerLink:(int)(s->hybridId>>48),
        (unsigned long long)s->hybridId,s->mirrorGeneration,fields,s->mirrorDirty,(unsigned long long)s->mirrorRevision,s->v,
        fields&MSX_MIRROR_HISTORY?s->hstep:NAN,fields&MSX_MIRROR_HISTORY?s->hresponse:NAN,
        fields&MSX_MIRROR_HISTORY?s->uresponse:NAN,fields&MSX_MIRROR_HISTORY?s->dresponse:NAN);
    for(j=0;j<=MSX.Nobjects[SPECIES];++j)fprintf(M.cpuTrace,",%.17g,%.17g",fields&MSX_MIRROR_BULK_C?s->c[j]:NAN,fields&MSX_MIRROR_HISTORY?s->lastc[j]:NAN);
    fputc('\n',M.cpuTrace);
    if(ferror(M.cpuTrace))MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"cpu_trace_write");
}
void MSXpipeMirror_topology(const char *phase,int k)
{
    const char *v=getenv("MSX_PIPE_MIRROR_CPU_TRACE");
    if(v&&!strcmp(v,"1"))for(Pseg s=MSX.FirstSeg[k];s;s=s->prev)MSXpipeMirror_event(phase,s);
}
static int identityCompare(const void *a,const void *b)
{
    const MSXResidentAuditIdentity *x=(const MSXResidentAuditIdentity*)a,*y=(const MSXResidentAuditIdentity*)b;
    return x->parcel<y->parcel?-1:x->parcel>y->parcel?1:0;
}
static void identityHash(const MSXResidentAuditIdentity *p,uint32_t n,char out[65])
{
    MSXResidentSha256 hash;MSXresident_sha256Init(&hash);
    for(uint32_t i=0;i<n;++i){
        MSXresident_sha256Add(&hash,&p[i].parcel,sizeof(p[i].parcel));
        MSXresident_sha256Add(&hash,&p[i].link,sizeof(p[i].link));
        MSXresident_sha256Add(&hash,&p[i].generation,sizeof(p[i].generation));
        MSXresident_sha256Add(&hash,&p[i].row,sizeof(p[i].row));
    }
    MSXresident_sha256Finish(&hash,out);
}
int MSXpipeMirror_auditActive(MSXResidentGpu *gpu)
{
    const char *enabled=getenv("MSX_PIPE_MIRROR_IDENTITY_ORACLE");
    MSXResidentAuditIdentity *expected=NULL,*observed=NULL;
    MSXResidentLayout layout;uint32_t n=0,actual=0;int error=0;char a[65],b[65];
    if(!enabled||strcmp(enabled,"1"))return 0;
    expected=(MSXResidentAuditIdentity*)MSXresidentAlloc_calloc(M.cap,sizeof(*expected),__FILE__,__LINE__);
    observed=(MSXResidentAuditIdentity*)MSXresidentAlloc_calloc(M.cap,sizeof(*observed),__FILE__,__LINE__);
    if(!expected||!observed){error=ERR_MEMORY;goto done;}
    if(MSXresident_getLayout(&layout)!=MSX_RESIDENT_OK){error=ERR_GPU_SEGMENT_PACK_FAILED;goto done;}
    /* Independent physical-list traversal: no Core/Active iterator or count
       routine supplies the expected multiset. Chemical fields stay untouched. */
    for(int k=1;k<=MSX.Nobjects[LINK];++k){Pseg previous=NULL;
        if(MSX.Link[k].len==0)continue;
        for(Pseg s=MSX.FirstSeg[k];s;s=s->prev){uint32_t slot,gen;uint64_t epoch;
            if(n>=M.cap||s->next!=previous||!s->hybridId||
               MSXsegStorage_mirrorLocation(s,&slot,&gen,&epoch)){error=ERR_GPU_SEGMENT_PACK_FAILED;goto done;}
            expected[n++]=(MSXResidentAuditIdentity){s->hybridId,(uint32_t)k,gen,layout.base[k]+slot};previous=s;
        }
        if(previous!=MSX.LastSeg[k]){error=ERR_GPU_SEGMENT_PACK_FAILED;goto done;}
    }
    if(MSXresidentGpu_copyActiveIdentities(gpu,observed,M.cap,&actual)!=MSX_RESIDENT_OK){error=ERR_GPU_KERNEL_RUNTIME_ERROR;goto done;}
    if(actual!=n){error=ERR_GPU_SEGMENT_PACK_FAILED;goto done;}
    qsort(expected,n,sizeof(*expected),identityCompare);qsort(observed,actual,sizeof(*observed),identityCompare);
    for(uint32_t i=0;i<n;++i){
        if((i&&(expected[i-1].parcel==expected[i].parcel||observed[i-1].parcel==observed[i].parcel))||
           expected[i].parcel!=observed[i].parcel||expected[i].link!=observed[i].link||
           expected[i].generation!=observed[i].generation||expected[i].row!=observed[i].row){
            M.failure.link=expected[i].link;M.failure.parcel=expected[i].parcel;M.failure.slot=observed[i].row;
            M.failure.expectedGeneration=expected[i].generation;M.failure.actualGeneration=observed[i].generation;
            error=ERR_GPU_SEGMENT_PACK_FAILED;goto done;
        }
    }
    identityHash(expected,n,a);identityHash(observed,actual,b);
    if(!M.identity){M.identity=fopen("pipe_identity_oracle.csv","wb");if(!M.identity){error=ERR_OPEN_OUT_FILE;goto done;}
        fputs("epoch,cpu_physical_rows,gpu_actual_active_rows,expected_sha256,device_sha256,duplicates,missing,error\n",M.identity);}
    fprintf(M.identity,"%llu,%u,%u,%s,%s,0,0,0\n",(unsigned long long)M.epoch,n,actual,a,b);
    if(ferror(M.identity))error=ERR_OPEN_OUT_FILE;
done:
    MSXresidentAlloc_free(expected);MSXresidentAlloc_free(observed);
    return error?MSXpipeMirror_invalidate(error,"identity_oracle"):0;
}
static int selectSegment(Pseg seg)
{
    uint32_t slot,gen;uint64_t epoch;
    if(!seg)return 0;
    if(MSXsegStorage_mirrorLocation(seg,&slot,&gen,&epoch))return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"plan_identity");
    if(seg->mirrorEpoch==M.epoch&&seg->mirrorGeneration==gen)return 0;
    if(M.selected>=M.cap)return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"plan_capacity");
    M.item[M.selected]=(MSXResidentHandoffItem){(uint32_t)seg->ownerLink,slot,gen,0,epoch,0.0};
    M.target[M.selected]=(MSXResidentHandoffTarget){seg->c,seg->lastc};
    if(!seg->c||!seg->lastc)return MSXpipeMirror_invalidate(ERR_MEMORY,"mirror_storage");
    seg->mirrorEpoch=M.epoch;seg->mirrorGeneration=gen;seg->mirrorValid=MSX_MIRROR_VOLUME;
    ++M.selected;return 0;
}
static int traceGpu(const char *phase)
{
    const char *enabled=getenv("MSX_PIPE_MIRROR_TRACE");
    double *values;uint32_t count=0,i,m,stride=MSX.Nobjects[SPECIES]+1;int k;
    if(!enabled||strcmp(enabled,"1"))return 0;
    values=(double*)MSXresidentAlloc_calloc((size_t)2*M.cap*stride,sizeof(double),__FILE__,__LINE__);
    if(!values)return MSXpipeMirror_invalidate(ERR_MEMORY,"trace_scratch");
    for(k=1;k<=MSX.Nobjects[LINK];++k)for(Pseg s=MSX.FirstSeg[k];s;s=s->prev){
        uint32_t slot,gen;uint64_t epoch;
        if(count>=M.cap||MSXsegStorage_mirrorLocation(s,&slot,&gen,&epoch)){MSXresidentAlloc_free(values);return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"trace_identity");}
        M.item[count]=(MSXResidentHandoffItem){(uint32_t)k,slot,gen,0,epoch,0};
        M.target[count]=(MSXResidentHandoffTarget){values+(size_t)count*stride,values+((size_t)M.cap+count)*stride};++count;
    }
    if(count&&MSXresidentRuntime_fetchTargets(M.item,count,M.result,M.target)!=MSX_RESIDENT_OK){MSXresidentAlloc_free(values);return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"trace_fetch");}
    {const char *poison=getenv("MSX_PIPE_MIRROR_POISON");if(poison&&!strcmp(poison,"1"))
        for(k=1;k<=MSX.Nobjects[LINK];++k)for(Pseg s=MSX.FirstSeg[k];s;s=s->prev){
            uint32_t fields=s->mirrorEpoch==M.epoch?s->mirrorValid:MSX_MIRROR_VOLUME;
            for(m=0;m<stride;++m)if((!(fields&MSX_MIRROR_BULK_C)&&!isnan(s->c[m]))||
                (!(fields&MSX_MIRROR_HISTORY)&&!isnan(s->lastc[m]))){MSXresidentAlloc_free(values);return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"scratch_repaired_invalid_mirror");}
            if(!(fields&MSX_MIRROR_HISTORY)&&!isnan(s->hstep)){MSXresidentAlloc_free(values);return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"scratch_repaired_history");}
        }
    }
    if(!M.trace){M.trace=fopen("pipe_mirror_trace.csv","wb");if(!M.trace){MSXresidentAlloc_free(values);return MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"trace_open");}
        fputs("epoch,phase,link,parcel,generation,volume,hstep,hresponse,uresponse,dresponse",M.trace);
        for(m=0;m<stride;++m)fprintf(M.trace,",c%u,lastc%u",m,m);fputc('\n',M.trace);}
    for(i=0;i<count;++i){MSXResidentPayload *p=&M.result[i].payload;
        fprintf(M.trace,"%llu,%s,%u,%llu,%u,%.17g,%.17g,%.17g,%.17g,%.17g",(unsigned long long)M.epoch,phase,M.item[i].linkIndex,(unsigned long long)p->parcelId,p->generation,p->volume,p->hstep,p->hresponse,p->uresponse,p->dresponse);
        for(m=0;m<stride;++m)fprintf(M.trace,",%.17g,%.17g",M.target[i].c[m],M.target[i].lastc[m]);fputc('\n',M.trace);
    }
    MSXresidentAlloc_free(values);return ferror(M.trace)?MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"trace_write"):0;
}
int MSXpipeMirror_plan(double dt)
{
    int k;MSXResidentLayout layout;double started=0.0;
    M.timing=MSXgpu_profileStageEnabled();if(M.timing)started=MSXgpu_wallTimeMs();
    M.planMs=M.refreshMs=M.transportMs=M.commitMs=0.0;
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    if(!M.initialized||M.inTransport||dt<0||M.epoch==UINT64_MAX)return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"plan_phase");
    MSXresidentRuntime_mirrorArena(&M.item,&M.result,&M.target,&M.cap);
    if(!M.dirty){
        if(!M.cap||M.cap>UINT32_MAX/2)return MSXpipeMirror_invalidate(ERR_MEMORY,"dirty_capacity");
        M.dirtyCap=2*M.cap;
        {const char *fault=getenv("MSX_PIPE_MIRROR_TEST_ALLOC_FAIL");
         if(!fault||strcmp(fault,"1"))M.dirty=(Dirty*)MSXresidentAlloc_calloc(M.dirtyCap,sizeof(Dirty),__FILE__,__LINE__);}
        if(!M.dirty){M.failure.resource="dirty_buffer_bytes";M.failure.required=MSXpipeMirror_fixedHostBytes(M.cap);return MSXpipeMirror_invalidate(ERR_MEMORY,"dirty_allocation");}
    }
    if(MSXresident_getLayout(&layout)!=MSX_RESIDENT_OK)return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"plan_layout");
    ++M.epoch;M.selected=0;M.hits=0;M.plannedVersion=MSXresidentRuntime_stateVersion();
    M.rows=M.submitted=M.gpuDone=M.cpuDone=M.created=M.deleted=M.noflow=M.volumeOnly=M.stateUpdated=M.mirrorBytes=M.patchBytes=0;
    {uint64_t ignored;MSXresidentRuntime_mirrorBytes(&ignored,&M.patchStart);}
    {const char *poison=getenv("MSX_PIPE_MIRROR_POISON");if(poison&&!strcmp(poison,"1"))
        for(k=1;k<=MSX.Nobjects[LINK];++k)for(Pseg s=MSX.FirstSeg[k];s;s=s->prev){
            for(int j=0;j<=MSX.Nobjects[SPECIES];++j)s->c[j]=s->lastc[j]=NAN;
            s->hstep=NAN;s->mirrorValid=MSX_MIRROR_VOLUME;
        }
    }
    for(k=1;k<=MSX.Nobjects[LINK];++k){
        Pseg seg=MSX.FirstSeg[k];double remaining=fabs(MSX.Q[k])*dt;
        if(MSX.Link[k].len!=0)M.rows+=(uint64_t)MSX.Link[k].nsegs;
        {const char *full=getenv("MSX_PIPE_MIRROR_FULL_REFRESH");if(full&&!strcmp(full,"1"))remaining=HUGE_VAL;}
        if(MSX.Link[k].nsegs>(int)layout.admissionLimit[k]||MSXsegStorage_hybridCoreCount(k)!=MSX.Link[k].nsegs)
            return MSXpipeMirror_invalidate(ERR_PIPE_RING_CAPACITY,"plan_full_ownership");
        /* Use the actual consumer displacement. Whole replacement naturally
           selects all rows; FirstSeg is already the logical downstream end. */
        while(seg){
            if(selectSegment(seg))return MSX.ErrCode;
            if(remaining<=0)break;
            remaining-=seg->v;
            if(remaining<0)break;
            seg=seg->prev;
        }
        if(selectSegment(MSX.LastSeg[k]))return MSX.ErrCode;
    }
    if(M.timing)M.planMs=MSXgpu_wallTimeMs()-started;
    return 0;
}
int MSXpipeMirror_refresh(uint64_t token)
{
    uint32_t i;double started=M.timing?MSXgpu_wallTimeMs():0.0;
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    if(M.inTransport||token<=M.plannedVersion||token!=MSXresidentRuntime_stateVersion())
        return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"refresh_token");
    if(M.submitted!=M.rows||M.gpuDone!=M.rows||M.cpuDone)return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"reaction_completion");
    uint64_t beforeBytes,afterBytes,ignoredBytes;
    MSXresidentRuntime_mirrorBytes(&beforeBytes,&ignoredBytes);
    if(M.selected&&MSXresidentRuntime_fetchTargets(M.item,M.selected,M.result,M.target)!=MSX_RESIDENT_OK)
        return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"refresh_transfer");
    MSXresidentRuntime_mirrorBytes(&afterBytes,&ignoredBytes);M.mirrorBytes=afterBytes-beforeBytes;
    /* Validate every identity before publishing any row as readable. */
    for(i=0;i<M.selected;++i){
        Pseg s=MSXsegStorage_mirrorSegment(M.item[i].linkIndex,M.item[i].slot);
        MSXResidentPayload *p=&M.result[i].payload;
        if(!s||p->parcelId!=s->hybridId||p->generation!=M.item[i].generation||s->mirrorEpoch!=M.epoch||s->mirrorDirty)
            return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"refresh_identity");
    }
    for(i=0;i<M.selected;++i){Pseg s=MSXsegStorage_mirrorSegment(M.item[i].linkIndex,M.item[i].slot);
        if(MSXsegStorage_mirrorPublish(s,&M.result[i].payload))return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"refresh_publish");
        s->mirrorValid=MSX_MIRROR_ALL;
    }
    if(M.timing)M.refreshMs=MSXgpu_wallTimeMs()-started;
    M.inTransport=1;
    {int error=traceGpu("post_react");if(M.timing)M.transportStart=MSXgpu_wallTimeMs();return error;}
}
int MSXpipeMirror_require(Pseg s,uint32_t fields)
{
    uint32_t slot,gen;uint64_t epoch;
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    if(s){
        M.failure.link=s->ownerLink;M.failure.parcel=s->hybridId;
        M.failure.actualGeneration=s->mirrorGeneration;
        if(s->inHybridCore&&!MSXsegStorage_mirrorLocation(s,&slot,&gen,&epoch)){
            M.failure.slot=slot;M.failure.expectedGeneration=gen;
        }
    }
    if(s&&M.inTransport&&(fields&MSX_MIRROR_BULK_C)&&!M.readFaultUsed){
        const char *fault=getenv("MSX_PIPE_MIRROR_TEST_READ_FAULT");
        if(fault){M.readFaultUsed=1;
            if(!strcmp(fault,"epoch"))--s->mirrorEpoch;
            else if(!strcmp(fault,"generation"))++s->mirrorGeneration;
            else if(!strcmp(fault,"coverage"))s->mirrorValid&=~MSX_MIRROR_BULK_C;
        }
    }
    if(!M.writeFaultUsed&&M.inTransport){const char *v=getenv("MSX_PIPE_MIRROR_TEST_WRITE_FAULT");
        if(v&&!strcmp(v,"1")){M.writeFaultUsed=1;MSXsegStorage_hybridSyncAllScalars();return MSX.ErrCode;}}
    if(s){M.failure.resource="mirror_record";M.failure.actualGeneration=s->mirrorGeneration;M.failure.mirrorEpoch=s->mirrorEpoch;M.failure.requiredFields=fields;M.failure.actualFields=s->mirrorValid;}
    if(!s||!M.inTransport||s->mirrorEpoch!=M.epoch||(s->mirrorValid&fields)!=fields)
        return MSXpipeMirror_invalidate(ERR_PIPE_MIRROR_COVERAGE_MISS,"consumer_coverage");
    if(s->inHybridCore&&(MSXsegStorage_mirrorLocation(s,&slot,&gen,&epoch)||s->mirrorGeneration!=gen))
        return MSXpipeMirror_invalidate(ERR_GPU_KERNEL_RUNTIME_ERROR,"consumer_generation");
    memset(&M.failure,0,sizeof(M.failure));++M.hits;return 0;
}
int MSXpipeMirror_mark(Pseg s,uint32_t mask)
{
    if(!mask||(mask&~3u))return MSXpipeMirror_invalidate(ERR_PIPE_MIRROR_UNTRACKED_WRITE,"field_mask");
    if(MSXpipeMirror_require(s,mask))return MSX.ErrCode;
    if(s->inHybridCore){
        if(!s->mirrorDirty){
            if(M.dirtyCount>=M.dirtyCap)return MSXpipeMirror_invalidate(ERR_MEMORY,"dirty_overflow");
            M.dirty[M.dirtyCount++]=(Dirty){s,s->hybridId,s->mirrorGeneration};
        }
        if(MSXsegStorage_mirrorFields(s,mask))return MSXpipeMirror_invalidate(ERR_GPU_SEGMENT_PACK_FAILED,"stage_fields");
    }
    s->mirrorDirty|=mask;++s->mirrorRevision;
    if(mask==1)++M.volumeOnly;else ++M.stateUpdated;
    {const char *poison=getenv("MSX_PIPE_MIRROR_POISON");if(s->inHybridCore&&poison&&!strcmp(poison,"1")){
        for(int j=0;j<=MSX.Nobjects[SPECIES];++j)s->lastc[j]=NAN;
        s->hstep=NAN;s->mirrorValid&=~MSX_MIRROR_HISTORY;
    }}
    MSXpipeMirror_event(mask==1?"volume":"bulk_state",s);
    return 0;
}
int MSXpipeMirror_commit(void)
{
    uint32_t i;double started=M.timing?MSXgpu_wallTimeMs():0.0;
    if(M.timing&&M.inTransport)M.transportMs=started-M.transportStart;
    if(M.failed)return ERR_PIPE_MIRROR_FAILED_STATE;
    uint64_t beforeBytes,afterBytes,ignoredBytes;
    MSXresidentRuntime_mirrorBytes(&ignoredBytes,&beforeBytes);
    if(MSXresidentRuntime_flushPatches())return MSXpipeMirror_invalidate(MSX.ErrCode,"commit_apply");
    MSXresidentRuntime_mirrorBytes(&ignoredBytes,&afterBytes);M.patchBytes=afterBytes-M.patchStart;
    for(i=0;i<M.dirtyCount;++i){Dirty *d=&M.dirty[i];
        if(d->segment->hybridId==d->id&&d->segment->mirrorGeneration==d->generation)d->segment->mirrorDirty=0;
    }
    if(M.timing)M.commitMs=MSXgpu_wallTimeMs()-started;
    if(M.inTransport){
        if(traceGpu("post_commit"))return MSX.ErrCode;
        if(!M.ledger){M.ledger=fopen("pipe_mirror_steps.csv","wb");if(!M.ledger)return MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"ledger_open");
            fputs("schema_version,run_generation,model_revision,reaction_epoch,commit_version,mirror_requested_unique,mirror_refreshed_unique,consumer_reads,state_updates,dirty_remaining,error,step_id,t_start,dt,run_state,pipe_N,pipe_gpu_submitted,pipe_gpu_done,pipe_cpu_done,pipe_cpu_fallback_done,mirror_noflow_actual_reads,mirror_bytes_d2h,mirror_stale_read,mirror_coverage_miss,created,deleted,volume_only,state_updated,patch_bytes_h2d,capacity_overflow,identity_error,duplicate_reaction,missing_reaction,commit_failed,plan_ms,mirror_refresh_ms,cpu_transport_ms,commit_ms\n",M.ledger);}
        ++M.commit;
        fprintf(M.ledger,"2,%llu,%llu,%llu,%llu,%u,%u,%llu,%u,0,0",(unsigned long long)M.run,(unsigned long long)M.model,
            (unsigned long long)M.epoch,(unsigned long long)M.commit,M.selected,M.selected,(unsigned long long)M.hits,M.dirtyCount);
        fprintf(M.ledger,",%llu,%.17g,%.17g,%s,%llu,%llu,%llu,%llu,0,%llu,%llu,0,0,%llu,%llu,%llu,%llu,%llu,0,0,0,0,0",
            (unsigned long long)M.epoch,M.end-M.dt,M.dt,M.end>=MSX.Dur/1000.0?"COMPLETE":"READY",
            (unsigned long long)M.rows,(unsigned long long)M.submitted,(unsigned long long)M.gpuDone,(unsigned long long)M.cpuDone,
            (unsigned long long)M.noflow,(unsigned long long)M.mirrorBytes,(unsigned long long)M.created,(unsigned long long)M.deleted,
            (unsigned long long)M.volumeOnly,(unsigned long long)M.stateUpdated,(unsigned long long)M.patchBytes);
        fprintf(M.ledger,",%.9g,%.9g,%.9g,%.9g\n",M.planMs,M.refreshMs,M.transportMs,M.commitMs);
        if(ferror(M.ledger))return MSXpipeMirror_invalidate(ERR_OPEN_OUT_FILE,"ledger_write");
    }
    M.dirtyCount=0;M.inTransport=0;return 0;
}
