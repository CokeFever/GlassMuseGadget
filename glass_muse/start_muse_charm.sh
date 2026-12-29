#!/system/bin/sh
# Rock-solid Muse Charm launcher for Google Glass Explorer Edition (XRH35)
# Uses MuseAvatar.apk (Android standard View, zero omapfb conflict!) + glass_muse --no-hud
# Usage:
#   sh /data/local/tmp/start_muse_charm.sh [timeout_secs]
#   (default timeout_secs=0 means run continuously without exiting)

TIMEOUT="${1:-0}"
CREDS="/data/local/tmp/glass_muse_creds.bin"
BIN="/data/local/tmp/glass_muse"
LOG="/data/local/tmp/glass_muse.log"

cleanup() {
    echo "[*] Restoring Android Bluetooth..."
    service call bluetooth_manager 6 >/dev/null 2>&1 || true
    echo "[*] Done."
}
trap cleanup EXIT INT TERM

# Stop any prior instance cleanly (avoid matching current shell)
killall glass_muse >/dev/null 2>&1 || true
sleep 1

echo "[*] Disabling Android Bluetooth..."
service call bluetooth_manager 8 >/dev/null 2>&1 || true
sleep 1

echo "[*] Launching MuseAvatar HUD..."
am start -n app.ixo.GlassMuseGadget/.AvatarActivity >/dev/null 2>&1 || true
sleep 1

echo "[*] Starting glass_muse --no-hud (timeout=${TIMEOUT}s, creds=$([ -f "$CREDS" ] && echo ok || echo none))..."
"$BIN" --no-hud --timeout "$TIMEOUT"
