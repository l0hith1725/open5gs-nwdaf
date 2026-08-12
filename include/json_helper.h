#pragma once
#include "nwdaf_types.h"
#include <sstream>
#include <iomanip>
#include <ctime>

// Minimal JSON builder — no external dependency needed

inline std::string nowIso8601() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&t));
    return std::string(buf);
}

inline std::string escapeJson(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"')  out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

// ─── NF Profile → JSON (TS 29.510) ────────────────────────────────────────

inline std::string nfProfileToJson(const NfProfile& p) {
    std::ostringstream o;
    o << "{\n";
    o << "  \"nfInstanceId\": \"" << p.nfInstanceId << "\",\n";
    o << "  \"nfType\": \"NWDAF\",\n";
    o << "  \"nfStatus\": \"REGISTERED\",\n";
    o << "  \"ipv4Addresses\": [\"" << p.ipv4Address << "\"],\n";
    o << "  \"sbiPorts\": [" << p.sbiPort << "],\n";
    o << "  \"plmnList\": [{\"mcc\": \"" << p.plmnId.mcc
      << "\", \"mnc\": \"" << p.plmnId.mnc << "\"}],\n";
    o << "  \"nfServices\": [\n";
    for (size_t i = 0; i < p.nfServices.size(); i++) {
        const auto& svc = p.nfServices[i];
        o << "    {\n";
        o << "      \"serviceInstanceId\": \"" << svc.serviceInstanceId << "\",\n";
        o << "      \"serviceName\": \"" << svc.serviceName << "\",\n";
        o << "      \"versions\": [{\"apiVersionInUri\": \"v1\", \"apiFullVersion\": \"1.0.0\"}],\n";
        o << "      \"scheme\": \"http\",\n";
        o << "      \"nfServiceStatus\": \"REGISTERED\",\n";
        o << "      \"apiPrefix\": \"" << svc.apiPrefix << "\"\n";
        o << "    }";
        if (i + 1 < p.nfServices.size()) o << ",";
        o << "\n";
    }
    o << "  ],\n";
    o << "  \"nwdafInfo\": {\n";
    o << "    \"analyticsIds\": [";
    for (size_t i = 0; i < p.nwdafInfo.analyticsIds.size(); i++) {
        o << "\"" << p.nwdafInfo.analyticsIds[i] << "\"";
        if (i + 1 < p.nwdafInfo.analyticsIds.size()) o << ", ";
    }
    o << "]\n  }\n}";
    return o.str();
}

// ─── Analytics → JSON (TS 29.520) ─────────────────────────────────────────

inline std::string nfLoadToJson(const AnalyticsData& d) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(2);
    o << "{\n  \"analyticsId\": \"NF_LOAD\",\n";
    o << "  \"timeStamp\": \"" << d.timeStamp << "\",\n";
    o << "  \"nfLoadLevelList\": [\n";
    for (size_t i = 0; i < d.nfLoadList.size(); i++) {
        const auto& n = d.nfLoadList[i];
        o << "    {\n";
        o << "      \"nfInstanceId\": \"" << n.nfInstanceId << "\",\n";
        o << "      \"nfType\": \"" << n.nfType << "\",\n";
        o << "      \"nfCpuUsage\": " << n.cpuUsage << ",\n";
        o << "      \"nfMemoryUsage\": " << n.memUsage << ",\n";
        o << "      \"nfPduSessionNumber\": " << n.pduSessions << ",\n";
        o << "      \"nfStatus\": \"" << n.status << "\"\n";
        o << "    }";
        if (i + 1 < d.nfLoadList.size()) o << ",";
        o << "\n";
    }
    o << "  ]\n}";
    return o.str();
}

inline std::string networkPerfToJson(const AnalyticsData& d) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(3);
    const auto& n = d.networkPerf;
    o << "{\n  \"analyticsId\": \"NETWORK_PERFORMANCE\",\n";
    o << "  \"timeStamp\": \"" << d.timeStamp << "\",\n";
    o << "  \"networkAreaInfo\": {\"plmn\": {\"mcc\": \"001\", \"mnc\": \"01\"}},\n";
    o << "  \"avgThroughputMbps\": " << n.avgThroughputMbps << ",\n";
    o << "  \"avgLatencyMs\": " << n.avgLatencyMs << ",\n";
    o << "  \"packetLossRate\": " << n.packetLossRate << ",\n";
    o << "  \"activeUes\": " << n.activeUes << ",\n";
    o << "  \"activeSessions\": " << n.activeSessions << ",\n";
    o << "  \"congestionLevel\": \"" << n.congestionLevel << "\"\n}";
    return o.str();
}

inline std::string abnormalToJson(const AnalyticsData& d) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(3);
    o << "{\n  \"analyticsId\": \"ABNORMAL_BEHAVIOUR\",\n";
    o << "  \"timeStamp\": \"" << d.timeStamp << "\",\n";
    o << "  \"abnormalReports\": [\n";
    for (size_t i = 0; i < d.abnormalList.size(); i++) {
        const auto& a = d.abnormalList[i];
        o << "    {\n";
        o << "      \"excepId\": \"" << a.excepId << "\",\n";
        o << "      \"excepLevel\": " << a.excepLevel << ",\n";
        o << "      \"affectedUes\": " << a.affectedUes << ",\n";
        o << "      \"description\": \"" << escapeJson(a.description) << "\"\n";
        o << "    }";
        if (i + 1 < d.abnormalList.size()) o << ",";
        o << "\n";
    }
    o << "  ]\n}";
    return o.str();
}

inline std::string qosSustainToJson(const AnalyticsData& d) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(3);
    const auto& q = d.qosSustain;
    o << "{\n  \"analyticsId\": \"QoS_SUSTAINABILITY\",\n";
    o << "  \"timeStamp\": \"" << d.timeStamp << "\",\n";
    o << "  \"sustainabilityScore\": " << q.sustainabilityScore << ",\n";
    o << "  \"prediction\": \"" << q.prediction << "\",\n";
    o << "  \"predictedDegradationSecs\": " << q.predictedDegradationSecs << "\n}";
    return o.str();
}

inline std::string serviceExperienceToJson(const AnalyticsData& d) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(3);
    const auto& q = d.qosSustain;
    o << "{\n  \"analyticsId\": \"SERVICE_EXPERIENCE\",\n";
    o << "  \"timeStamp\": \"" << d.timeStamp << "\",\n";
    o << "  \"sustainabilityScore\": " << q.sustainabilityScore << ",\n";
    o << "  \"prediction\": \"" << q.prediction << "\",\n";
    o << "  \"predictedDegradationSecs\": " << q.predictedDegradationSecs << "\n}";
    return o.str();
}

inline std::string analyticsDataToJson(const AnalyticsData& d) {
    switch (d.analyticsId) {
        case AnalyticsId::NF_LOAD:            return nfLoadToJson(d);
        case AnalyticsId::NETWORK_PERFORMANCE: return networkPerfToJson(d);
        case AnalyticsId::ABNORMAL_BEHAVIOUR:  return abnormalToJson(d);
        case AnalyticsId::QOS_SUSTAINABILITY:  return qosSustainToJson(d);
        case AnalyticsId::SERVICE_EXPERIENCE:   return serviceExperienceToJson(d);
        default: return networkPerfToJson(d);
    }
}

// ─── Subscription → JSON ───────────────────────────────────────────────────

inline std::string subscriptionToJson(const NwdafSubscription& s) {
    std::ostringstream o;
    o << "{\n";
    o << "  \"subscriptionId\": \"" << s.subscriptionId << "\",\n";
    o << "  \"notifUri\": \"" << s.notifUri << "\",\n";
    o << "  \"analyticsId\": \"" << analyticsIdToString(s.analyticsId) << "\",\n";
    o << "  \"threshold\": " << s.threshold << "\n}";
    return o.str();
}

// ─── Simple JSON field extractor ───────────────────────────────────────────

inline std::string jsonField(const std::string& json, const std::string& key) {
    std::string search = "\"" + key + "\"";
    auto pos = json.find(search);
    if (pos == std::string::npos) return "";
    pos = json.find(":", pos);
    if (pos == std::string::npos) return "";
    pos++;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) pos++;
    if (pos >= json.size()) return "";
    if (json[pos] == '"') {
        auto end = json.find('"', pos + 1);
        if (end == std::string::npos) return "";
        return json.substr(pos + 1, end - pos - 1);
    }
    // numeric or bool
    auto end = json.find_first_of(",}\n", pos);
    if (end == std::string::npos) end = json.size();
    std::string val = json.substr(pos, end - pos);
    // trim
    while (!val.empty() && (val.back() == ' ' || val.back() == '\r')) val.pop_back();
    return val;
}
