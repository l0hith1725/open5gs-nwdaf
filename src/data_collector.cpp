#include "data_collector.h"
#include "logger.h"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstring>
#include <dirent.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>
#include <algorithm>
#include <string.h>

std::unordered_set<std::string> DataCollector::activeUes_;
std::mutex DataCollector::ueMutex_;

// ─── CPU Usage ─────────────────────────────────────────────────────────────

static long prevIdle = 0, prevTotal = 0;

float DataCollector::readCpuPercent() {
    std::ifstream f("/proc/stat");
    if (!f.is_open()) return 0.0f;
    std::string line;
    std::getline(f, line);  // first line: cpu aggregate
    std::istringstream ss(line);
    std::string tag;
    long user, nice, system, idle, iowait, irq, softirq, steal;
    ss >> tag >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal;
    long idleAll  = idle + iowait;
    long totalAll = user + nice + system + idle + iowait + irq + softirq + steal;
    long diffIdle  = idleAll  - prevIdle;
    long diffTotal = totalAll - prevTotal;
    prevIdle  = idleAll;
    prevTotal = totalAll;
    if (diffTotal == 0) return 0.0f;
    return 100.0f * (1.0f - (float)diffIdle / (float)diffTotal);
}

// ─── Memory Usage ──────────────────────────────────────────────────────────

float DataCollector::readMemPercent() {
    std::ifstream f("/proc/meminfo");
    if (!f.is_open()) return 0.0f;
    long total = 0, available = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream ss(line);
            std::string k; ss >> k >> total;
        }
        if (line.rfind("MemAvailable:", 0) == 0) {
            std::istringstream ss(line);
            std::string k; ss >> k >> available;
        }
    }
    if (total == 0) return 0.0f;
    return 100.0f * (1.0f - (float)available / (float)total);
}

// ─── Network Interface Stats ───────────────────────────────────────────────

IfaceStats DataCollector::readIfaceStats(const std::string& iface) {
    IfaceStats stats;
    stats.name = iface;
    // /sys/class/net/<iface>/statistics/
    auto base = "/sys/class/net/" + iface + "/statistics/";
    auto readVal = [&](const std::string& file) -> long {
        std::ifstream f(base + file);
        long v = 0;
        if (f.is_open()) f >> v;
        return v;
    };
    stats.rxBytes   = readVal("rx_bytes");
    stats.txBytes   = readVal("tx_bytes");
    stats.rxPackets = readVal("rx_packets");
    stats.txPackets = readVal("tx_packets");
    return stats;
}

// ─── Count active PDU sessions from MongoDB subscriber count ───────────────
// We approximate via /proc — count open5gs smf process file descriptors
// (real deployments would use mongocxx; this avoids a heavy dependency)

int DataCollector::estimateActiveSessions() {
    int count = 0;
    DIR* proc = opendir("/proc");
    if (!proc) return 0;
    struct dirent* ent;
    while ((ent = readdir(proc)) != nullptr) {
        // check if directory name is all digits (PID)
        std::string name = ent->d_name;
        bool isDigit = !name.empty() && std::all_of(name.begin(), name.end(), ::isdigit);
        if (!isDigit) continue;
        std::string cmdline = "/proc/" + name + "/cmdline";
        std::ifstream f(cmdline);
        std::string cmd;
        std::getline(f, cmd);
        // look for open5gs SMF daemon
        if (cmd.find("open5gs-smfd") != std::string::npos ||
            cmd.find("smfd") != std::string::npos) {
            // count fd directory entries as proxy for connections
            std::string fdDir = "/proc/" + name + "/fd";
            DIR* fds = opendir(fdDir.c_str());
            if (fds) {
                int fdCount = 0;
                while (readdir(fds)) fdCount++;
                closedir(fds);
                count += std::max(0, fdCount - 10); // subtract stdio etc
            }
        }
    }
    closedir(proc);
    return count / 4;  // rough divisor — each session ~4 fds
}

// ─── Count registered UEs from journald (fallback) ──────────────────────────

int DataCollector::countActiveUesFromLogs() {
    FILE* pipe = popen(
        "journalctl -u open5gs-amfd -n 200 --no-pager -o short 2>/dev/null"
        " | grep -c 'Registration complete' 2>/dev/null",
        "r");
    if (!pipe) return 0;
    char buf[32] = {0};
    if (fgets(buf, sizeof(buf), pipe) == nullptr) {
        pclose(pipe);
        return 0;
    }
    pclose(pipe);
    int val = atoi(buf);
    return val > 0 ? val : 0;
}

// ─── 3GPP Rel-17 Event Exposure state ──────────────────────────────────────────

void DataCollector::addUe(const std::string& supi) {
    std::lock_guard<std::mutex> lock(ueMutex_);
    activeUes_.insert(supi);
}

void DataCollector::removeUe(const std::string& supi) {
    std::lock_guard<std::mutex> lock(ueMutex_);
    activeUes_.erase(supi);
}

int DataCollector::countActiveUes() {
    std::lock_guard<std::mutex> lock(ueMutex_);
    return activeUes_.size();
}

// ─── Check if an Open5GS NF service is running ─────────────────────────────

bool DataCollector::isNfRunning(const std::string& service) {
    std::string cmd = "systemctl is-active --quiet " + service + " 2>/dev/null";
    return system(cmd.c_str()) == 0;
}

// ─── Aggregate system metrics ──────────────────────────────────────────────

SystemMetrics DataCollector::collect(const std::string& iface) {
    SystemMetrics m;
    m.cpuPercent = readCpuPercent();
    m.memPercent = readMemPercent();
    auto ifStats = readIfaceStats(iface);
    m.ifaces.push_back(ifStats);
    m.totalRxBytes = ifStats.rxBytes;
    m.totalTxBytes = ifStats.txBytes;
    return m;
}
