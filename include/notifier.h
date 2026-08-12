#pragma once
#include "nwdaf_types.h"
#include "config.h"
#include "mongo_store.h"
#include <map>
#include <mutex>
#include <vector>
#include <memory>

class Notifier {
public:
    Notifier(const NwdafConfig& cfg, std::shared_ptr<MongoStore> mongoStore);

    std::string addSubscription(const std::string& notifUri,
                                AnalyticsId id,
                                float threshold = 0.7f);

    bool removeSubscription(const std::string& id);

    // Push analytics to all matching subscribers
    void notify(const AnalyticsData& data);

    // Push disaster alert directly to PCF
    void notifyDisaster(const AnalyticsData& data);

    std::vector<NwdafSubscription> getSubscriptions() const;

private:
    bool shouldDeliver(const NwdafSubscription& sub, const AnalyticsData& data) const;

    NwdafConfig cfg_;
    std::shared_ptr<MongoStore> mongoStore_;
    mutable std::mutex mu_;
    std::map<std::string, NwdafSubscription> subs_;
    int nextId_ = 1;
};
