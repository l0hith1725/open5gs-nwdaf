#include "sbi_server.h"
#include "json_helper.h"
#include "logger.h"
#include <cstring>
#include <sstream>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <thread>
#include <algorithm>
#include <memory>

// ─── HTTP/1.1 minimal server (avoids nghttp2 dependency for portability) ───
// In production: replace with nghttp2 or Boost.Beast for HTTP/2

static std::string httpResponse(int code, const std::string& body,
                                const std::string& contentType = "application/json") {
    std::string status;
    switch (code) {
        case 200: status = "200 OK"; break;
        case 201: status = "201 Created"; break;
        case 204: status = "204 No Content"; break;
        case 400: status = "400 Bad Request"; break;
        case 404: status = "404 Not Found"; break;
        case 405: status = "405 Method Not Allowed"; break;
        default:  status = std::to_string(code) + " Error"; break;
    }
    std::ostringstream r;
    r << "HTTP/1.1 " << status << "\r\n";
    r << "Content-Type: " << contentType << "\r\n";
    r << "Content-Length: " << body.size() << "\r\n";
    r << "Access-Control-Allow-Origin: *\r\n";
    r << "Connection: close\r\n\r\n";
    r << body;
    return r.str();
}

// ─── Parse HTTP request ────────────────────────────────────────────────────

struct HttpRequest {
    std::string method;
    std::string path;
    std::string query;
    std::string body;
    std::map<std::string, std::string> params;
};

static HttpRequest parseRequest(const std::string& raw) {
    HttpRequest req;
    std::istringstream ss(raw);
    std::string line;
    std::getline(ss, line);
    if (line.back() == '\r') line.pop_back();

    std::istringstream ls(line);
    std::string fullPath;
    ls >> req.method >> fullPath;

    auto qpos = fullPath.find('?');
    if (qpos != std::string::npos) {
        req.path  = fullPath.substr(0, qpos);
        req.query = fullPath.substr(qpos + 1);
        // Parse query params
        std::istringstream qs(req.query);
        std::string kv;
        while (std::getline(qs, kv, '&')) {
            auto eq = kv.find('=');
            if (eq != std::string::npos)
                req.params[kv.substr(0, eq)] = kv.substr(eq + 1);
        }
    } else {
        req.path = fullPath;
    }

    // Skip headers, find body
    bool inBody = false;
    while (std::getline(ss, line)) {
        if (line == "\r" || line == "") { inBody = true; continue; }
        if (inBody) req.body += line + "\n";
    }
    return req;
}

static std::string trimCopy(std::string value) {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t' ||
                              value.front() == '\n' || value.front() == '\r')) {
        value.erase(value.begin());
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' ||
                              value.back() == '\n' || value.back() == '\r')) {
        value.pop_back();
    }
    return value;
}

static std::string buildRawEventDoc(const std::string& source,
                                    const std::string& eventType,
                                    const std::string& details,
                                    const std::string& payload) {
    return "{\n"
        "  \"source\": \"" + escapeJson(source) + "\",\n"
        "  \"eventType\": \"" + escapeJson(eventType) + "\",\n"
        "  \"receivedAt\": \"" + nowIso8601() + "\",\n"
        "  \"details\": \"" + escapeJson(details) + "\",\n"
        "  \"payload\": " + payload + "\n"
        "}";
}

// ─── Route handler ─────────────────────────────────────────────────────────

std::string SbiServer::handleRequest(const HttpRequest& req) {
    LOG_DEBUG("SBI", req.method + " " + req.path);

    // ── GET /nwdaf-analytics/v1/analytics?analyticsId=X ──
    if (req.method == "GET" && req.path == "/nwdaf-analytics/v1/analytics") {
        auto it = req.params.find("analyticsId");
        if (it == req.params.end())
            return httpResponse(400, R"({"error":"analyticsId required"})");

        std::string id = it->second;
        AnalyticsData data;

        // Collect fresh metrics
        SystemMetrics current = DataCollector::collect(cfg_.monitorIface);

        if (id == "NF_LOAD") {
            data = AnalyticsEngine::computeNfLoad(current, cfg_);
        } else if (id == "NETWORK_PERFORMANCE") {
            data = AnalyticsEngine::computeNetworkPerformance(
                current, prevMetrics_, cfg_.collectionIntervalSec, cfg_);
        } else if (id == "ABNORMAL_BEHAVIOUR") {
            data = AnalyticsEngine::computeAbnormalBehaviour(current, cfg_);
        } else if (id == "QoS_SUSTAINABILITY") {
            data = AnalyticsEngine::computeQosSustainability(current, cfg_);
        } else if (id == "SERVICE_EXPERIENCE") {
            data = AnalyticsEngine::computeQosSustainability(current, cfg_);
            data.analyticsId = AnalyticsId::SERVICE_EXPERIENCE;
        } else {
            // Default: network performance for unknown IDs
            data = AnalyticsEngine::computeNetworkPerformance(
                current, prevMetrics_, cfg_.collectionIntervalSec, cfg_);
        }

        return httpResponse(200, analyticsDataToJson(data));
    }

    // ── POST /nwdaf-analytics/v1/subscriptions ──
    if (req.method == "POST" && req.path == "/nwdaf-analytics/v1/subscriptions") {
        std::string notifUri  = jsonField(req.body, "notifUri");
        std::string analIdStr = jsonField(req.body, "analyticsId");
        std::string thrStr    = jsonField(req.body, "threshold");

        if (notifUri.empty() || analIdStr.empty())
            return httpResponse(400, R"({"error":"notifUri and analyticsId required"})");

        AnalyticsId aid = stringToAnalyticsId(analIdStr);
        float threshold = thrStr.empty() ? 0.7f : std::stof(thrStr);
        std::string subId = notifier_->addSubscription(notifUri, aid, threshold);

        NwdafSubscription sub;
        sub.subscriptionId = subId;
        sub.notifUri       = notifUri;
        sub.analyticsId    = aid;
        sub.threshold      = threshold;

        return httpResponse(201, subscriptionToJson(sub));
    }

    // ── DELETE /nwdaf-analytics/v1/subscriptions/{id} ──
    if (req.method == "DELETE" &&
        req.path.rfind("/nwdaf-analytics/v1/subscriptions/", 0) == 0) {
        std::string subId = req.path.substr(
            std::string("/nwdaf-analytics/v1/subscriptions/").size());
        if (notifier_->removeSubscription(subId))
            return httpResponse(204, "");
        else
            return httpResponse(404, R"({"error":"subscription not found"})");
    }

    // ── GET /nwdaf-analytics/v1/subscriptions ──
    if (req.method == "GET" && req.path == "/nwdaf-analytics/v1/subscriptions") {
        auto subs = notifier_->getSubscriptions();
        std::ostringstream o;
        o << "[\n";
        for (size_t i = 0; i < subs.size(); i++) {
            o << subscriptionToJson(subs[i]);
            if (i + 1 < subs.size()) o << ",";
            o << "\n";
        }
        o << "]";
        return httpResponse(200, o.str());
    }

    // ── GET /health ──
    if (req.method == "GET" && req.path == "/health") {
        return httpResponse(200, R"({"status":"UP","nf":"NWDAF","spec":"3GPP Rel-17"})");
    }

    // ── GET / (info page) ──
    if (req.method == "GET" && (req.path == "/" || req.path == "/info")) {
        std::string info = R"({
  "nf": "NWDAF",
  "spec": "3GPP Rel-17 TS 23.288 / TS 29.520",
  "endpoints": [
    "GET  /nwdaf-analytics/v1/analytics?analyticsId={ID}",
    "POST /nwdaf-analytics/v1/subscriptions",
    "DELETE /nwdaf-analytics/v1/subscriptions/{id}",
    "GET  /nwdaf-analytics/v1/subscriptions",
    "GET  /health"
  ],
  "analyticsIds": [
        "NF_LOAD","UE_COMMUNICATION","ABNORMAL_BEHAVIOUR",
        "QoS_SUSTAINABILITY","SERVICE_EXPERIENCE","NETWORK_PERFORMANCE"
  ]
})";
        return httpResponse(200, info);
    }

    // ── POST /nwdaf-events/v1/amf-callbacks (3GPP Rel-17 Event Exposure) ──
    if (req.method == "POST" && req.path == "/nwdaf-events/v1/amf-callbacks") {
        std::string supi = jsonField(req.body, "supi");
        std::string rmState = jsonField(req.body, "rmState");
        std::string payload = trimCopy(req.body);
        
        if (!supi.empty() && !rmState.empty()) {
            if (rmState == "REGISTERED") {
                LOG_INFO("SBI", "AMF Event: UE " + supi + " REGISTERED");
                DataCollector::addUe(supi);
            } else if (rmState == "DEREGISTERED") {
                LOG_INFO("SBI", "AMF Event: UE " + supi + " DEREGISTERED");
                DataCollector::removeUe(supi);
            }
        }

        if (mongoStore_) {
            mongoStore_->insertDocument(
                "amf_events",
                buildRawEventDoc("AMF", rmState, "supi=" + supi, payload));
        }

        return httpResponse(204, ""); // 204 No Content per TS 29.518
    }

    // ── POST /nwdaf-events/v1/smf-callbacks ──
    if (req.method == "POST" && req.path == "/nwdaf-events/v1/smf-callbacks") {
        std::string supi = jsonField(req.body, "supi");
        std::string sessionId = jsonField(req.body, "pduSessionId");
        if (sessionId.empty()) sessionId = jsonField(req.body, "sessionId");
        std::string status = jsonField(req.body, "status");
        if (status.empty()) status = jsonField(req.body, "eventType");
        std::string payload = trimCopy(req.body);

        std::string details = "supi=" + supi;
        if (!sessionId.empty()) details += ", sessionId=" + sessionId;
        if (!status.empty()) details += ", status=" + status;

        LOG_INFO("SBI", "SMF Event: " + details);

        if (mongoStore_) {
            mongoStore_->insertDocument(
                "smf_events",
                buildRawEventDoc("SMF", status.empty() ? "PDU_SESSION_EVENT" : status,
                                 details, payload));
        }

        return httpResponse(204, "");
    }

    return httpResponse(404, R"({"error":"endpoint not found"})");
}

// ─── Client connection handler ─────────────────────────────────────────────

void SbiServer::handleClient(int clientFd) {
    char buf[8192] = {0};
    int n = recv(clientFd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) { close(clientFd); return; }

    std::string raw(buf, n);
    HttpRequest req = parseRequest(raw);
    std::string response = handleRequest(req);

    send(clientFd, response.c_str(), response.size(), 0);
    close(clientFd);
}

// ─── Main server loop ──────────────────────────────────────────────────────

SbiServer::SbiServer(const NwdafConfig& cfg,
                     std::shared_ptr<Notifier> notifier,
                     SystemMetrics& prevMetrics,
                     std::shared_ptr<MongoStore> mongoStore)
    : cfg_(cfg), notifier_(notifier), mongoStore_(std::move(mongoStore)), prevMetrics_(prevMetrics) {}

void SbiServer::run() {
    int serverFd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) {
        LOG_ERROR("SBI", "Failed to create socket");
        return;
    }

    int opt = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(cfg_.nwdafPort);

    auto tryBind = [&](const std::string& address) {
        addr.sin_addr.s_addr = inet_addr(address.c_str());
        return bind(serverFd, (sockaddr*)&addr, sizeof(addr));
    };

    if (tryBind(cfg_.nwdafAddress) < 0) {
        LOG_WARN("SBI", "Bind failed on " + cfg_.nwdafAddress + ":" +
            std::to_string(cfg_.nwdafPort) + " — falling back to 0.0.0.0");
        if (tryBind("0.0.0.0") < 0) {
            LOG_ERROR("SBI", "Bind failed on all local addresses for port " +
                std::to_string(cfg_.nwdafPort));
            close(serverFd);
            return;
        }
    }

    listen(serverFd, 32);
    LOG_INFO("SBI", "NWDAF SBI listening on :" + std::to_string(cfg_.nwdafPort));

    while (running_) {
        sockaddr_in clientAddr{};
        socklen_t len = sizeof(clientAddr);
        int clientFd = accept(serverFd, (sockaddr*)&clientAddr, &len);
        if (clientFd < 0) continue;

        // Handle each client in a detached thread
        std::thread([this, clientFd]() {
            handleClient(clientFd);
        }).detach();
    }

    close(serverFd);
}

void SbiServer::stop() { running_ = false; }
