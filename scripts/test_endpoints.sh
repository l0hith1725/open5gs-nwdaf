#!/bin/bash
# ─── NWDAF endpoint test script ───────────────────────────────────────────
# Run this while open5gs-nwdafd is running

BASE="${BASE:-http://127.0.0.30:7779}"
MONGO_URI="${MONGO_URI:-mongodb://localhost:27017/open5gs}"
SEP="──────────────────────────────────────────"

echo ""
echo "╔══════════════════════════════════════════╗"
echo "║       NWDAF Endpoint Test Suite         ║"
echo "╚══════════════════════════════════════════╝"
echo ""

pass() { echo "  ✓ $1"; }
fail() { echo "  ✗ $1"; }

check() {
    local label="$1"; local url="$2"; local method="${3:-GET}"
    local data="$4"
    if [ -n "$data" ]; then
        CODE=$(curl -s -o /tmp/nwdaf_resp -w "%{http_code}" -X "$method" \
               -H "Content-Type: application/json" -d "$data" "$url")
    else
        CODE=$(curl -s -o /tmp/nwdaf_resp -w "%{http_code}" "$url")
    fi
    echo ""
    echo "$SEP"
    echo "TEST: $label"
    echo "  $method $url"
    if [ "$CODE" -ge 200 ] && [ "$CODE" -lt 300 ]; then
        pass "HTTP $CODE"
    else
        fail "HTTP $CODE"
    fi
    echo "  Response:"
    cat /tmp/nwdaf_resp | python3 -m json.tool 2>/dev/null || cat /tmp/nwdaf_resp
    echo ""
}

mongo_count() {
    local collection="$1"
    mongosh --quiet "$MONGO_URI" --eval "db.getCollection('$collection').countDocuments()" 2>/dev/null | tail -n 1
}

# ── 1. Info endpoint ──
check "GET /info" "$BASE/info"

# ── 2. Health check ──
check "GET /health" "$BASE/health"

# ── 3. NF_LOAD analytics ──
check "GET NF_LOAD" "$BASE/nwdaf-analytics/v1/analytics?analyticsId=NF_LOAD"

# ── 4. NETWORK_PERFORMANCE analytics ──
check "GET NETWORK_PERFORMANCE" \
    "$BASE/nwdaf-analytics/v1/analytics?analyticsId=NETWORK_PERFORMANCE"

# ── 5. ABNORMAL_BEHAVIOUR analytics ──
check "GET ABNORMAL_BEHAVIOUR" \
    "$BASE/nwdaf-analytics/v1/analytics?analyticsId=ABNORMAL_BEHAVIOUR"

# ── 6. QoS_SUSTAINABILITY analytics ──
check "GET QoS_SUSTAINABILITY" \
    "$BASE/nwdaf-analytics/v1/analytics?analyticsId=QoS_SUSTAINABILITY"

# ── 7. SERVICE_EXPERIENCE analytics ──
check "GET SERVICE_EXPERIENCE" \
    "$BASE/nwdaf-analytics/v1/analytics?analyticsId=SERVICE_EXPERIENCE"

# ── 8. Create subscriptions ──
ABN_SUB_BODY='{"notifUri":"http://127.0.0.5:7778/npcf-smpolicy/v1/nwdaf-notif","analyticsId":"ABNORMAL_BEHAVIOUR","threshold":0.7}'
check "POST ABNORMAL_BEHAVIOUR subscription" \
    "$BASE/nwdaf-analytics/v1/subscriptions" "POST" "$ABN_SUB_BODY"

ABN_SUB_ID=$(cat /tmp/nwdaf_resp | grep -o '"subscriptionId": *"[^"]*"' | head -1 | cut -d'"' -f4)

SE_SUB_BODY='{"notifUri":"http://127.0.0.5:7778/npcf-smpolicy/v1/nwdaf-notif","analyticsId":"SERVICE_EXPERIENCE","threshold":0.7}'
check "POST SERVICE_EXPERIENCE subscription" \
    "$BASE/nwdaf-analytics/v1/subscriptions" "POST" "$SE_SUB_BODY"

SE_SUB_ID=$(cat /tmp/nwdaf_resp | grep -o '"subscriptionId": *"[^"]*"' | head -1 | cut -d'"' -f4)

# ── 9. List subscriptions ──
check "GET subscriptions" "$BASE/nwdaf-analytics/v1/subscriptions"

# ── 10. Simulate live AMF/SMF callbacks ──
AMF_BODY='{"supi":"imsi-001010000000001","rmState":"REGISTERED"}'
check "POST AMF callback" \
    "$BASE/nwdaf-events/v1/amf-callbacks" "POST" "$AMF_BODY"

SMF_BODY='{"supi":"imsi-001010000000001","pduSessionId":"10","status":"CREATED"}'
check "POST SMF callback" \
    "$BASE/nwdaf-events/v1/smf-callbacks" "POST" "$SMF_BODY"

# ── 11. Verify MongoDB collections received raw data ──
echo ""
echo "$SEP"
echo "TEST: MongoDB collection counts"
echo "  amf_events: $(mongo_count amf_events)"
echo "  smf_events: $(mongo_count smf_events)"
echo "  analytics_notifications: $(mongo_count analytics_notifications)"
echo "  pcf_actions: $(mongo_count pcf_actions)"
echo ""

# ── 12. Delete subscription ──
if [ -n "$ABN_SUB_ID" ]; then
    check "DELETE ABNORMAL_BEHAVIOUR subscription $ABN_SUB_ID" \
        "$BASE/nwdaf-analytics/v1/subscriptions/$ABN_SUB_ID" "DELETE"
else
    echo "  (skipping DELETE — no subscription ID extracted)"
fi

echo ""
echo "╔══════════════════════════════════════════╗"
echo "║         All tests complete               ║"
echo "╚══════════════════════════════════════════╝"
echo ""
