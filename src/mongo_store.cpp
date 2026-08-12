#include "mongo_store.h"
#include "logger.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>
#include <unistd.h>

namespace {

std::string shellQuote(const std::string& value) {
    std::string out = "'";
    for (char c : value) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out += c;
        }
    }
    out += "'";
    return out;
}

std::string makeTempFile(const std::string& suffix) {
    std::string pattern = "/tmp/nwdaf-mongo-XXXXXX" + suffix;
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');
    int fd = mkstemps(buffer.data(), static_cast<int>(suffix.size()));
    if (fd < 0) return {};
    close(fd);
    return std::string(buffer.data());
}

}  // namespace

MongoStore::MongoStore(const NwdafConfig& cfg)
    : mongoUri_(cfg.mongoUri), mongoDb_(cfg.mongoDb) {}

bool MongoStore::isEnabled() const {
    return !mongoUri_.empty() && !mongoDb_.empty();
}

bool MongoStore::insertDocument(const std::string& collection,
                                const std::string& jsonDoc) const {
    if (!isEnabled()) return false;

    std::string jsonPath = makeTempFile(".json");
    std::string jsPath = makeTempFile(".js");
    if (jsonPath.empty() || jsPath.empty()) {
        LOG_WARN("Mongo", "Failed to allocate temporary files for persistence");
        return false;
    }

    {
        std::ofstream jsonFile(jsonPath);
        jsonFile << jsonDoc;
    }

    {
        std::ofstream jsFile(jsPath);
        jsFile << "const doc = JSON.parse(cat(" << shellQuote(jsonPath) << "));;\n";
        jsFile << "db.getCollection(" << shellQuote(collection)
               << ").insertOne(doc);\n";
    }

    std::string target = mongoUri_ + "/" + mongoDb_;
    std::string command = "mongosh --quiet " + shellQuote(target) + " " + shellQuote(jsPath)
        + " >/tmp/nwdaf-mongo.log 2>&1";

    int rc = std::system(command.c_str());

    std::remove(jsonPath.c_str());
    std::remove(jsPath.c_str());

    if (rc != 0) {
        LOG_WARN("Mongo", "mongosh insert failed for collection " + collection);
        return false;
    }

    LOG_DEBUG("Mongo", "Inserted document into " + collection);
    return true;
}