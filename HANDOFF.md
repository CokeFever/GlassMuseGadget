# GlassHack Handoff

Last updated: `2026-12-28` (`db1fcb9`)

## 1. Current State Summary

Standalone Google Glass Explorer Edition (`XRH35`, Android `4.4.4` / API `19`, Linux `3.4.94`) running as a **Meta Muse Charm BLE gadget** with **no Wi-Fi and no computer required at runtime**:

- **Real-time LC3 (`19`) voice playback VERIFIED on hardware**:
  - `stream_audio start TLV: raw_codec=19 (LC3) rate=16000 bitrate=32kbps ch=1 fbytes=40`
  - `lc3fx decoded: 16000 Hz, 10 ms (160 samples), frame=40 B`
  - Measured BLE 4.0 throughput: **`61480 B in 11821 ms (5200 B/s, 41.6 kbps)`** — **`130%` of real-time (`32 kbps`)!**
  - Dynamic BLE conn params: **`7.5–15 ms, latency=0`** during streaming, auto-relaxed to **`30–50 ms, latency=4`** when idle.
- **One-Press Talk + automatic silence VAD VERIFIED on hardware**:
  - Single Camera button tap starts listening (`350 ms` bounce filter, mic OFF when idle).
  - Auto-stops after **`1.3 s` post-speech silence** (`1.2 s` min grace, `5 s` no-speech timeout, `12 s` max cap).
  - Mic TX: `6×` gain, `bitpool=14` (`36 B/frame`, packed to `468 B`), `CAN_SEND_NOW` gated (`16 KB` `g_sbc_pack`).
- **Automatic cloud avatar sync (`MGDS_DATA=1`) VERIFIED on hardware**:
  - Downloads and caches `/sdcard/muse_avatar.jpg` (`29 KB`), `/sdcard/muse_idle.mp4` (`444 KB`), and `/sdcard/muse_working.mp4` (`317 KB`) over BLE.
  - Skips re-download if `muse_idle.mp4` and `muse_working.mp4` already exist (`> 10 KB`).
- **3-layer hardware-accelerated HUD (`MuseAvatar.apk`, `24 KB`) VERIFIED**:
  - Layer 1 (Back): `WaveView` — symmetric vertical translucent side-edge wave auras.
  - Layer 2 (Middle): `TextureView` — 30 FPS looping `idle.mp4` / `working.mp4` with accelerometer parallax.
  - Layer 3 (Top): Transparent `AvatarView` — `1.5×` top-left state label, battery `%`, volume bar, tap reaction.
  - Audio: `48 kHz` zero-GC `AudioTrack`, `40 ms` UDP PCM batching, `4.0×` soft-knee limiter, `1.2 s` pre-buffer, `192 KB` buffer, API 19 `pause()+flush()` reset.
- **Boot Auto-Start**: Reversible `/system/etc/install-recovery.sh` hook + `BootReceiver.java`.

## 2. Key Lessons Learned Today

1. **`mg_data_type_audio_lc3 = 19`, NOT `2` (`ADPCM`)** (`muse-gadget-sdk/protocols/mgcommands.h:1883`). This was the #1 root cause behind post-sentence-1 stutter — Meta Muse App kept falling back to `60 kbps` SBC (`7500 B/s`) over Glass's `~39–42 kbps` BLE 4.0 link.
2. **Android forces BLE links to `interval=30ms, latency=5` (`180 ms` wake)**. Must request `7.5–15 ms, latency=0` on `mic_start` and `playback_start`, and re-request inside `HCI_SUBEVENT_LE_CONNECTION_UPDATE_COMPLETE` whenever `lat > 0 || ci > 16` while streaming.
3. **Never spam `buffer_update` on every GATT write**. Match official `200 ms` cadence with a `64 KB` advertised window so uplink notifications don't interrupt half-duplex BLE 4.0 downlink audio.
4. **Never mix clock sources**. `CLOCK_MONOTONIC` in `glass_audio.c` vs caller's clock in `main.c` caused `uint32_t` underflow and instant VAD stop. Always use `audio_now_ms()` internally.
5. **Restoring `max_bitrate=64 kbps`** (not `32 kbps`) lets Muse App accept both `32 kbps` LC3 and `60 kbps` SBC fallback without skipping playback.
6. **Batch UDP PCM (`40 ms` / `640` samples) + zero-GC `DatagramPacket`/`outBuf`** removes Dalvik GC pauses on API 19 OMAP4430.
7. **Always inspect upstream `mgcommands.h` and live telemetry logs first** before tuning buffers.

## 3. Running State on Glass

- `glass_muse` (`PID 25977`, commit `db1fcb9`, `921600` baud, battery `100%`)
- `MuseAvatar.apk` (`24 KB`, commit `efc6f4e` zero-GC audio thread + `TextureView` HUD)
- Cached media on `/sdcard/`: `muse_avatar.jpg`, `muse_idle.mp4`, `muse_working.mp4`
- Credentials on device: `/data/local/tmp/glass_muse_creds.bin` (never commit or share)
- Log file on device: `/data/local/tmp/glass_muse.log`

## 4. Next Session Follow-Ups

- [ ] Subjective listening test of **`LC3 (19) @ 32 kbps`** on long multi-sentence replies (`introduce herself`) — confirm zero stutter now that link delivers `41.6 kbps` (`130%` real-time).
- [ ] Consider lowering `prebufBytes` in `AvatarActivity.java` from `1200 ms` down to **`300–400 ms`** for snappier reply start once LC3 smoothness is confirmed.
- [ ] Verify end-to-end **double-press Camera button** (`VISUAL AI SNAP`), **touchpad tap** (`ACTION_TAP`), and **fresh boot** with `install-recovery.sh`.
- [ ] Optionally delete untracked screenshot `check.png` locally if no longer needed.

## 5. Hardware Guardrails

- **Linux `3.4.94` + NDK 28**: Never use `rename()` (`SYS_renameat2` returns `ENOSYS`). Use `open/write/fsync/close`.
- **Never touch `/dev/graphics/fb0` or `display0/enabled`** while `SurfaceFlinger` is running.
- **Public repo hygiene**: Never commit `mgst_` tokens, `glass_muse_creds.bin`, device serials, BT MAC suffixes, or local home paths.
- **Battery-first**: Keep Wi-Fi OFF and no always-on wake word (`Hey Rosé`).
