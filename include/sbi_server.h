#pragma once
#include "nwdaf_types.h"
#include "config.h"
#include "analytics_engine.h"
#include "data_collector.h"
#include "notifier.h"
#include "mongo_store.h"
#include <memory>
#include <atomic>
#include <map>

struct HttpRequest;

class SbiServer {
public:
    SbiServer(const NwdafConfig& cfg,
              std::shared_ptr<Notifier> notifier,
              SystemMetrics& prevMetrics,
              std::shared_ptr<MongoStore> mongoStore);

    void run();   // blocking
    void stop();

private:
    std::string handleRequest(const HttpRequest& req);
    void        handleClient(int clientFd);

    NwdafConfig                cfg_;
    std::shared_ptr<Notifier>  notifier_;
    std::shared_ptr<MongoStore> mongoStore_;
    SystemMetrics&             prevMetrics_;
    std::atomic<bool>          running_{true};
};
