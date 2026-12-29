# GlassMuseGadget: Google Glass Explorer Edition -> Standalone Meta Muse Gadget

**English** | [繁體中文（台灣）](README.zh-TW.md)

Turn an unmodified **Google Glass Explorer Edition (`glass-1`, XE24 / `XRH35`, Android 4.4.4 / API 19, Linux `3.4.94`)** into a **standalone Meta Muse Gadget BLE peripheral** — no kernel flash, no bootloader unlock, no ESP32 bridge, no Wi-Fi required, and no computer required at runtime.

> **Release `v1.0.0`**: Hardware-verified end-to-end on Glass Explorer Edition (`XRH35`):
> - **LC3 (`mg_data_type_audio_lc3 = 19`) @ `32 kbps` real-time voice playback** (`41.6 kbps` sustained BLE 4.0 throughput = `130%` of real-time)
> - **Touchpad One-Press Talk + automatic silence VAD** (`350 ms` bounce filter, `1.3 s` post-speech auto-stop) & **two-finger interrupt**
> - **Native Camera & Wink preserved** (Camera button grabbed only during first-time pairing `set_up == 0`)
> - **`30 s` On-Head / Off-Head auto-sleep & reconnect**
> - **Automatic cloud avatar sync (`MGDS_DATA=1`)** downloading looping MP4 variants (`idle.mp4` / `working.mp4`) directly over BLE
> - **3-layer `TextureView` HUD** (`Muse Gadget`, `app.ixo.GlassMuseGadget`) with native Glass `VOICE_TRIGGER`, boot auto-start, and `mgtp_matched()` BLE command auth

---

## Supported Hardware & Firmware Requirements

| Item | Tested / Required Spec | Notes |
| --- | --- | --- |
| **Device** | **Google Glass Explorer Edition (`glass-1`)** | Not tested on Glass Enterprise Edition 2 (different SoC / BT stack) |
| **Firmware** | **XE24 / `XRH35`** (Android `4.4.4`, API `19`) | Final official Glass Explorer Edition firmware |
| **Kernel** | Linux `3.4.94` (`armv7l`, OMAP4430 + BCM4330 + TWL6040) | Do **not** use `rename()` in NDK 28 builds (`SYS_renameat2` is missing on 3.4); `glass_muse` uses `open/write/fsync/close` |
| **Root Access** | **Required (`uid=0`, `ro.secure=0`, `ro.debuggable=1`)** | `XRH35` ships rooted over `adb` out of the box — no bootloader unlock or custom kernel flash needed |

Why root is required:
- Direct exclusive access to **`/dev/ttyO1`** (Broadcom `BCM4330` BT 4.0 H4 UART @ `921600` baud) to bypass Android 4.4's lack of BLE Peripheral/GATT server support
- Temporary **`EVIOCGRAB`** on **`/dev/input/event5`** only during first-time pairing (`set_up == 0`); automatically released to native Glass Camera once paired
- Direct ALSA mic capture on **`/dev/snd/pcmC0D2c`**
- Optional boot auto-start hook at **`/system/etc/install-recovery.sh`** (remounts `/system` rw once)

> If your Glass is running an older unrooted firmware (pre-XE24), update to **`XRH35` (XE24)** or ensure `adb shell id` reports `uid=0(root)` before following the setup steps below.

---

## Architecture

```
+-----------------------------------------------------------------------+
| Google Glass Explorer Edition (XRH35, OMAP4430 + BCM4330 + TWL6040)   |
|                                                                       |
|  /dev/ttyO1 (BT 4.0 H4 UART @ 921600) <---> glass_muse (root daemon)  |
|    - BTstack GATT Server + SM ("MuseGadget-XXXXXX")                   |
|    - Security gate: mgtp_matched() required on MG Control & Data      |
|    - Dynamic BLE conn params:                                         |
|        * Active audio: 7.5-15 ms interval, latency=0 (auto-maintained)|
|        * Idle:         30-50 ms interval, latency=4 (power saving)    |
|    - xplat/mg_link_setup      (P-256 ECDH, HKDF, AES-256-GCM, Proof) |
|    - xplat/mg_device_session  (0x89, MGDS_DATA=1 cloud avatar sync)  |
|    - xplat/lc3fx              (preferred: 16 kHz 10 ms 40B @ 32 kbps) |
|    - xplat/libsbc             (fallback playback + mic TX bitpool=14) |
|    - xplat/tinyh264           (0x84 H.264 baseline video decoder)     |
|    - xplat/libvpx_vp8         (0x84 VP8 video decoder)                |
|    - Reliable ordered ctrl_q FIFO + 200 ms throttled buffer_update    |
|    - /dev/input/event5        (grabbed ONLY if set_up=0 for pairing;  |
|                                free for native Camera once paired)    |
|    - /dev/snd/pcmC0D2c        (16 kHz mono MEMS mic -> SBC 36B)       |
|                                                                       |
|      <-- UDP 127.0.0.1:49996 (TAP / STOP_PLAY / ON_HEAD / OFF_HEAD)   |
|      |-- UDP 127.0.0.1:49999 (state|batt|sub / RELOAD) ------------+  |
|      |-- UDP 127.0.0.1:49998 (40 ms batched 16 kHz PCM) -----------+  |
|      |-- UDP 127.0.0.1:49997 (RGB565 frames from h264/vp8) --------+  |
|                                                                    v  |
|  MuseAvatar.apk (app.ixo.GlassMuseGadget/.AvatarActivity, hw-accel)   |
|    - App Name & Glass VOICE_TRIGGER: "Muse Gadget"                    |
|    - 3-layer FrameLayout:                                             |
|        1. Back:   WaveView (symmetric left/right translucent auras)   |
|        2. Middle: TextureView (30 FPS looping idle/working MP4)       |
|        3. Top:    Transparent AvatarView (1.5x state label, batt %,   |
|                   volume bar, lip-sync & accelerometer parallax)      |
|    - 48 kHz zero-GC AudioTrack (1.2 s pre-buffer, 192 KB buffer,      |
|      4.0x soft-knee limiter, API 19 pause()+flush() reset)            |
|    - ON_HEAD_STATE_CHANGED receiver (30 s off-head grace -> sleep)    |
|    - Avatar loader priority:                                          |
|        0. Live H.264/VP8 video stream (UDP 49997)                     |
|        1. Synced MP4 variants (/sdcard/muse_idle.mp4, working.mp4)    |
|        2. MSPIX01 / MSPIX02 pack (/sdcard/muse_avatar.bin)            |
|        3. Custom PNG/JPG (/sdcard/muse_avatar.png|.jpg)               |
|        4. Built-in animated blinking/smiling face                     |
+-----------------------------------------------------------------------+
```

---

## Official `muse-gadget-sdk/xplat/` Library Matrix

| Library | Status | Role in GlassMuseGadget |
| --- | --- | --- |
| `xplat/mg_link_setup` | Hardware Verified | P-256 ECDH, HKDF-SHA256, AES-256-GCM, `provision_v2`, `mg_token_proof (34)` |
| `xplat/lc3fx` | Hardware Verified | Fixed-point LC3 (`mg_data_type_audio_lc3 = 19`, `16 kHz / 10 ms / 40 B @ 32 kbps`) — **real-time & stutter-free over BLE 4.0** |
| `xplat/libsbc` | Hardware Verified | Mic TX encoding (`bitpool=14`, `36 B/frame`, packed `468 B`) + playback fallback |
| `xplat/mg_device_session` | Hardware Verified (`MGDS_DATA=1`) | `mg_command_session (0x89)` sealed credentials + automatic cloud avatar MP4 sync over BLE |
| `xplat/tinyh264` | Integrated (Built) | `mg_command_stream_video (0x84)` H.264 constrained baseline decoder -> UDP `49997` |
| `xplat/libvpx_vp8` | Integrated (Built) | `mg_command_stream_video (0x84)` VP8 decoder -> UDP `49997` |
| `xplat/ble_commands` | Skipped (N/A) | Not needed (custom BTstack GATT server handles commands directly) |
| `xplat/mg_rng` | Skipped (N/A) | Not needed (Linux `/dev/urandom` used directly) |

---

## Controls, Gestures & Power Management

All voice & playback interaction lives on the **right temple touchpad** (local loopback `UDP 127.0.0.1:49996`), leaving the **Camera button free for native Glass photography & video**:

| Input | Action |
| --- | --- |
| **Single-finger Tap** (touchpad) | **One-Press Talk** (starts listening, auto-sends after `1.3 s` silence); tap again while listening to stop & send early. Also confirms pairing when `set_up == 0`. |
| **Swipe Forward / Backward** (touchpad) | Adjust volume `+` / `-` with on-screen HUD bar |
| **Two-finger Tap** (touchpad) | Interrupt Muse speaking (immediately stops & flushes playback) |
| **Long-press** (touchpad) | Reserved |
| **Swipe Down** (touchpad) | Exit / close HUD back to Glass home screen |
| **Relaunch from Glass Home** | Tap touchpad on clock -> **`Muse Gadget`** (or say **`OK, Glass, Muse Gadget`**) |
| **Camera Button** (top right) | **Native Glass Camera** (short press = take photo, long press = record video). Only temporarily grabbed during first-time pairing (`set_up == 0`), and automatically released once paired. |
| **Wink** (default Glass gesture) | Unchanged — still triggers native Glass Camera photo capture |
| **Power Button** (inner temple) | Kept for native Glass sleep/wake and reboot |
| **On-Head / Off-Head Sensor** | Put on Glass -> wakes screen & resumes BLE advertising for auto-reconnect. Take off Glass for **`30 s`** -> stops audio, disconnects BLE, pauses advertising, and releases `WakeLock` to save battery. |

> **Security**: `glass_muse` enforces **`mgtp_matched(&g_proof)`** before executing any BLE mic, playback, video, settings, or data command (only `status (10)`, `token_proof (34)`, and `session (0x89)` handshake are allowed pre-auth).

---

## Feature Parity (+ Glass Superpowers)

| Feature | Glass Implementation | Status |
| --- | --- | --- |
| Standalone BLE pairing w/ Official Muse App | `MuseGadget-XXXXXX` (`XRH35`), `mg_link_setup` + `mg_token_proof` | Hardware Verified |
| Clear real-time AI voice playback | `xplat/lc3fx` (`32 kbps`) + `48 kHz` zero-GC `AudioTrack` (`41.6 kbps` link) | Hardware Verified |
| One-Press Talk + automatic silence VAD | Single touchpad tap -> auto-stop after `1.3 s` silence (`5 s` no-speech / `12 s` max) | Hardware Verified |
| Two-finger interrupt (barge-in) | Two-finger touchpad tap -> stops playback & sends `stream_end` | Hardware Verified |
| Native Camera photo/video & Wink preserved | Camera button released when `set_up == 1` (grabbed only for pairing) | Hardware Verified |
| On-Head / Off-Head auto-sleep | `30 s` off-head grace timer -> BLE disconnect + `WakeLock` release | Built & Deployed |
| Automatic cloud avatar sync over BLE | `MGDS_DATA=1` `GET /api/gadget/identity` -> `muse_idle.mp4` & `muse_working.mp4` | Hardware Verified |
| Animated avatar HUD | `TextureView` 30 FPS looping MP4 + side-edge translucent waves | Hardware Verified |
| Native Glass relaunch menu | `VOICE_TRIGGER` (`Muse Gadget`) in `ok glass` menu | Verified Installed |
| Volume control | Right temple touchpad swipe forward/back + HUD bar | Hardware Verified |
| Move/tilt physics reaction | `Sensor.TYPE_ACCELEROMETER` smooth spring parallax & tilt | Hardware Verified |
| Always-on wake word (VOX) | Intentionally skipped to protect Glass's `~570 mAh` battery | Skipped by Design |
| Fingerprint sensor | N/A (hardware not present on Glass) | Not Applicable |

---

## Key Lessons Learned (BLE 4.0 + Android 4.4 / API 19)

1. **`mg_data_type_audio_lc3` is `19` (`0x13`), NOT `2` (`ADPCM`)**: Advertising `2` in `stream_audio report_capabilities` caused the Muse App to silently fall back to `60 kbps` SBC (`7500 B/s`), starving Glass's BLE 4.0 BCM4330 link (`~39–42 kbps` real-world). Switching to `19` unlocked native **`32 kbps` LC3 (`4000 B/s`)** — delivering `130%` of real-time (`41.6 kbps` measured).
2. **Android forces BLE links into power-saving `latency=5` (`180 ms` effective wake)**: Even after accepting `15 ms, latency=0` on connect, Android silently pushed `interval=30ms, latency=5`. Dynamically requesting `7.5–15 ms, latency=0` on `mic_start` and `playback_start` (and re-requesting inside `HCI_SUBEVENT_LE_CONNECTION_UPDATE_COMPLETE` while streaming) fixes it, then relaxing to `30–50 ms, latency=4` when idle saves battery.
3. **Match official `200 ms` `buffer_update` cadence**: Sending `buffer_update` notifications on every `480 B` write flooded the half-duplex BLE 4.0 radio and disrupted downlink audio. Throttling to `200 ms` with a `64 KB` advertised window kept throughput smooth.
4. **Protocol quirks from `muse-gadget-sdk`**:
   - `mg_command_sub_feature` is **`0xFE`**, not `0x00`.
   - `mg_link_setup` derives `node_id` as **`"gadget-%02x%02x%02x"`** (HKDF breaks if changed to `"glass-..."`).
   - `MG_SESSION_MIN_MESSAGE` is **`4096`** (`2048` is rejected).
   - `stream_audio sub=2` is a TLV list (`param 1 = codec`, `2 = sample_rate`, `3 = bitrate`, `4 = channels`, `5 = frame_size`).
5. **Android 4.4 / API 19 & Linux `3.4.94` quirks**:
   - `VideoView` uses a `SurfaceView` punched behind normal Views; use **`TextureView`** with `android:hardwareAccelerated="true"` for true View-layer stacking.
   - `AudioTrack` reuse must call `pause(); flush();` (not `stop(); flush();`) on OMAP4 API 19.
   - Pre-allocate `DatagramPacket` and `outBuf` (zero-GC loop) and batch decoded PCM to `40 ms` chunks (`640` samples) to avoid Dalvik GC pauses.
   - Always close blocking UDP sockets in `onPause()` with `setSoTimeout` so threads don't leak or hold ports when returning from the Camera app.
   - NDK 28 `rename()` invokes `SYS_renameat2` (`ENOSYS` on Linux `3.4.94`); always use `open/write/fsync/close`.
   - Always use the **same clock source** (`CLOCK_MONOTONIC`) for elapsed/VAD timing to prevent `uint32_t` wraparound.

---

## Prerequisites & Cloning Dependencies

```bash
git clone --depth 1 https://github.com/bluekitchen/btstack.git
git clone --depth 1 https://github.com/facebookincubator/muse-gadget-sdk.git
```

Required host tools:
- Android NDK `28.2.13676358` (`armv7a-linux-androideabi21-clang`)
- Android SDK `build-tools/36.0.0` (or `35.0.0`), `platforms/android-34+`, `platform-tools/adb`
- JDK (`javac`, `keytool`)

---

## Build

### 1. Native BLE + Audio + Video Daemon (`glass_muse`)
```bash
make -C glass_muse -j4
# Output: glass_muse/glass_muse (~2.6 MB static ARMv7)
```

### 2. Android Companion HUD (`MuseAvatar.apk`, package `app.ixo.GlassMuseGadget`)
```bash
cd MuseAvatar
SDK="$HOME/Library/Android/sdk"
BT=$(ls -d "$SDK/build-tools/"* | sort -V | tail -n 1)
PLAT=$(ls -d "$SDK/platforms/"* | sort -V | tail -n 1)/android.jar
rm -rf build/classes build/dex build/unsigned.apk build/aligned.apk build/gen
mkdir -p build/classes build/dex build/gen
"$BT/aapt" package -f -m -J build/gen -M AndroidManifest.xml -S res -I "$PLAT" -F build/unsigned.apk
javac -source 8 -target 8 -bootclasspath "$PLAT" -d build/classes src/app/ixo/GlassMuseGadget/*.java build/gen/app/ixo/GlassMuseGadget/R.java
"$BT/d8" --lib "$PLAT" --min-api 19 --output build/dex $(find build/classes -name '*.class')
cd build/dex && "$BT/aapt" add ../unsigned.apk classes.dex && cd ../..
"$BT/zipalign" -f 4 build/unsigned.apk build/aligned.apk
"$BT/apksigner" sign --ks debug.keystore --ks-pass pass:android --key-pass pass:android --out MuseAvatar.apk build/aligned.apk
```

---

## Deploy, First-Time Pairing & Run on Glass

### 1. Apply for Your Own SDK Token
Each user **must** generate their own personal SDK token (`mgst_...`):
1. Sign in at **https://gadgets.muse.ai/settings/sdk-tokens** and create an SDK token.
2. Keep it private — it is tied to your account. **Never commit it to Git or share it.**

### 2. Push Binaries & Install HUD
```bash
ADB="$HOME/Library/Android/sdk/platform-tools/adb"
"$ADB" push glass_muse/glass_muse /data/local/tmp/glass_muse
"$ADB" push glass_muse/start_muse_charm.sh /data/local/tmp/start_muse_charm.sh
"$ADB" push glass_muse/install_autostart.sh /data/local/tmp/install_autostart.sh
"$ADB" shell chmod 755 /data/local/tmp/glass_muse /data/local/tmp/start_muse_charm.sh /data/local/tmp/install_autostart.sh
"$ADB" install -r MuseAvatar/MuseAvatar.apk
```

### 3. First-Time Pairing (Run Once with `--sdk-token`)
When `/data/local/tmp/glass_muse_creds.bin` does not exist yet (`set_up=0`):
```bash
# Disable Android Bluetooth and launch HUD
"$ADB" shell "service call bluetooth_manager 8"
"$ADB" shell "am start -n app.ixo.GlassMuseGadget/.AvatarActivity"

# Run glass_muse with YOUR personal SDK token
"$ADB" shell "/data/local/tmp/glass_muse --no-hud --sdk-token YOUR_MGST_TOKEN_HERE"
```
1. Open the **official Meta Muse App** on your phone and add gadget **`MuseGadget-XXXXXX`** (last 3 bytes of your Glass BT MAC).
2. When Glass shows **`PRESS CAMERA KEY`** (`MGLS_EV_CONFIRM_ARMED`), press the **Glass Camera button** (or single-tap the touchpad) once to confirm physical ownership.
3. Once paired, credentials and `proof_k` are saved to `/data/local/tmp/glass_muse_creds.bin` (`0600`), and the Camera button is immediately released back to native photo/video. You will **not** need `--sdk-token` again on future boots. Press `Ctrl+C` to stop the initial pairing run.

### 4. Enable Auto-Start on Boot (Standalone Mode)
```bash
"$ADB" shell "sh /data/local/tmp/install_autostart.sh"

# Start immediately detached (no USB/terminal required)
"$ADB" shell "nohup /data/local/tmp/glass_muse --no-hud --timeout 0 > /data/local/tmp/glass_muse.log 2>&1 </dev/null &"
```

Useful maintenance commands:
```bash
# Check live logs
"$ADB" shell "tail -n 40 /data/local/tmp/glass_muse.log"

# Re-pair from scratch (clears saved credentials)
"$ADB" shell "rm -f /data/local/tmp/glass_muse_creds.bin"

# Remove boot auto-start hook cleanly
"$ADB" shell "sh /data/local/tmp/install_autostart.sh --remove"
```

> **Security note**: `/data/local/tmp/glass_muse_creds.bin` stores your paired session tokens and `proof_k` directly on device (`0600`). It is excluded from Git — never commit or share raw `mgst_...` SDK tokens.
