# GlassHack Handoff

Last updated: `2026-12-28`

## 1. Current State Summary

All requested **official `muse-gadget-sdk/xplat/` upgrades** and **Muse Charm features** have been implemented and compiled cleanly:

- **`glass_muse/glass_muse`** (`2.5 MB`, static ARMv7) compiled with **zero errors**:
  - `xplat/mg_link_setup` (already verified w/ Meta Muse App)
  - `xplat/libsbc` (already verified clear female Muse voice)
  - `xplat/mg_device_session` (`mg_command_session 0x89`, `MGDS_DATA=0`, `MGDS_CAPS` sub-feature advertised, full `mgds_port_t` wired to `glass_muse_creds.bin` + `mgtp_take_nonces()`)
  - `xplat/lc3fx` (12 fixed-point `.c` files, 16 kHz / 10 ms / 40 B frame, advertised alongside SBC in `stream_audio` caps)
  - `xplat/tinyh264` (H.264 baseline decoder in `glass_video.c`, `mg_command_stream_video 0x84`)
  - `xplat/libvpx_vp8` (VP8 decoder in `glass_video.c`, `mg_command_stream_video 0x84`)
  - `ATT_EVENT_CAN_SEND_NOW` flow control added to `flush_sbc_pack()`
  - Double-press Camera button detection (`< 400 ms`) emits HUD state `8` (`VISUAL AI SNAP`) + gesture `{11, 2}`
- **`MuseAvatar/MuseAvatar.apk`** (`20 KB`, API 19, v1 signed) compiled with **zero errors**:
  - `PixelAvatarPack.java`: full `MSPIX01`/`MSPIX02` parser covering all 10 actions (`idle`, `listening`, `thinking`, `working`, `speaking`, `happy`, `tap`, `boot`, `error`, `off`) with spec fallback rules
  - `AvatarActivity.java`:
    - `Sensor.TYPE_ACCELEROMETER` spring physics (tilt/nod/move parallax)
    - Temple touchpad tap -> `850 ms` happy bounce / `ACTION_TAP` reaction
    - Temple touchpad swipe forward/back -> volume +/- with HUD bar
    - Double-press Camera button -> glowing camera viewfinder state (`STATE_CAMERA = 8`)
    - UDP `49997` live RGB565 video receiver for `tinyh264` / `libvpx_vp8` streams
    - Automatic 3 s mtime hot-reload (and UDP `"RELOAD"`) for `/sdcard/muse_avatar.bin` or `.png`/`.jpg`
    - 48 kHz native `AudioTrack` (3x linear upsample, 280 ms jitter buffer, clean 1.5x integer boost, real-time RMS lip-sync)

## 2. Deployed & Verified Running on Glass (Boot Auto-Start Enabled)

- **`glass_muse`** (`2.5 MB`, PID `6494`, PPID `1`) and **`MuseAvatar.apk`** (`20 KB`, includes `BootReceiver`) are **deployed and running standalone on Glass** (no `task running` needed here).
- **Boot Auto-Start**: Installed reversible `/system/etc/install-recovery.sh` hook via `glass_muse/install_autostart.sh` (remove with `sh /data/local/tmp/install_autostart.sh --remove`).
- **Live Startup Verified**:
  - `mgls_init OK`
  - `libsbc 16kHz bitpool=14/36B + lc3fx 16kHz 10ms/40B enc=1 dec=1`
  - `tinyh264=1, libvpx_vp8=1, UDP :49997`
  - `BTstack WORKING! ADV name: MuseGadget-2676BA (set_up=1)`
  - Log file on device: `/data/local/tmp/glass_muse.log`

## 3. On-Device Hardware & Verified Details

- Device: `Glass 1` (`glass-1`, `omap4430`, serial `015DB76E0501F016`), Build `XRH35` (Android `4.4.4`, API `19`), Linux `3.4.94`
- Root: Already `uid=0(root)` out of the box (`ro.secure=0`, `ro.debuggable=1`)
- BT/BLE chip: Broadcom `BCM4330` on `/dev/ttyO1`, advertised as **`MuseGadget-2676BA`**
- Audio capture: `/dev/snd/pcmC0D2c` (`16000 Hz`, 1 ch, verified real human speech)
- Audio playback: Android `48000 Hz` `AudioTrack` via UDP `127.0.0.1:49998`
- Camera button: `/dev/input/event5` (`EV_KEY code=212`, grabbed exclusively via `EVIOCGRAB`)
- Credentials file on Glass: `/data/local/tmp/glass_muse_creds.bin` (`905 bytes`, valid paired tokens + `proof_k` — do NOT commit or share raw `mgst_...` token)

## 4. Test Checklist for Next Session

- [ ] Deploy updated `glass_muse` and `MuseAvatar.apk` over USB
- [ ] Verify clean boot log shows: `libsbc`, `lc3fx`, `tinyh264=1`, `libvpx_vp8=1`, `mg_device_session` caps `0x07`
- [ ] Verify **Muse App reconnect** passes `token_proof (34)` and handles `mg_command_session (0x89)` cleanly
- [ ] Verify **Test speaker** audio quality (SBC default; check if Muse App negotiates LC3)
- [ ] Verify **Push-to-Talk** (hold Camera button -> speak -> release -> check `ok=N err=0` and Muse App transcript + reply)
- [ ] Verify **Double-press Camera button** triggers `VISUAL AI SNAP` viewfinder ring
- [ ] Verify **Touchpad tap** triggers 850 ms happy bounce & **swipe** adjusts volume
- [ ] Verify **Accelerometer physics** tilts/shifts avatar smoothly when nodding/tilting head
- [ ] Push a custom `MSPIX01`/`MSPIX02` pack or `.png` to `/sdcard/` and verify live hot-reload

## 5. Known Quirks & Hardware Guardrails

- **Linux 3.4.94 `rename()` bug with NDK 28**: Bionic calls `SYS_renameat2` (`ENOSYS` on 3.4). Always use `open/write/fsync/close` (already done in `cb_commit()`).
- **Never touch `/dev/graphics/fb0` or `display0/enabled` while `SurfaceFlinger` runs**: Causes immediate OMAP4 reboot. Always run `glass_muse --no-hud` with `MuseAvatar.apk`.
- **Android 4.4 `SurfaceView` vs `View`**: Use standard `View` (already used in `AvatarActivity.java`).
- **UART baud rate**: Currently `115200` (`baudrate_main = 0`) + `bitpool = 14`, which gave zero-loss `ok=72 err=0`. With `ATT_EVENT_CAN_SEND_NOW` now wired, `921600` baud can optionally be re-tested for higher bitrate video/LC3.
- **Next optional enhancement**: If you want live VM session data relay (full Noise session avatar sync directly over BLE without USB), flip `-DMGDS_DATA=0` -> `-DMGDS_DATA=1` in `glass_muse/Makefile` and wire `mgds_data_attach()`.
