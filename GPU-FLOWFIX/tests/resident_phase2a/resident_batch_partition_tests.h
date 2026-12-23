static void t_batch_partition_publish(void)
{
    unsigned side, all, i;
    for(side=0;side<2;side++) for(all=0;all<2;all++) {
        MSXResidentHandoffItem items[32];MSXResidentHandoffResult results[32];
        MSXResidentHandoffPlan plan;MSXResidentHandoffTransaction tx={0};
        const MSXHybridPartitionView *view;uint64_t refresh,rows,afterRefresh,afterRows;
        MSXHybridRebalanceSnapshot snapshot;int count;
        partition_fixture(12);partition_oracle_compare();
        count=MSXsegStorage_hybridCoreCount(1);
        OK(MSXresident_planAllHandoffInto(1,side,items,32,&plan)==0);
        if(!all)plan.itemCount=2; /* Valid endpoint prefix, independent of transport planner. */
        memset(results,0,sizeof(results));
        for(i=0;i<plan.itemCount;i++) {
            results[i].linkIndex=1;results[i].slot=items[i].slot;
            results[i].generation=items[i].generation;results[i].boundarySide=side;
            results[i].pipeEpoch=plan.pipeEpoch;
            OK(MSXresident_getSlotPayload(1,items[i].slot,items[i].generation,&results[i].payload)==0);
        }
        OK(MSXresident_prepareHandoffTransaction(&plan,results,plan.itemCount,&tx)==0);
        OK(MSXresident_validateHandoffTransactions(&tx,1)==0);
        MSXsegStorage_reductionMetrics(&refresh,&rows);
        MSXresident_commitHandoffTransaction(&tx);
        OK(!tx.opaque&&MSX.ErrCode==0);
        OK(MSXsegStorage_hybridGetPartitionView(1,&view)==0&&view->valid&&view->continuityProven);
        OK(view->coreCount==count-(int)plan.itemCount);
        partition_oracle_compare(); /* Independent chain/identity comparison. */
        OK(MSXsegStorage_hybridCaptureIncrementalSnapshotReadOnly(1,&snapshot)==0);
        MSXsegStorage_reductionMetrics(&afterRefresh,&afterRows);
        OK(refresh==afterRefresh&&rows==afterRows);
    }
}
