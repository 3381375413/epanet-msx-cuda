#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msxtypes.h"
#include "msxpipe_population.h"
extern MSXproject MSX;
static FILE *Population;
static int Enabled = -1;
static unsigned long long Sequence;
static int *LastCount;
static int ModelWritten;
static void modelSnapshot(void)
{
    FILE *f; int k,j;
    if(ModelWritten) return;
    f=fopen("pipe_model_snapshot.json","wb");
    if(!f) { MSX.ErrCode=ERR_OPEN_OUT_FILE; return; }
    fputs("{\"model_revision\":1,\"constants\":[",f);
    for(j=1;j<=MSX.Nobjects[CONSTANT];++j)
        fprintf(f,"%s%.17g",j>1?",":"",MSX.Const[j].value);
    fputs("],\"link_parameters\":[",f);
    for(k=1;k<=MSX.Nobjects[LINK];++k) {
        fprintf(f,"%s[",k>1?",":"");
        for(j=1;j<=MSX.Nobjects[PARAMETER];++j)
            fprintf(f,"%s%.17g",j>1?",":"",MSX.Link[k].param[j]);
        fputc(']',f);
    }
    fputs("]}\n",f);
    if(ferror(f))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    if(fclose(f))MSX.ErrCode=ERR_OPEN_OUT_FILE;
    ModelWritten=1;
}
void MSXpipePopulation_note(int k, const char *phase)
{
    if (Enabled < 0) {
        const char *v = getenv("MSX_PIPE_POPULATION");
        Enabled = v && !strcmp(v,"1");
    }
    if (!Enabled || k < 1 || k > MSX.Nobjects[LINK]) return;
    if (!LastCount) {
        int j;
        LastCount=(int *)calloc((size_t)MSX.Nobjects[LINK]+1,sizeof(int));
        if(!LastCount) { MSX.ErrCode=ERR_MEMORY; return; }
        for(j=0;j<=MSX.Nobjects[LINK];++j)LastCount[j]=-1;
    }
    if (!strcmp(phase,"topology_write") && LastCount[k]==MSX.Link[k].nsegs) return;
    LastCount[k]=MSX.Link[k].nsegs;
    if (!Population) {
        Population = fopen("pipe_population.csv","wb");
        if (!Population) { MSX.ErrCode = ERR_OPEN_OUT_FILE; return; }
        fputs("schema_version,event,time_ms,phase,link_index,count,max_segments,length\n",Population);
    }
    fprintf(Population,"1,%llu,%lld,%s,%d,%d,%d,%.17g\n",++Sequence,
        (long long)MSX.Qtime,phase,k,MSX.Link[k].nsegs,MSX.MaxSegments,MSX.Link[k].len);
    if (ferror(Population)) MSX.ErrCode = ERR_OPEN_OUT_FILE;
}
void MSXpipePopulation_all(const char *phase)
{
    int k;
    for (k=1;k<=MSX.Nobjects[LINK];++k) MSXpipePopulation_note(k,phase);
    if(Enabled>0) modelSnapshot();
}
void MSXpipePopulation_close(void)
{
    if (Population && fclose(Population)) MSX.ErrCode = ERR_OPEN_OUT_FILE;
    free(LastCount); LastCount=NULL;
    Population=NULL; Enabled=-1; Sequence=0; ModelWritten=0;
}
