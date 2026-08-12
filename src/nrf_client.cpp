#include "nrf_client.h"
#include "json_helper.h"
#include "logger.h"
#include <curl/curl.h>
#include <sstream>

// ─── libcurl write callback ────────────────────────────────────────────────

static size_t writeCallback(void* contents, size_t size, size_t nmemb, std::string* out) {
    size_t total = size * nmemb;
    out->append((char*)contents, total);
    return total;
}

// ─── HTTP PUT helper ───────────────────────────────────────────────────────

static int httpPut(const std::string& url, const std::string& body,
                   std::string& response) {
    CURL* curl = curl_easy_init();
    if (!curl) return -1;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_PRIOR_KNOWLEDGE);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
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

// ─── HTTP POST helper ───────────────────────────────────────────────────────

static int httpPost(const std::string& url, const std::string& body,
                    std::string& response) {
    CURL* curl = curl_easy_init();
    if (!curl) return -1;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "POST");
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_PRIOR_KNOWLEDGE);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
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

// ─── HTTP PATCH helper (heartbeat) ────────────────────────────────────────

static int httpPatch(const std::string& url, const std::string& body,
                     std::string& response) {
    CURL* curl = curl_easy_init();
    if (!curl) return -1;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json-patch+json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PATCH");
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_PRIOR_KNOWLEDGE);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) return -1;
    return (int)httpCode;
}

// ─── NrfClient ────────────────────────────────────────────────────────────

NrfClient::NrfClient(const NwdafConfig& cfg) : cfg_(cfg) {
    curl_global_init(CURL_GLOBAL_ALL);
    buildProfile();
}

NrfClient::~NrfClient() {
    curl_global_cleanup();
}

void NrfClient::buildProfile() {
    profile_.nfInstanceId = cfg_.nfInstanceId;
    profile_.nfType       = "NWDAF";
    profile_.nfStatus     = "REGISTERED";
    profile_.ipv4Address  = cfg_.nwdafAddress;
    profile_.sbiPort      = cfg_.nwdafPort;
    profile_.plmnId.mcc   = cfg_.mcc;
    profile_.plmnId.mnc   = cfg_.mnc;

    // Register Nnwdaf services per TS 29.510
    NfService analytics;
    analytics.serviceInstanceId = cfg_.nfInstanceId + "-analyticsinfo";
    analytics.serviceName       = "nnwdaf-analyticsinfo";
    analytics.version           = "v1";
    analytics.apiPrefix         = "http://" + cfg_.nwdafAddress + ":" +
                                  std::to_string(cfg_.nwdafPort) +
                                  "/nwdaf-analytics/v1";
    profile_.nfServices.push_back(analytics);

    NfService events;
    events.serviceInstanceId = cfg_.nfInstanceId + "-eventssubscription";
    events.serviceName       = "nnwdaf-eventssubscription";
    events.version           = "v1";
    events.apiPrefix         = "http://" + cfg_.nwdafAddress + ":" +
                               std::to_string(cfg_.nwdafPort) +
                               "/nwdaf-analytics/v1";
    profile_.nfServices.push_back(events);

    profile_.nwdafInfo.analyticsIds = {
        "NF_LOAD", "UE_MOBILITY", "UE_COMMUNICATION",
        "ABNORMAL_BEHAVIOUR", "QoS_SUSTAINABILITY",
        "SERVICE_EXPERIENCE", "NETWORK_PERFORMANCE"
    };
}

bool NrfClient::registerWithNrf() {
    std::string url = "http://" + cfg_.nrfAddress + ":" +
                      std::to_string(cfg_.nrfPort) +
                      "/nnrf-nfm/v1/nf-instances/" + cfg_.nfInstanceId;

    std::string body = nfProfileToJson(profile_);
    std::string response;

    LOG_INFO("NRF", "Registering with NRF at " + url);
    int code = httpPut(url, body, response);

    if (code == 200 || code == 201) {
        registered_ = true;
        LOG_INFO("NRF", "Registered successfully (HTTP " + std::to_string(code) + ")");
        return true;
    } else {
        LOG_WARN("NRF", "Registration returned HTTP " + std::to_string(code) +
                 " — NRF may not be running. Continuing in standalone mode.");
        registered_ = false;
        return false;
    }
}

bool NrfClient::sendHeartbeat() {
    if (!registered_) return false;

    std::string url = "http://" + cfg_.nrfAddress + ":" +
                      std::to_string(cfg_.nrfPort) +
                      "/nnrf-nfm/v1/nf-instances/" + cfg_.nfInstanceId;

    // JSON Patch per TS 29.510 §5.3.2.4
    std::string body = R"([{"op":"replace","path":"/nfStatus","value":"REGISTERED"}])";
    std::string response;

    int code = httpPatch(url, body, response);
    if (code == 200 || code == 204) {
        LOG_DEBUG("NRF", "Heartbeat OK");
        return true;
    } else {
        LOG_WARN("NRF", "Heartbeat failed HTTP " + std::to_string(code));
        registered_ = false;
        return false;
    }
}

void NrfClient::deregister() {
    if (!registered_) return;
    CURL* curl = curl_easy_init();
    if (!curl) return;
    std::string url = "http://" + cfg_.nrfAddress + ":" +
                      std::to_string(cfg_.nrfPort) +
                      "/nnrf-nfm/v1/nf-instances/" + cfg_.nfInstanceId;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 3L);
    curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    LOG_INFO("NRF", "Deregistered from NRF");
}

bool NrfClient::subscribeToAmfEvents() {
    std::string url = "http://" + cfg_.amfAddress + ":" +
                      std::to_string(cfg_.amfPort) +
                      "/namf-evts/v1/subscriptions";
                      
    std::string notifUri = "http://" + cfg_.nwdafAddress + ":" +
                           std::to_string(cfg_.nwdafPort) +
                           "/nwdaf-events/v1/amf-callbacks";

    // 3GPP TS 29.518 Namf_EventExposure Create Subscription
    std::string body = R"({
        "eventList": [
            {
                "event": "REGISTRATION_STATE_REPORT"
            }
        ],
        "eventNotifyUri": ")" + notifUri + R"(",
        "notifyCorrelationId": "nwdaf-amf-sub-1",
        "nfId": ")" + cfg_.nfInstanceId + R"("
    })";

    LOG_INFO("AMF", "Subscribing to Namf_EventExposure at " + url);
    
    std::string response;
    int code = httpPost(url, body, response);
    
    if (code == 201) {
        LOG_INFO("AMF", "Successfully subscribed to AMF events");
        return true;
    } else {
        LOG_WARN("AMF", "Failed to subscribe to AMF events (HTTP " + std::to_string(code) + ")");
        return false;
    }
}

bool NrfClient::subscribeToSmfEvents() {
    std::string url = "http://" + cfg_.smfAddress + ":" +
                      std::to_string(cfg_.smfPort) +
                      "/nsmf-event-exposure/v1/subscriptions";

    std::string notifUri = "http://" + cfg_.nwdafAddress + ":" +
                           std::to_string(cfg_.nwdafPort) +
                           "/nwdaf-events/v1/smf-callbacks";

    std::string body = R"({
        "eventList": [
            {
                "event": "PDU_SESSION_STATUS"
            }
        ],
        "eventNotifyUri": ")" + notifUri + R"(",
        "notifyCorrelationId": "nwdaf-smf-sub-1",
        "nfId": ")" + cfg_.nfInstanceId + R"("
    })";

    LOG_INFO("SMF", "Subscribing to Nsmf_EventExposure at " + url);

    std::string response;
    int code = httpPost(url, body, response);

    if (code == 201) {
        LOG_INFO("SMF", "Successfully subscribed to SMF events");
        return true;
    }

    LOG_WARN("SMF", "Failed to subscribe to SMF events (HTTP " + std::to_string(code) + ")");
    return false;
}
