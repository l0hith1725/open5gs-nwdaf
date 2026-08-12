# open5gs-nwdaf

**3GPP Rel-17 NWDAF (Network Data Analytics Function) for Open5GS**
Disaster-Resilient QoS Management — TS 23.288 / TS 29.520

---

## What This Is

A standalone C++17 daemon (`open5gs-nwdafd`) that runs alongside your existing Open5GS baremetal deployment. It requires **no patches to Open5GS** and integrates purely through standard 3GPP SBI interfaces and OS-level data sources.

### The Problem It Solves

During disaster events (train accidents, earthquakes, mass-casualty incidents), thousands of users simultaneously attempt communication. The 5G core has no built-in mechanism to detect this and reprioritize QoS automatically. This NWDAF:

1. Collects real-time metrics from Open5GS NFs and the host OS
2. Computes 3GPP-defined analytics (NF load, congestion, QoS sustainability)
3. Detects disaster-level congestion patterns
4. Pushes notifications to PCF so it can reprioritize emergency traffic (5QI=1, ARP=1)

### Data Flow

```
Open5GS NFs (AMF, SMF, UPF, PCF)
        │
  │  SBI event subscriptions + MongoDB + journald + /sys/class/net + systemd
        ▼
     NWDAF  ←── this daemon
        │
        │  analytics push (Nnwdaf_AnalyticsSubscription, TS 29.520)
        ▼
       PCF  ──►  SMF  ──►  UPF
        │
        ▼
  Live QoS policy change (5QI, ARP, MBR, AMBR)
```

---

## 3GPP Specifications

| Spec     | Role |
|----------|------|
| TS 23.288 | NWDAF architecture and analytics IDs |
| TS 29.520 | Nnwdaf SBI REST API |
| TS 29.510 | NRF registration and heartbeat |
| TS 29.508 | AMF/SMF event exposure subscriptions |
| TS 29.512 | PCF SM policy (target of notifications) |

---

## Analytics IDs Implemented

| ID | What It Measures |
|----|-----------------|
| `NF_LOAD` | CPU/memory load per Open5GS NF, status (NORMAL/OVERLOADED/DOWN) |
| `NETWORK_PERFORMANCE` | Throughput, latency, packet loss, congestion level, active UEs |
| `ABNORMAL_BEHAVIOUR` | Congestion anomalies (`TRAF_VOLUME_EXCEED`, memory pressure) |
| `QoS_SUSTAINABILITY` | Score 0–1, prediction (SUSTAINABLE/AT_RISK/UNSUSTAINABLE) |
| `SERVICE_EXPERIENCE` | QoS-derived service experience feed for PCF subscriptions |

---

## Requirements

- Ubuntu 20.04 / 22.04 / 24.04
- Open5GS installed and running (baremetal)
- CMake ≥ 3.16
- GCC ≥ 9 (C++17)
- libcurl4-openssl-dev

```bash
sudo apt-get install -y cmake build-essential libcurl4-openssl-dev
```

---

## Build

```bash
git clone <this-repo>
cd open5gs-nwdaf

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel $(nproc)
```

Binary: `./build/open5gs-nwdafd`

---

## Configuration

Edit `config/nwdaf.conf`:

```ini
# Match your Open5GS NRF address (default: 127.0.0.10:7777)
nrf_address = 127.0.0.10
nrf_port    = 7777

# NWDAF SBI listen address
nwdaf_address = 127.0.0.30
nwdaf_port    = 7779

amf_address = 127.0.0.12
amf_port    = 7777

smf_address = 127.0.0.13
smf_port    = 7777

# Your PLMN (must match Open5GS)
mcc = 001
mnc = 01

# Where to push disaster notifications (PCF callback)
pcf_notif_uri = http://127.0.0.5:7778/npcf-smpolicy/v1/nwdaf-notif

# GTP tunnel interface name (check: ip link | grep ogstun)
monitor_iface = ogstun

# How often to collect + compute (seconds)
collection_sec = 5

# Disaster trigger thresholds
cpu_threshold         = 80.0   # CPU % for ABNORMAL_BEHAVIOUR
congestion_threshold  = 0.70   # 0–1 score for disaster PCF notification

# MongoDB persistence
mongo_uri = mongodb://localhost:27017
mongo_db  = open5gs
```

---

## Run

### Directly

```bash
./build/open5gs-nwdafd config/nwdaf.conf
```

### As a systemd service

```bash
sudo cmake --install build
sudo systemctl daemon-reload
sudo systemctl enable --now open5gs-nwdaf
sudo journalctl -u open5gs-nwdaf -f
```

---

## REST API

Base URL: `http://127.0.0.30:7779`

### Pull analytics (no subscription needed)

```bash
# NF load across all Open5GS NFs
curl "http://127.0.0.30:7779/nwdaf-analytics/v1/analytics?analyticsId=NF_LOAD"

# Network performance + congestion level
curl "http://127.0.0.30:7779/nwdaf-analytics/v1/analytics?analyticsId=NETWORK_PERFORMANCE"

# Anomaly detection
curl "http://127.0.0.30:7779/nwdaf-analytics/v1/analytics?analyticsId=ABNORMAL_BEHAVIOUR"

# QoS sustainability prediction
curl "http://127.0.0.30:7779/nwdaf-analytics/v1/analytics?analyticsId=QoS_SUSTAINABILITY"

# Service experience analytics for PCF
curl "http://127.0.0.30:7779/nwdaf-analytics/v1/analytics?analyticsId=SERVICE_EXPERIENCE"
```

### Subscribe for push notifications (TS 29.520)

```bash
# PCF subscribes — NWDAF will push when threshold is crossed
curl -X POST http://127.0.0.30:7779/nwdaf-analytics/v1/subscriptions \
  -H "Content-Type: application/json" \
  -d '{
    "notifUri": "http://127.0.0.5:7778/npcf-smpolicy/v1/nwdaf-notif",
    "analyticsId": "ABNORMAL_BEHAVIOUR",
    "threshold": 0.7
  }'
# Returns: {"subscriptionId": "sub-1", ...}
```

### List and delete subscriptions

```bash
curl http://127.0.0.30:7779/nwdaf-analytics/v1/subscriptions
curl -X DELETE http://127.0.0.30:7779/nwdaf-analytics/v1/subscriptions/sub-1
```

### Health check

```bash
curl http://127.0.0.30:7779/health
# {"status":"UP","nf":"NWDAF","spec":"3GPP Rel-17"}
```

---

## Run the Test Suite

```bash
chmod +x scripts/test_endpoints.sh
./scripts/test_endpoints.sh
```

The harness now also posts synthetic AMF/SMF callbacks and checks MongoDB collections so you can verify the live data path even before end-to-end Open5GS event exposure is fully available.

---

## What Happens at Runtime (Console Output)

```
── NWDAF Cycle ────────────────────────────────
  CPU:         23.4 %
  MEM:         61.2 %
  Congestion:  LOW
  QoS:         SUSTAINABLE
  Throughput:  48.3 Mbps
  Active UEs:  12
───────────────────────────────────────────────

── NWDAF Cycle ────────────────────────────────
  CPU:         87.1 %
  MEM:         84.0 %
  Congestion:  CRITICAL
  QoS:         UNSUSTAINABLE
  Throughput:  6.1 Mbps
  Active UEs:  843
  *** DISASTER ALERT — PCF NOTIFIED ***
───────────────────────────────────────────────
```

When a disaster is detected, NWDAF pushes a notification to PCF that includes:

```json
{
  "event": "DISASTER_CONGESTION",
  "analyticsId": "ABNORMAL_BEHAVIOUR",
  "recommendation": {
    "action": "REPRIORITIZE_QOS",
    "targetUeGroups": ["EMERGENCY", "FIRST_RESPONDER"],
    "qosParams": {
      "5qi": 1,
      "arp": {"priorityLevel": 1, "preemptCap": "MAY_PREEMPT"},
      "mbrUl": "10 Mbps",
      "mbrDl": "10 Mbps"
    }
  }
}
```

PCF uses this to update SM policies via SMF → UPF, giving emergency traffic guaranteed priority.

---

## Project Structure

```
open5gs-nwdaf/
├── CMakeLists.txt
├── config/
│   └── nwdaf.conf          ← edit this for your deployment
├── include/
│   ├── nwdaf_types.h       ← 3GPP data structures (TS 29.520 / TS 29.571)
│   ├── json_helper.h       ← JSON serialization (no external dep)
│   ├── config.h            ← config parser
│   ├── logger.h            ← thread-safe logger
│   ├── data_collector.h    ← metrics collection interface
│   ├── analytics_engine.h  ← analytics computation interface
│   ├── nrf_client.h        ← NRF registration (TS 29.510)
│   ├── notifier.h          ← push notification manager
│   └── sbi_server.h        ← HTTP SBI server
├── src/
│   ├── main.cpp            ← daemon entry point + collection loop
│   ├── data_collector.cpp  ← /proc, /sys, journald, systemd
│   ├── analytics_engine.cpp← NF_LOAD, NETWORK_PERFORMANCE, ABNORMAL, QoS
│   ├── nrf_client.cpp      ← NRF PUT + PATCH heartbeat
│   ├── notifier.cpp        ← subscription management + PCF push
│   └── sbi_server.cpp      ← HTTP/1.1 REST server
├── systemd/
│   └── open5gs-nwdaf.service
└── scripts/
    ├── build.sh
    └── test_endpoints.sh
```

---

## Next Steps (Phase 2)

This NWDAF is the foundation. The next phase integrates:
- **LSTM** — sequence prediction of congestion onset
- **DQN** — reinforcement learning for optimal QoS action selection
- **3GPP Guardrail** — spec-compliant bounds on any ML-driven policy change

---

## License

Apache-2.0
