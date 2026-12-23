#ifndef MSX_RESIDENT_POOL_H
#define MSX_RESIDENT_POOL_H
#include <stdint.h>
/* 252210 objects was the audited whole-batch high-water mark; round upward. */
static uint32_t MSXresidentPool_initial(uint32_t limit)
{return limit<262144U?limit:262144U;}
/* PIPE_MIRROR never demotes existing Core rows. Each link can publish at
   most one private newborn during a transport substep before promotion. */
static uint32_t MSXresidentPool_initialLayout(int mirror,uint32_t slots,uint32_t links)
{return mirror?(slots<links?slots:links):MSXresidentPool_initial(slots);}
#endif
