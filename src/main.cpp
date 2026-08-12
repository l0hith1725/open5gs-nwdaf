#include "config.h"
#include "logger.h"
#include "nrf_client.h"
#include "data_collector.h"
#include "analytics_engine.h"
#include "notifier.h"
#include "sbi_server.h"
#include "mongo_store.h"

#include <csignal>
#include <thread>
#include <chrono>
#include <atomic>
#include <iostream>
#include <memory>

// ─── Global shutdown flag ──────────────────────────────────────────────────

static std::atomic<bool> g_running{true};
static std::shared_ptr<NrfClient>  g_nrf;
static std::shared_ptr<SbiServer>  g_sbi;

static void signalHandler(int sig) {
    LOG_INFO("NWDAF", "Signal " + std::to_string(sig) + " received — shutting down");
    g_running = false;
    if (g_sbi)  g_sbi->stop();
    if (g_nrf)  g_nrf->deregister();
}

// ─── Main ──────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    std::string configPath = "config/nwdaf.conf";
    if (argc > 1) configPath = argv[1];

    std::signal(SIGINT,  signalHandler);
    std::signal(SIGTERM, signalHandler);

    // ── Load config ──
    NwdafConfig cfg = NwdafConfig::fromFile(configPath);

    std::cout << "\n";
    std::cout << "╔══════════════════════════════════════════════════╗\n";
    std::cout << "║        NWDAF — 3GPP Rel-17  TS 23.288           ║\n";
    std::cout << "║   Network Data Analytics Function for Open5GS   ║\n";
    std::cout << "║   Disaster-Resilient QoS Management System      ║\n";
    std::cout << "╚══════════════════════════════════════════════════╝\n\n";

    LOG_INFO("NWDAF", "Config: NRF=" + cfg.nrfAddress + ":" +
             std::to_string(cfg.nrfPort) +
             " | Self=" + cfg.nwdafAddress + ":" + std::to_string(cfg.nwdafPort));
    LOG_INFO("NWDAF", "Monitor iface: " + cfg.monitorIface);
    LOG_INFO("NWDAF", "Collection interval: " +
             std::to_string(cfg.collectionIntervalSec) + "s");

    // ── Shared state ──
    SystemMetrics prevMetrics = DataCollector::collect(cfg.monitorIface);
    auto mongoStore = std::make_shared<MongoStore>(cfg);
    auto notifier = std::make_shared<Notifier>(cfg, mongoStore);

    // ── NRF registration ──
    g_nrf = std::make_shared<NrfClient>(cfg);
    g_nrf->registerWithNrf();

    // ── SBI server (own thread) ──
    g_sbi = std::make_shared<SbiServer>(cfg, notifier, prevMetrics, mongoStore);
    std::thread sbiThread([&]() { g_sbi->run(); });

    // Wait for SBI server to bind, then subscribe to AMF/SMF events
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    g_nrf->subscribeToAmfEvents();
    g_nrf->subscribeToSmfEvents();

    // ── Heartbeat thread ──
    std::thread hbThread([&]() {
        while (g_running) {
            std::this_thread::sleep_for(
                std::chrono::seconds(cfg.heartbeatIntervalSec));
            if (!g_running) break;
            if (!g_nrf->sendHeartbeat()) {
                LOG_WARN("HB", "Heartbeat failed — retrying registration");
                g_nrf->registerWithNrf();
            }
        }
    });

    // ── Analytics collection loop ──────────────────────────────────────────
    LOG_INFO("NWDAF", "Analytics collection started. Press Ctrl+C to stop.\n");

    while (g_running) {
        std::this_thread::sleep_for(
            std::chrono::seconds(cfg.collectionIntervalSec));
        if (!g_running) break;

        // Collect current metrics
        SystemMetrics current = DataCollector::collect(cfg.monitorIface);

        // ── Compute all analytics ──

        // 1. Network Performance
        auto netPerf = AnalyticsEngine::computeNetworkPerformance(
            current, prevMetrics, (float)cfg.collectionIntervalSec, cfg);
        notifier->notify(netPerf);

        // 2. NF Load
        auto nfLoad = AnalyticsEngine::computeNfLoad(current, cfg);
        notifier->notify(nfLoad);

        // 3. Abnormal Behaviour — check disaster threshold
        auto abnormal = AnalyticsEngine::computeAbnormalBehaviour(current, cfg);
        notifier->notify(abnormal);

        bool disasterDetected = false;
        for (auto& a : abnormal.abnormalList) {
            if (a.excepLevel >= cfg.congestionThreshold &&
                a.excepId != "NONE") {
                disasterDetected = true;
            }
        }

        // 4. QoS Sustainability
        auto qos = AnalyticsEngine::computeQosSustainability(current, cfg);
        notifier->notify(qos);

        auto serviceExperience = qos;
        serviceExperience.analyticsId = AnalyticsId::SERVICE_EXPERIENCE;
        notifier->notify(serviceExperience);

        // ── Disaster event: push directly to PCF ──
        if (disasterDetected || qos.qosSustain.prediction == "UNSUSTAINABLE") {
            LOG_WARN("NWDAF", "🚨 DISASTER CONGESTION DETECTED — notifying PCF");
            notifier->notifyDisaster(abnormal);
        }

        // ── Console summary ──
        std::cout << "\n── NWDAF Cycle ────────────────────────────────\n";
        std::cout << "  CPU:         " << current.cpuPercent << " %\n";
        std::cout << "  MEM:         " << current.memPercent << " %\n";
        std::cout << "  Congestion:  " << netPerf.networkPerf.congestionLevel << "\n";
        std::cout << "  QoS:         " << qos.qosSustain.prediction << "\n";
        std::cout << "  Throughput:  " << netPerf.networkPerf.avgThroughputMbps << " Mbps\n";
        std::cout << "  Active UEs:  " << netPerf.networkPerf.activeUes << "\n";
        if (disasterDetected)
            std::cout << "  *** DISASTER ALERT — PCF NOTIFIED ***\n";
        std::cout << "───────────────────────────────────────────────\n";

        prevMetrics = current;
    }

    // ── Cleanup ──
    LOG_INFO("NWDAF", "Waiting for threads to exit...");
    if (hbThread.joinable())  hbThread.join();
    if (sbiThread.joinable()) sbiThread.join();
    LOG_INFO("NWDAF", "Shutdown complete.");
    return 0;
}
