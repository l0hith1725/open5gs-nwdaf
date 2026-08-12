#!/bin/bash
# deploy.sh — stop old NWDAF, install new binary, restart clean
# Run with: sudo bash scripts/deploy.sh

set -e

PROJ="/home/vasanth/l0hith/aug/open5gs-nwdaf"
BINARY="$PROJ/build/open5gs-nwdafd"
INSTALL_BIN="/usr/local/bin/open5gs-nwdafd"
CONF_DIR="/etc/open5gs-nwdaf"
SERVICE_SRC="$PROJ/systemd/open5gs-nwdaf.service"
SERVICE_DST="/etc/systemd/system/open5gs-nwdaf.service"
ALIAS_SCRIPT_SRC="$PROJ/scripts/alias_loopback.sh"
ALIAS_SCRIPT_DST="/usr/local/bin/alias_loopback.sh"

echo "=== [1/6] Stopping any running NWDAF daemons ==="
# Stop our custom service
systemctl stop open5gs-nwdaf.service 2>/dev/null || true
# Stop the system Open5GS NWDAF (if it is using the same binary)
systemctl stop open5gs-nwdafd.service 2>/dev/null || true
# Kill any process holding the binary open (covers all instances)
fuser -k "$INSTALL_BIN" 2>/dev/null || true
# Hard-kill any remaining open5gs-nwdafd processes
pkill -9 -f "open5gs-nwdafd" 2>/dev/null || true
sleep 2
echo "Binary released: $(fuser $INSTALL_BIN 2>/dev/null || echo 'none')"

echo "=== [2/6] Installing new binary ==="
# Copy to a temp name then rename — avoids ETXTBSY on busy executables
cp "$BINARY" "${INSTALL_BIN}.new"
chmod +x "${INSTALL_BIN}.new"
mv -f "${INSTALL_BIN}.new" "$INSTALL_BIN"
echo "Installed $INSTALL_BIN"

echo "=== [3/6] Installing config and scripts ==="
mkdir -p "$CONF_DIR"
cp "$PROJ/config/nwdaf.conf" "$CONF_DIR/nwdaf.conf"
echo "Config at $CONF_DIR/nwdaf.conf"
cp "$ALIAS_SCRIPT_SRC" "$ALIAS_SCRIPT_DST"
chmod +x "$ALIAS_SCRIPT_DST"
echo "Alias script at $ALIAS_SCRIPT_DST"

echo "=== [4/6] Installing systemd unit ==="
cp "$SERVICE_SRC" "$SERVICE_DST"
systemctl daemon-reload
echo "Service file installed"

echo "=== [5/6] Adding loopback alias 127.0.0.30 ==="
if ! ip addr show lo | grep -q "127.0.0.30/8"; then
  ip addr add 127.0.0.30/8 dev lo 2>/dev/null || true
  echo "Alias 127.0.0.30 added"
else
  echo "Alias 127.0.0.30 already present"
fi

echo "=== [6/6] Enabling and starting open5gs-nwdaf.service ==="
systemctl enable open5gs-nwdaf.service
systemctl start open5gs-nwdaf.service
sleep 3

echo ""
echo "=== Daemon status ==="
systemctl status open5gs-nwdaf.service --no-pager -l

echo ""
echo "=== Restarting system Open5GS NWDAF (open5gs-nwdafd) ==="
systemctl start open5gs-nwdafd.service 2>/dev/null || true

echo ""
echo "=== Last 20 log lines ==="
journalctl -u open5gs-nwdaf.service --no-pager -n 20

echo ""
echo "=== Running NWDAF processes ==="
ps aux | grep open5gs-nwdaf | grep -v grep
