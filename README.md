# GlassHack: Google Glass Explorer Edition -> Standalone Meta Muse Charm

Turn an unmodified **Google Glass Explorer Edition (`glass-1`, XE24 / `XRH35`, Android 4.4.4 / API 19, Linux `3.4.94`)** into a **standalone Meta Muse Charm-equivalent BLE gadget** — no kernel flash, no bootloader unlock, no ESP32 bridge, and no MacBook required at runtime.

> **Status**: Both the native BLE daemon (`glass_muse`, static ARMv7 `2.5 MB`) and the Android HUD companion (`MuseAvatar.apk`, `20 KB`) compile cleanly with **all applicable official `muse-gadget-sdk/xplat/` libraries integrated**. Ready for one-shot USB deploy and end-to-end hardware test.

---

## Supported Hardware & Firmware Requirements

| Item | Tested / Required Spec | Notes |
| --- | --- | --- |
| **Device** | **Google Glass Explorer Edition (`glass-1`)** | Not tested on Glass Enterprise Edition 2 (different SoC / BT stack) |
| **Firmware** | **XE24 / `XRH35`** (Android `4.4.4`, API `19`) | Final official Glass Explorer Edition firmware |
| **Kernel** | Linux `3.4.94` (`armv7l`, OMAP4430 + BCM4330 + TWL6040) | Do **not** use `rename()` in NDK 28 builds (`SYS_renameat2` is missing on 3.4); `glass_muse` uses `open/write/fsync/close` |
| **Root Access** | **Required (`uid=0`, `ro.secure=0`, `ro.debuggable=1`)** | `XRH35` ships rooted over `adb` out of the box — no bootloader unlock or custom kernel flash needed |

Why root is required:
- Direct exclusive access to **`/dev/ttyO1`** (Broadcom `BCM4330` BT 4.0 H4 UART) to bypass Android 4.4's lack of BLE Peripheral/GATT server support
- Kernel-level **`EVIOCGRAB`** on **`/dev/input/event5`** so the native camera app does not hijack Push-to-Talk long-press
- Direct ALSA mic capture on **`/dev/snd/pcmC0D2c`**
- Optional boot auto-start hook at **`/system/etc/install-recovery.sh`** (remounts `/system` rw once)

> If your Glass is running an older unrooted firmware (pre-XE24), update to **`XRH35` (XE24)** or ensure `adb shell id` reports `uid=0(root)` before following the setup steps below.

---

## Architecture

```
+-----------------------------------------------------------------------+
| Google Glass Explorer Edition (XRH35, OMAP4430 + BCM4330 + TWL6040)   |
|                                                                       |
|  /dev/ttyO1 (BT 4.0 H4 UART) <---> glass_muse (root native daemon)    |
|    - BTstack GATT Server + SM ("MuseGadget-2676BA")                   |
|    - xplat/mg_link_setup      (P-256 ECDH, HKDF, AES-256-GCM, Proof) |
|    - xplat/mg_device_session  (0x89 sealed credentials refresh/clear) |
|    - xplat/libsbc             (default 16 kHz mono SBC enc/dec)       |
|    - xplat/lc3fx              (fixed-point 16 kHz 10 ms LC3 enc/dec)  |
|    - xplat/tinyh264           (0x84 H.264 baseline video decoder)     |
|    - xplat/libvpx_vp8         (0x84 VP8 video decoder)                |
|    - /dev/input/event5        (EVIOCGRAB Camera btn: Hold=PTT,        |
|                                Double-Press=Visual AI Snap)           |
|    - /dev/snd/pcmC0D2c        (16 kHz mono MEMS mic -> SBC/LC3)       |
|                                                                       |
|      |-- UDP 127.0.0.1:49999 (state|batt|sub / RELOAD) ------------+  |
|      |-- UDP 127.0.0.1:49998 (16 kHz PCM from libsbc/lc3fx) -------+  |
|      |-- UDP 127.0.0.1:49997 (RGB565 frames from h264/vp8) --------+  |
|                                                                    v  |
|  MuseAvatar.apk (com.glasshack.muse/.AvatarActivity, std View)        |
|    - 48 kHz native AudioTrack (3x upsample, 280 ms jitter buffer,     |
|      real-time RMS lip-sync, zero omapfb conflict)                    |
|    - Accelerometer spring physics (tilt/nod/move parallax)            |
|    - Temple touchpad: swipe fwd/back = volume +/-, tap = happy react  |
|    - Avatar loader priority:                                          |
|        0. Live H.264/VP8 video stream (UDP 49997)                     |
|        1. MSPIX01 / MSPIX02 pack (/sdcard/muse_avatar.bin)            |
|        2. Custom PNG/JPG (/sdcard/muse_avatar.png|.jpg)               |
|        3. Built-in animated blinking/smiling Muse Charm face          |
+-----------------------------------------------------------------------+
```

---

## Official `muse-gadget-sdk/xplat/` Library Matrix

| Library | Status | Role in GlassHack |
| --- | --- | --- |
| `xplat/mg_link_setup` | Integrated & Hardware Verified | P-256 ECDH, HKDF-SHA256, AES-256-GCM, `provision_v2`, `mg_token_proof (34)` |
| `xplat/libsbc` | Integrated & Hardware Verified | Clear female Muse voice playback & 16 kHz mono mic encoding (`bitpool=14`, `36 B/frame`) |
| `xplat/mg_device_session` | Integrated (Built) | `mg_command_session (0x89)` sealed credential refresh, `credentials_saved`, sealed forget/clear |
| `xplat/lc3fx` | Integrated (Built) | Fixed-point LC3 codec (`16 kHz`, `10 ms`, `40 B/frame @ 32 kbps`), advertised alongside SBC |
| `xplat/tinyh264` | Integrated (Built) | `mg_command_stream_video (0x84)` H.264 constrained baseline decoder -> UDP `49997` |
| `xplat/libvpx_vp8` | Integrated (Built) | `mg_command_stream_video (0x84)` VP8 decoder -> UDP `49997` |
| `xplat/ble_commands` | Skipped (N/A) | Not needed (custom BTstack GATT server handles commands directly) |
| `xplat/mg_rng` | Skipped (N/A) | Not needed (Linux `/dev/urandom` used directly) |

---

## Muse Charm Feature Parity (+ Glass Superpowers)

| Muse Charm Feature | Glass Implementation | Status |
| --- | --- | --- |
| Standalone BLE pairing w/ Official Muse App | `MuseGadget-2676BA` (`XRH35`), `mg_link_setup` + `mg_token_proof` | Hardware Verified |
| Clear AI voice playback | `xplat/libsbc` + `48 kHz` Android `AudioTrack` (bone conduction) | Hardware Verified |
| Push-to-Talk voice input | Hold Camera button (`EVIOCGRAB` on `/dev/input/event5`) | Verified TX (`ok=72 err=0`), ready to retest w/ `libsbc` |
| Double-press Camera button (Visual AI Snap) | `< 400 ms` double-press -> viewfinder ring + gesture `{11, 2}` | Implemented & Built |
| Volume control | Right temple touchpad swipe forward/back + HUD bar | Hardware Verified |
| Tap reaction ("AI Tamagotchi") | Touchpad tap -> 850 ms happy bounce & `ACTION_TAP` (`MSPIX02`) | Implemented & Built |
| Move/tilt physics reaction | `Sensor.TYPE_ACCELEROMETER` smooth spring parallax & tilt | Implemented & Built |
| Standard Muse avatar & animations | Breathing glow, bob, blink, listening wave, thinking dots, lip-sync | Hardware Verified (built-in) |
| Custom Pixel Avatar (`MSPIX01`/`MSPIX02`) | `PixelAvatarPack.java` (all 10 actions + fallbacks) + auto hot-reload | Implemented & Built |
| Live video/avatar stream from phone | `glass_video.c` (`tinyh264` + `libvpx_vp8`) -> UDP `49997` | Implemented & Built |
| Sealed session credential refresh | `xplat/mg_device_session` (`0x89`) + `ATT_EVENT_CAN_SEND_NOW` flow ctrl | Implemented & Built |
| Fingerprint sensor | N/A (hardware not present on Glass) | Not Applicable |

---

## Prerequisites & Cloning Dependencies

```bash
git clone --depth 1 https://github.com/bluekitchen/btstack.git
git clone --depth 1 https://github.com/facebookincubator/muse-gadget-sdk.git
```

Required host tools:
- Android NDK `28.2.13676358` (`armv7a-linux-androideabi21-clang`)
- Android SDK `build-tools/35.0.0`, `platforms/android-34/android.jar`, `platform-tools/adb`
- JDK (`javac`, `keytool`)

---

## Build

### 1. Native BLE + Audio + Video Daemon (`glass_muse`)
```bash
make -C glass_muse -j4
# Output: glass_muse/glass_muse (~2.5 MB static ARMv7)
```

### 2. Android Companion HUD (`MuseAvatar.apk`)
```bash
cd MuseAvatar
SDK=/Users/jack/Library/Android/sdk
BT="$SDK/build-tools/35.0.0"
AJAR="$SDK/platforms/android-34/android.jar"
rm -rf build && mkdir -p build/classes build/dex build/gen
"$BT/aapt2" link -o build/base.apk -I "$AJAR" --manifest AndroidManifest.xml --java build/gen --min-sdk-version 19 --target-sdk-version 19
javac --release 8 -cp "$AJAR" -d build/classes src/com/glasshack/muse/*.java
"$BT/d8" --min-api 19 --lib "$AJAR" --output build/dex $(find build/classes -name '*.class')
cp build/base.apk build/unsigned.apk
cd build/dex && zip -q ../unsigned.apk classes.dex && cd ../..
"$BT/zipalign" -f 4 build/unsigned.apk build/aligned.apk
"$BT/apksigner" sign --v1-signing-enabled true --v2-signing-enabled false --ks debug.keystore --ks-pass pass:android --key-pass pass:android --out MuseAvatar.apk build/aligned.apk
```

---

## Deploy, First-Time Pairing & Run on Glass

### 1. Apply for Your Own SDK Token
Each user **must** generate their own personal SDK token (`mgst_...`):
1. Sign in at **https://gadgets.muse.ai/settings/sdk-tokens** and create an SDK token.
2. Keep it private — it is tied to your account. **Never commit it to Git or share it.** (Every user should generate their own.)

### 2. Push Binaries & Install HUD
```bash
ADB=/Users/jack/Library/Android/sdk/platform-tools/adb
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
"$ADB" shell "am start -n com.glasshack.muse/.AvatarActivity"

# Run glass_muse with YOUR personal SDK token
"$ADB" shell "/data/local/tmp/glass_muse --no-hud --sdk-token YOUR_MGST_TOKEN_HERE"
```
1. Open the **official Meta Muse App** on your phone and add gadget **`MuseGadget-XXXXXX`** (last 3 bytes of your Glass BT MAC).
2. When Glass shows **`PRESS CAMERA KEY`** (`MGLS_EV_CONFIRM_ARMED`), press the **Glass Camera button** once to confirm physical ownership.
3. Once paired, credentials and `proof_k` are saved to `/data/local/tmp/glass_muse_creds.bin`. You will **not** need `--sdk-token` again on future boots. Press `Ctrl+C` to stop the initial pairing run.

### 4. Enable Auto-Start on Boot (Standalone Mode)
After first-time pairing succeeds, install the reversible `init.rc` boot hook (`/system/etc/install-recovery.sh`) so Glass launches `MuseAvatar` and `glass_muse` automatically on every boot without a computer:
```bash
"$ADB" shell "sh /data/local/tmp/install_autostart.sh"

# Start immediately detached (no USB/terminal required)
"$ADB" shell "(/data/local/tmp/glass_muse --no-hud --timeout 0 > /data/local/tmp/glass_muse.log 2>&1 </dev/null &)"
```

Useful maintenance commands:
```bash
# Check live logs
"$ADB" shell "cat /data/local/tmp/glass_muse.log"

# Re-pair from scratch (clears saved credentials)
"$ADB" shell "rm -f /data/local/tmp/glass_muse_creds.bin"

# Remove boot auto-start hook cleanly
"$ADB" shell "sh /data/local/tmp/install_autostart.sh --remove"
```

> **Security note**: `/data/local/tmp/glass_muse_creds.bin` stores your paired session tokens and `proof_k` directly on device. It is excluded from Git — never commit or share raw `mgst_...` SDK tokens.

---

## Syncing a Custom Avatar

`MuseAvatar.apk` auto-detects file updates every 3 seconds (or immediately when receiving UDP `"RELOAD"` on port `49999`):

1. **Official Pixel Avatar Pack (`MSPIX01` / `MSPIX02`, per `protocols/PIXEL_AVATAR.md`)**:
   ```bash
   python -m avatar_pixel compile-actions --output muse_avatar.bin \
     --action idle=idle.gif --action listening=listen.gif --action speaking=speak.gif
   "$ADB" push muse_avatar.bin /sdcard/muse_avatar.bin
   ```
2. **Simple Static Image (PNG/JPG)**:
   ```bash
   "$ADB" push my_avatar.png /sdcard/muse_avatar.png
   ```

The top-left HUD badge updates to show `[MSPIX02]`, `[MSPIX01]`, `[CUSTOM IMG]`, or `[BUILT-IN]`.
