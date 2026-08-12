#include "analytics_engine.h"
#include "json_helper.h"
#include "logger.h"
#include <cmath>
#include <numeric>
#include <algorithm>

// ─── EWMA (Exponential Weighted Moving Average) ───────────────────────────

static float ewma(float prev, float current, float alpha = 0.3f) {
    return alpha * current + (1.0f - alpha) * prev;
}

// ─── NF_LOAD ──────────────────────────────────────────────────────────────

AnalyticsData AnalyticsEngine::computeNfLoad(
        const SystemMetrics& m, const NwdafConfig& cfg) {

    AnalyticsData d;
    d.analyticsId = AnalyticsId::NF_LOAD;
    d.timeStamp   = nowIso8601();

    // List of Open5GS NFs and their systemd service names
    struct NfEntry { std::string id; std::string svc; std::string type; };
    std::vector<NfEntry> nfs = {
        {"amf-01", "open5gs-amfd",  "AMF"},
        {"smf-01", "open5gs-smfd",  "SMF"},
        {"upf-01", "open5gs-upfd",  "UPF"},
        {"pcf-01", "open5gs-pcfd",  "PCF"},
        {"nrf-01", "open5gs-nrfd",  "NRF"},
        {"ausf-01","open5gs-ausfd", "AUSF"},
        {"udm-01", "open5gs-udmd",  "UDM"},
        {"udr-01", "open5gs-udrd",  "UDR"},
    };

    for (auto& nf : nfs) {
        NfLoadAnalytics n;
        n.nfInstanceId = nf.id;
        n.nfType       = nf.type;

        bool running = DataCollector::isNfRunning(nf.svc);
        if (!running) {
            n.status   = "DOWN";
            n.cpuUsage = 0;
            n.memUsage = 0;
        } else {
            // Distribute system CPU/mem across NFs proportionally (approximation)
            // In production you'd read per-process /proc/<pid>/stat
            n.cpuUsage = m.cpuPercent / nfs.size();
            n.memUsage = m.memPercent / nfs.size();
            if (n.cpuUsage > cfg.cpuThreshold / nfs.size() * 2 ||
                n.memUsage > cfg.memThreshold / nfs.size() * 2) {
                n.status = "OVERLOADED";
            } else {
                n.status = "NORMAL";
            }
        }
        d.nfLoadList.push_back(n);
    }
    return d;
}

// ─── NETWORK_PERFORMANCE ──────────────────────────────────────────────────

AnalyticsData AnalyticsEngine::computeNetworkPerformance(
        const SystemMetrics& m,
        const SystemMetrics& prev,
        float intervalSec,
        const NwdafConfig& cfg) {

    AnalyticsData d;
    d.analyticsId = AnalyticsId::NETWORK_PERFORMANCE;
    d.timeStamp   = nowIso8601();

    long rxDelta = m.totalRxBytes - prev.totalRxBytes;
    long txDelta = m.totalTxBytes - prev.totalTxBytes;
    if (rxDelta < 0) rxDelta = 0;
    if (txDelta < 0) txDelta = 0;

    float rxMbps = (float)rxDelta * 8.0f / (intervalSec * 1e6f);
    float txMbps = (float)txDelta * 8.0f / (intervalSec * 1e6f);

    d.networkPerf.avgThroughputMbps = rxMbps + txMbps;
    d.networkPerf.avgLatencyMs      = estimateLatency(m.cpuPercent);
    d.networkPerf.packetLossRate    = estimatePacketLoss(m.cpuPercent);
    d.networkPerf.activeUes         = DataCollector::countActiveUesFromLogs();
    d.networkPerf.activeSessions    = DataCollector::estimateActiveSessions();

    // Determine congestion level
    float load = m.cpuPercent / 100.0f;
    if (load < 0.40f)      d.networkPerf.congestionLevel = "LOW";
    else if (load < 0.65f) d.networkPerf.congestionLevel = "MEDIUM";
    else if (load < 0.85f) d.networkPerf.congestionLevel = "HIGH";
    else                   d.networkPerf.congestionLevel = "CRITICAL";

    LOG_INFO("Analytics", "NETWORK_PERFORMANCE: throughput=" +
        std::to_string(d.networkPerf.avgThroughputMbps) + " Mbps, level=" +
        d.networkPerf.congestionLevel);

    return d;
}

// ─── ABNORMAL_BEHAVIOUR ───────────────────────────────────────────────────

AnalyticsData AnalyticsEngine::computeAbnormalBehaviour(
        const SystemMetrics& m, const NwdafConfig& cfg) {

    AnalyticsData d;
    d.analyticsId = AnalyticsId::ABNORMAL_BEHAVIOUR;
    d.timeStamp   = nowIso8601();

    // Traffic volume exceed
    if (m.cpuPercent > cfg.cpuThreshold) {
        AbnormalBehaviourAnalytics a;
        a.excepId    = "TRAF_VOLUME_EXCEED";
        a.excepLevel = m.cpuPercent / 100.0f;
        a.affectedUes = DataCollector::countActiveUesFromLogs();
        a.description = "CPU overload detected. Possible mass-simultaneous-access event. "
                        "CPU=" + std::to_string((int)m.cpuPercent) + "%";
        d.abnormalList.push_back(a);
    }

    // Memory pressure
    if (m.memPercent > cfg.memThreshold) {
        AbnormalBehaviourAnalytics a;
        a.excepId    = "UNEXPECTED_WAKEUP";
        a.excepLevel = m.memPercent / 100.0f;
        a.affectedUes = 0;
        a.description = "Memory pressure detected. Possible session storm. "
                        "MEM=" + std::to_string((int)m.memPercent) + "%";
        d.abnormalList.push_back(a);
    }

    if (d.abnormalList.empty()) {
        // No anomalies — add a normal entry
        AbnormalBehaviourAnalytics a;
        a.excepId    = "NONE";
        a.excepLevel = 0.0f;
        a.affectedUes = 0;
        a.description = "No abnormal behaviour detected";
        d.abnormalList.push_back(a);
    }

    return d;
}

// ─── QoS_SUSTAINABILITY ───────────────────────────────────────────────────

AnalyticsData AnalyticsEngine::computeQosSustainability(
        const SystemMetrics& m, const NwdafConfig& cfg) {

    AnalyticsData d;
    d.analyticsId = AnalyticsId::QOS_SUSTAINABILITY;
    d.timeStamp   = nowIso8601();

    float load = m.cpuPercent / 100.0f;
    float memLoad = m.memPercent / 100.0f;
    float combined = (load * 0.6f) + (memLoad * 0.4f);

    d.qosSustain.sustainabilityScore = 1.0f - combined;

    if (combined < 0.50f) {
        d.qosSustain.prediction = "SUSTAINABLE";
        d.qosSustain.predictedDegradationSecs = 0;
    } else if (combined < 0.75f) {
        d.qosSustain.prediction = "AT_RISK";
        // Rough linear extrapolation: 100 seconds at current rate
        d.qosSustain.predictedDegradationSecs = (int)(100.0f * (1.0f - combined));
    } else {
        d.qosSustain.prediction = "UNSUSTAINABLE";
        d.qosSustain.predictedDegradationSecs = (int)(30.0f * (1.0f - combined));
    }

    LOG_INFO("Analytics", "QoS_SUSTAINABILITY: score=" +
        std::to_string(d.qosSustain.sustainabilityScore) +
        ", prediction=" + d.qosSustain.prediction);

    return d;
}

// ─── Helpers ──────────────────────────────────────────────────────────────

float AnalyticsEngine::estimateLatency(float cpuPercent) {
    // Simple model: baseline 5ms, +1ms per 10% CPU load
    return 5.0f + (cpuPercent / 10.0f);
}

float AnalyticsEngine::estimatePacketLoss(float cpuPercent) {
    if (cpuPercent < 70.0f) return 0.0f;
    return (cpuPercent - 70.0f) / 300.0f;  // up to ~0.1 at 100% CPU
}
