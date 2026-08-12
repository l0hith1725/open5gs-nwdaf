#pragma once
#include "nwdaf_types.h"
#include "config.h"
#include "data_collector.h"

class AnalyticsEngine {
public:
    static AnalyticsData computeNfLoad(
        const SystemMetrics& m,
        const NwdafConfig& cfg);

    static AnalyticsData computeNetworkPerformance(
        const SystemMetrics& current,
        const SystemMetrics& previous,
        float intervalSec,
        const NwdafConfig& cfg);

    static AnalyticsData computeAbnormalBehaviour(
        const SystemMetrics& m,
        const NwdafConfig& cfg);

    static AnalyticsData computeQosSustainability(
        const SystemMetrics& m,
        const NwdafConfig& cfg);

private:
    static float estimateLatency(float cpuPercent);
    static float estimatePacketLoss(float cpuPercent);
};
