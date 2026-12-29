#!/system/bin/sh
# Installs (or removes) automatic boot launch for GlassMuseGadget on Google Glass (XRH35)
# Uses Android init.rc's standard `service flash_recovery /system/etc/install-recovery.sh` (oneshot, root).
# Usage:
#   sh /data/local/tmp/install_autostart.sh           # install auto-start on boot
#   sh /data/local/tmp/install_autostart.sh --remove  # remove auto-start cleanly

HOOK="/system/etc/install-recovery.sh"

mount -o remount,rw /system

if [ "$1" = "--remove" ]; then
    rm -f "$HOOK"
    mount -o remount,ro /system
    echo "[+] Removed auto-start hook ($HOOK)."
    exit 0
fi

cat > "$HOOK" <<'EOF'
#!/system/bin/sh
# GlassMuseGadget auto-start on boot
(
    sleep 18
    # Wait until sys.boot_completed=1 (up to 60s)
    i=0
    while [ "$i" -lt 30 ]; do
        bc=$(getprop sys.boot_completed)
        [ "$bc" = "1" ] && break
        sleep 2
        i=$((i + 1))
    done
    sleep 3
    if [ -x /data/local/tmp/glass_muse ]; then
        service call bluetooth_manager 8 >/dev/null 2>&1 || true
        sleep 1
        am start -n app.ixo.GlassMuseGadget/.AvatarActivity >/dev/null 2>&1 || true
        sleep 1
        /system/xbin/setsid /system/xbin/nohup /data/local/tmp/glass_muse --no-hud --timeout 0 > /data/local/tmp/glass_muse.log 2>&1 </dev/null &
    fi
) &
EOF

chmod 755 "$HOOK"
chown root:root "$HOOK"
mount -o remount,ro /system
echo "[+] Installed GlassMuseGadget auto-start hook at $HOOK"
