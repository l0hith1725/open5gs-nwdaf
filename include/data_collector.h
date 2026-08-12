#pragma once
#include "nwdaf_types.h"
#include <string>

#include <unordered_set>
#include <mutex>

class DataCollector {
public:
    static float        readCpuPercent();
    static float        readMemPercent();
    static IfaceStats   readIfaceStats(const std::string& iface);
    static int          estimateActiveSessions();
    
    // Fallback: log scraping since Open5GS lacks Namf_EventExposure
    static int          countActiveUesFromLogs();

    // 3GPP Rel-17 Event Exposure state (unused in Open5GS)
    static void         addUe(const std::string& supi);
    static void         removeUe(const std::string& supi);
    static int          countActiveUes();

    static bool         isNfRunning(const std::string& service);
    static SystemMetrics collect(const std::string& iface = "ogstun");

private:
    static std::unordered_set<std::string> activeUes_;
    static std::mutex ueMutex_;
};
