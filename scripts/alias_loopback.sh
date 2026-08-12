#!/bin/bash
# alias_loopback.sh – add extra loopback alias used by NWDAF
# Called from the systemd unit via ExecStartPre

IP="127.0.0.30/8"
# Ensure the alias does not already exist (redirect stdout/stderr to journal)
if ! ip addr show lo 2>/dev/null | grep -q "$IP"; then
  ip addr add $IP dev lo 2>/dev/null || true
fi
