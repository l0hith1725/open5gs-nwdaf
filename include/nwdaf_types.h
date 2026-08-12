#pragma once
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <chrono>
#include <ctime>

// ─── 3GPP TS 29.571 Common Types ───────────────────────────────────────────

struct Snssai {
    int sst = 1;
    std::string sd = "000001";
};

struct PlmnId {
    std::string mcc = "001";
    std::string mnc = "01";
};

// ─── NF Profile (TS 29.510) ────────────────────────────────────────────────

struct NwdafInfo {
    std::vector<std::string> analyticsIds;
};

struct NfService {
    std::string serviceInstanceId;
    std::string serviceName;
    std::string version;
    std::string scheme = "http";
    std::string nfServiceStatus = "REGISTERED";
    std::string apiPrefix;
};

struct NfProfile {
    std::string nfInstanceId;
    std::string nfType = "NWDAF";
    std::string nfStatus = "REGISTERED";
    PlmnId plmnId;
    std::string ipv4Address;
    int sbiPort;
    std::vector<NfService> nfServices;
    NwdafInfo nwdafInfo;
};

// ─── Analytics IDs (TS 23.288) ─────────────────────────────────────────────

enum class AnalyticsId {
    NF_LOAD,
    UE_MOBILITY,
    UE_COMMUNICATION,
    ABNORMAL_BEHAVIOUR,
    QOS_SUSTAINABILITY,
    SERVICE_EXPERIENCE,
    NETWORK_PERFORMANCE
};

inline std::string analyticsIdToString(AnalyticsId id) {
    switch(id) {
        case AnalyticsId::NF_LOAD:            return "NF_LOAD";
        case AnalyticsId::UE_MOBILITY:        return "UE_MOBILITY";
        case AnalyticsId::UE_COMMUNICATION:   return "UE_COMMUNICATION";
        case AnalyticsId::ABNORMAL_BEHAVIOUR: return "ABNORMAL_BEHAVIOUR";
        case AnalyticsId::QOS_SUSTAINABILITY: return "QoS_SUSTAINABILITY";
        case AnalyticsId::SERVICE_EXPERIENCE: return "SERVICE_EXPERIENCE";
        case AnalyticsId::NETWORK_PERFORMANCE:return "NETWORK_PERFORMANCE";
        default: return "UNKNOWN";
    }
}

inline AnalyticsId stringToAnalyticsId(const std::string& s) {
    if (s == "NF_LOAD")             return AnalyticsId::NF_LOAD;
    if (s == "UE_COMMUNICATION")    return AnalyticsId::UE_COMMUNICATION;
    if (s == "ABNORMAL_BEHAVIOUR")  return AnalyticsId::ABNORMAL_BEHAVIOUR;
    if (s == "QoS_SUSTAINABILITY")  return AnalyticsId::QOS_SUSTAINABILITY;
    if (s == "SERVICE_EXPERIENCE")  return AnalyticsId::SERVICE_EXPERIENCE;
    if (s == "NETWORK_PERFORMANCE") return AnalyticsId::NETWORK_PERFORMANCE;
    if (s == "UE_MOBILITY")         return AnalyticsId::UE_MOBILITY;
    return AnalyticsId::NF_LOAD;
}

// ─── Analytics Data Structures (TS 29.520) ─────────────────────────────────

struct NfLoadAnalytics {
    std::string nfInstanceId;
    std::string nfType;
    float       cpuUsage    = 0.0f;  // 0-100 %
    float       memUsage    = 0.0f;  // 0-100 %
    int         pduSessions = 0;
    std::string status;              // OVERLOADED | NORMAL | DEGRADED
};

struct UeCommunicationAnalytics {
    std::string supi;
    long        ulBytes = 0;
    long        dlBytes = 0;
    float       ulThroughputKbps = 0.0f;
    float       dlThroughputKbps = 0.0f;
    int         activeSessions   = 0;
};

struct AbnormalBehaviourAnalytics {
    std::string excepId;             // e.g. TRAF_VOLUME_EXCEED
    float       excepLevel = 0.0f;  // 0-1 severity
    int         affectedUes = 0;
    std::string description;
};

struct NetworkPerformanceAnalytics {
    float avgThroughputMbps = 0.0f;
    float avgLatencyMs      = 0.0f;
    float packetLossRate    = 0.0f;
    int   activeUes         = 0;
    int   activeSessions    = 0;
    std::string congestionLevel; // LOW | MEDIUM | HIGH | CRITICAL
};

struct QosSustainabilityAnalytics {
    std::string snssai;
    float       sustainabilityScore = 1.0f; // 0-1, lower = worse
    std::string prediction;                 // SUSTAINABLE | AT_RISK | UNSUSTAINABLE
    int         predictedDegradationSecs = 0;
};

struct AnalyticsData {
    AnalyticsId                              analyticsId;
    std::string                              timeStamp;
    std::vector<NfLoadAnalytics>             nfLoadList;
    std::vector<UeCommunicationAnalytics>    ueCommList;
    std::vector<AbnormalBehaviourAnalytics>  abnormalList;
    NetworkPerformanceAnalytics              networkPerf;
    QosSustainabilityAnalytics               qosSustain;
};

// ─── Subscription (TS 29.520) ──────────────────────────────────────────────

struct NwdafSubscription {
    std::string subscriptionId;
    std::string notifUri;          // PCF callback URL
    AnalyticsId analyticsId;
    float       threshold = 0.7f;  // trigger level
    std::chrono::system_clock::time_point expiry;
    bool        active = true;
};

// ─── Collected Raw Metrics ─────────────────────────────────────────────────

struct IfaceStats {
    std::string name;
    long rxBytes = 0;
    long txBytes = 0;
    long rxPackets = 0;
    long txPackets = 0;
};

struct SystemMetrics {
    float cpuPercent   = 0.0f;
    float memPercent   = 0.0f;
    long  totalRxBytes = 0;
    long  totalTxBytes = 0;
    std::vector<IfaceStats> ifaces;
};
