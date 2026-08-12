#include "notifier.h"
#include "json_helper.h"
#include "logger.h"
#include <curl/curl.h>
#include <sstream>
#include <utility>

static size_t writeDiscard(void*, size_t size, size_t nmemb, void*) {
    return size * nmemb;
}

static int httpPost(const std::string& url, const std::string& body) {
    CURL* curl = curl_easy_init();
    if (!curl) return -1;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeDiscard);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 3L);

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) return -1;
    return (int)httpCode;
}

// ─── Notifier ─────────────────────────────────────────────────────────────

Notifier::Notifier(const NwdafConfig& cfg, std::shared_ptr<MongoStore> mongoStore)
    : cfg_(cfg), mongoStore_(std::move(mongoStore)) {}

bool Notifier::shouldDeliver(const NwdafSubscription& sub, const AnalyticsData& data) const {
    if (sub.analyticsId == data.analyticsId) return true;
    if (sub.analyticsId != AnalyticsId::SERVICE_EXPERIENCE) return false;
    return data.analyticsId == AnalyticsId::QOS_SUSTAINABILITY ||
           data.analyticsId == AnalyticsId::NETWORK_PERFORMANCE ||
           data.analyticsId == AnalyticsId::ABNORMAL_BEHAVIOUR;
}

std::string Notifier::addSubscription(const std::string& notifUri,
                                       AnalyticsId id,
                                       float threshold) {
    std::lock_guard<std::mutex> lock(mu_);
    NwdafSubscription sub;
    sub.subscriptionId = "sub-" + std::to_string(nextId_++);
    sub.notifUri       = notifUri;
    sub.analyticsId    = id;
    sub.threshold      = threshold;
    sub.expiry         = std::chrono::system_clock::now() + std::chrono::hours(24);
    sub.active         = true;
    subs_[sub.subscriptionId] = sub;
    LOG_INFO("Notifier", "New subscription " + sub.subscriptionId +
             " -> " + notifUri + " for " + analyticsIdToString(id));
    return sub.subscriptionId;
}

bool Notifier::removeSubscription(const std::string& id) {
    std::lock_guard<std::mutex> lock(mu_);
    return subs_.erase(id) > 0;
}

void Notifier::notify(const AnalyticsData& data) {
    std::lock_guard<std::mutex> lock(mu_);
    auto now = std::chrono::system_clock::now();
    std::string json = analyticsDataToJson(data);

    // Build notification envelope per TS 29.520
    std::string envelope = "{\n"
        "  \"subscriptionId\": \"__ID__\",\n"
        "  \"analyticsId\": \"" + analyticsIdToString(data.analyticsId) + "\",\n"
        "  \"timeStamp\": \"" + data.timeStamp + "\",\n"
        "  \"analyticsData\": " + json + "\n"
        "}";

    for (auto& [id, sub] : subs_) {
        if (!sub.active) continue;
        if (!shouldDeliver(sub, data)) continue;
        if (now > sub.expiry) { sub.active = false; continue; }

        std::string body = envelope;
        // Replace placeholder with actual ID
        auto pos = body.find("__ID__");
        if (pos != std::string::npos) body.replace(pos, 6, sub.subscriptionId);

        int code = httpPost(sub.notifUri, body);
        if (code >= 200 && code < 300) {
            LOG_INFO("Notifier", "Pushed to PCF [" + sub.subscriptionId + "] HTTP " +
                     std::to_string(code));
        } else {
            LOG_WARN("Notifier", "Push failed to " + sub.notifUri +
                     " HTTP " + std::to_string(code));
        }

        if (mongoStore_) {
            std::string doc = "{\n"
                "  \"source\": \"NWDAF\",\n"
                "  \"eventType\": \"ANALYTICS_NOTIFICATION\",\n"
                "  \"subscriptionId\": \"" + escapeJson(sub.subscriptionId) + "\",\n"
                "  \"targetUri\": \"" + escapeJson(sub.notifUri) + "\",\n"
                "  \"analyticsId\": \"" + escapeJson(analyticsIdToString(data.analyticsId)) + "\",\n"
                "  \"timeStamp\": \"" + escapeJson(data.timeStamp) + "\",\n"
                "  \"httpStatus\": " + std::to_string(code) + ",\n"
                "  \"payload\": " + body + "\n"
                "}";
            mongoStore_->insertDocument("analytics_notifications", doc);
        }
    }
}

// ─── Also push to configured PCF URI directly when disaster threshold hit ──

void Notifier::notifyDisaster(const AnalyticsData& data) {
    if (cfg_.pcfNotifUri.empty()) return;

    std::string json = analyticsDataToJson(data);
    std::string body = "{\n"
        "  \"event\": \"DISASTER_CONGESTION\",\n"
        "  \"analyticsId\": \"" + analyticsIdToString(data.analyticsId) + "\",\n"
        "  \"timeStamp\": \"" + data.timeStamp + "\",\n"
        "  \"analyticsData\": " + json + ",\n"
        "  \"recommendation\": {\n"
        "    \"action\": \"REPRIORITIZE_QOS\",\n"
        "    \"targetUeGroups\": [\"EMERGENCY\", \"FIRST_RESPONDER\"],\n"
        "    \"qosParams\": {\n"
        "      \"5qi\": 1,\n"
        "      \"arp\": {\"priorityLevel\": 1, \"preemptCap\": \"MAY_PREEMPT\"},\n"
        "      \"mbrUl\": \"10 Mbps\",\n"
        "      \"mbrDl\": \"10 Mbps\"\n"
        "    }\n"
        "  }\n"
        "}";

    LOG_WARN("Notifier", "DISASTER EVENT — pushing to PCF at " + cfg_.pcfNotifUri);
    int code = httpPost(cfg_.pcfNotifUri, body);
    LOG_INFO("Notifier", "PCF disaster notification HTTP " + std::to_string(code));

    if (mongoStore_) {
        std::string doc = "{\n"
            "  \"source\": \"NWDAF\",\n"
            "  \"eventType\": \"PCF_DISASTER_NOTIFICATION\",\n"
            "  \"targetUri\": \"" + escapeJson(cfg_.pcfNotifUri) + "\",\n"
            "  \"analyticsId\": \"" + escapeJson(analyticsIdToString(data.analyticsId)) + "\",\n"
            "  \"timeStamp\": \"" + escapeJson(data.timeStamp) + "\",\n"
            "  \"httpStatus\": " + std::to_string(code) + ",\n"
            "  \"payload\": " + body + "\n"
            "}";
        mongoStore_->insertDocument("pcf_actions", doc);
    }
}

std::vector<NwdafSubscription> Notifier::getSubscriptions() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<NwdafSubscription> result;
    for (auto& [id, sub] : subs_) result.push_back(sub);
    return result;
}
