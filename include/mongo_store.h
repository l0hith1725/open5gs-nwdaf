#pragma once

#include "config.h"

#include <string>

class MongoStore {
public:
    explicit MongoStore(const NwdafConfig& cfg);

    bool isEnabled() const;
    bool insertDocument(const std::string& collection, const std::string& jsonDoc) const;

private:
    std::string mongoUri_;
    std::string mongoDb_;
};