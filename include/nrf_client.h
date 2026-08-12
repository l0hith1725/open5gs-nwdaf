#pragma once
#include "nwdaf_types.h"
#include "config.h"

class NrfClient {
public:
    explicit NrfClient(const NwdafConfig& cfg);
    ~NrfClient();

    bool registerWithNrf();
    bool sendHeartbeat();
    void deregister();
    bool isRegistered() const { return registered_; }
    bool subscribeToAmfEvents();
    bool subscribeToSmfEvents();

private:
    void buildProfile();

    NwdafConfig cfg_;
    NfProfile   profile_;
    bool        registered_ = false;
};
