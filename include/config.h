#pragma once
#include <string>
#include <fstream>
#include <sstream>
#include <map>
#include <iostream>

struct NwdafConfig {
    // NRF
    std::string nrfAddress    = "127.0.0.10";
    int         nrfPort       = 7777;

    // AMF (for event exposure subscription)
    std::string amfAddress    = "127.0.0.12";
    int         amfPort       = 7777;

    // SMF (for event exposure subscription)
    std::string smfAddress    = "127.0.0.13";
    int         smfPort       = 7777;

    // Self
    std::string nwdafAddress  = "127.0.0.30";
    int         nwdafPort     = 7779;
    std::string nfInstanceId  = "nwdaf-999-01";

    // PLMN
    std::string mcc           = "999";
    std::string mnc           = "70";

    // PCF callback (where NWDAF pushes notifications)
    std::string pcfNotifUri   = "http://127.0.0.13:7778/npcf-smpolicy/v1/nwdaf-notif";

    // Network interface to monitor (GTP tunnel)
    std::string monitorIface  = "ogstun";

    // Heartbeat interval seconds
    int heartbeatIntervalSec  = 10;

    // Analytics collection interval seconds
    int collectionIntervalSec = 5;

    // Congestion thresholds
    float cpuThreshold        = 80.0f;   // % — triggers ABNORMAL_BEHAVIOUR
    float memThreshold        = 85.0f;
    float congestionThreshold = 0.70f;   // 0-1

    // MongoDB
    std::string mongoUri      = "mongodb://localhost:27017";
    std::string mongoDb       = "open5gs";

    static NwdafConfig fromFile(const std::string& path) {
        NwdafConfig cfg;
        std::ifstream f(path);
        if (!f.is_open()) {
            std::cerr << "[Config] File not found: " << path
                      << " — using defaults\n";
            return cfg;
        }
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 1);
            // trim
            auto trim = [](std::string& s) {
                while (!s.empty() && (s.front()==' '||s.front()=='\t')) s.erase(s.begin());
                while (!s.empty() && (s.back()==' '||s.back()=='\r'||s.back()=='\n')) s.pop_back();
            };
            trim(key); trim(val);

            if (key == "nrf_address")           cfg.nrfAddress = val;
            else if (key == "nrf_port")         cfg.nrfPort = std::stoi(val);
            else if (key == "amf_address")      cfg.amfAddress = val;
            else if (key == "amf_port")         cfg.amfPort = std::stoi(val);
            else if (key == "smf_address")      cfg.smfAddress = val;
            else if (key == "smf_port")         cfg.smfPort = std::stoi(val);
            else if (key == "nwdaf_address")    cfg.nwdafAddress = val;
            else if (key == "nwdaf_port")       cfg.nwdafPort = std::stoi(val);
            else if (key == "nf_instance_id")   cfg.nfInstanceId = val;
            else if (key == "mcc")              cfg.mcc = val;
            else if (key == "mnc")              cfg.mnc = val;
            else if (key == "pcf_notif_uri")    cfg.pcfNotifUri = val;
            else if (key == "monitor_iface")    cfg.monitorIface = val;
            else if (key == "heartbeat_sec")    cfg.heartbeatIntervalSec = std::stoi(val);
            else if (key == "collection_sec")   cfg.collectionIntervalSec = std::stoi(val);
            else if (key == "cpu_threshold")    cfg.cpuThreshold = std::stof(val);
            else if (key == "mem_threshold")    cfg.memThreshold = std::stof(val);
            else if (key == "congestion_threshold") cfg.congestionThreshold = std::stof(val);
            else if (key == "mongo_uri")        cfg.mongoUri = val;
            else if (key == "mongo_db")         cfg.mongoDb = val;
        }
        return cfg;
    }
};
