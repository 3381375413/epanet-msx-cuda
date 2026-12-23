#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msxtypes.h"
#include "msxresident_runtime.h"
#include "msxreduction_ledger.h"
MSXproject MSX;
double MSXgpu_wallTimeMs(void){return 0.0;}
static int core, resident=1;
static uint32_t guards[2]={0,2}, capacity[2]={0,16};
int MSXresidentRuntime_isResident(void){return resident;}
int MSXresidentRuntime_linkFallback(int k){return 0;}
int MSXsegStorage_hybridCoreCount(int k){return core;}
void MSXsegStorage_reductionMetrics(uint64_t *a,uint64_t *b){*a=*b=0;}
void MSXsegStorage_hybridIncrementalMetrics(uint64_t *a,uint64_t *b){*a=*b=0;}
MSXResidentStatus MSXresident_getLayout(MSXResidentLayout *l)
{memset(l,0,sizeof(*l));l->nLinks=1;l->guard=guards;l->admissionLimit=capacity;return MSX_RESIDENT_OK;}
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d\n",__LINE__);return 1;}}while(0)
int main(void)
{
    int counts[]={0,1,19,20},i;
    MSX.Link=calloc(2,sizeof(*MSX.Link));MSX.Q=calloc(2,sizeof(double));MSX.Link[1].len=1;
    for(i=0;i<4;i++) {
        MSX.Link[1].nsegs=counts[i];core=counts[i]>4?counts[i]-4:0;
        CHECK(!MSXreduction_begin((i+1)*10,10));
        CHECK(!MSXreduction_submitted(core,i+1));
        CHECK(MSXreduction_submitted(core,i+1)!=0);
        MSXreduction_cpu(counts[i]-core,0);MSXreduction_gpu(core);
        CHECK(!MSXreduction_finish(0));
    }
    CHECK(!MSXreduction_begin(50,10));MSXreduction_cpu(4,0);
    CHECK(MSXreduction_finish(0)!=0); /* Missing GPU completion is never success. */
    CHECK(!MSXreduction_begin(60,10));CHECK(MSXreduction_submitted(core+1,6)!=0);
    CHECK(MSXreduction_finish(1)==1);
    MSXreduction_close();resident=0;CHECK(!MSXreduction_begin(70,10));
    free(MSX.Link);free(MSX.Q);puts("ledger_contract=PASS");return 0;
}
