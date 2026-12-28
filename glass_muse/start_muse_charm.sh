#!/system/bin/sh
# Rock-solid Muse Charm launcher for Google Glass Explorer Edition (XRH35)
# Uses MuseAvatar.apk (Android SurfaceView, zero omapfb conflict!) + glass_muse --no-hud (native BLE + ALSA)
# Usage: sh /data/local/tmp/start_muse_charm.sh [timeout_secs]

TIMEOUT="${1:-300}"
CREDS="/data/local/tmp/glass_muse_creds.bin"
BIN="/data/local/tmp/glass_muse"

cleanup() {
    echo "[*] Restoring Android Bluetooth..."
    service call bluetooth_manager 6 >/dev/null 2>&1 || true
    echo "[*] Done."
}
trap cleanup EXIT INT TERM

echo "[*] Disabling Android Bluetooth..."
service call bluetooth_manager 8 >/dev/null 2>&1 || true
sleep 1

echo "[*] Launching MuseAvatar HUD (60 FPS Android SurfaceView)..."
am start -n com.glasshack.muse/.AvatarActivity >/dev/null 2>&1 || true
sleep 1

echo "[*] Starting glass_muse --no-hud (timeout=${TIMEOUT}s, creds=$([ -f "$CREDS" ] && echo ok || echo none))..."
"$BIN" --no-hud --timeout "$TIMEOUT"
