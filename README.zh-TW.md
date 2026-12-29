# GlassMuseGadget：將 Google Glass Explorer Edition 改造為獨立 Meta Muse Gadget

[English](README.md) | **繁體中文（台灣）**

將未改裝的 **Google Glass Explorer Edition（`glass-1`，XE24 / `XRH35`，Android `4.4.4` / API `19`，Linux `3.4.94`）** 改造為**獨立運作的 Meta Muse Gadget BLE 裝置** — 免刷 kernel、免解鎖 bootloader、免 ESP32 橋接、免開 Wi-Fi，平時使用完全不需要連接電腦。

> **目前版本 `v1.0.0`**：已於 Google Glass Explorer Edition（`XRH35`）實機驗證：
> - **LC3（`mg_data_type_audio_lc3 = 19`）`32 kbps` 即時語音播放**（BLE 4.0 實測吞吐量 **`41.6 kbps`**，達即時播放需求 **`130%`**）
> - **右側觸控板單擊說話 + 自動靜音偵測（VAD）**（`350 ms` 防彈跳、`1.3 s` 靜音自動送出）與**雙指輕點打斷播放**
> - **完整保留原生相機與眨眼拍照**（Camera 鍵僅在首次配對 `set_up == 0` 時暫時借用，配對後自動釋放）
> - **戴上喚醒連線 / 取下 `30 秒` 自動斷線省電**（`ON_HEAD_STATE_CHANGED`）
> - **透過 BLE 自動同步雲端動態頭像（`MGDS_DATA=1`）**，快取循環 MP4 動畫（`idle.mp4` / `working.mp4`）
> - **三層 `TextureView` HUD（App 名稱：`Muse Gadget`，套件名：`app.ixo.GlassMuseGadget`）**，支援 `ok glass` 原生 `VOICE_TRIGGER` 重新啟動、開機自動執行，以及 `mgtp_matched()` BLE 指令安全驗證

---

## 支援硬體與韌體需求

| 項目 | 測試 / 需求規格 | 說明 |
| --- | --- | --- |
| **裝置** | **Google Glass Explorer Edition（`glass-1`）** | 尚未在 Glass Enterprise Edition 2 測試（SoC 與藍牙架構不同） |
| **韌體版本** | **XE24 / `XRH35`**（Android `4.4.4`，API `19`） | Google 官方最終版 Explorer Edition 韌體 |
| **Kernel** | Linux `3.4.94`（`armv7l`，OMAP4430 + BCM4330 + TWL6040） | NDK 28 請**勿**使用 `rename()`（3.4 核心缺乏 `SYS_renameat2`）；`glass_muse` 已改用 `open/write/fsync/close` |
| **Root 權限** | **必須（`uid=0`, `ro.secure=0`, `ro.debuggable=1`）** | `XRH35` 出廠即透過 `adb` 取得 root，無需解鎖 bootloader 或刷機 |

為什麼需要 root：
- 直接獨佔存取 **`/dev/ttyO1`**（Broadcom `BCM4330` BT 4.0 H4 UART @ `921600` baud），繞過 Android 4.4 不支援 BLE Peripheral / GATT Server 的限制
- 在首次配對（`set_up == 0`）期間暫時使用 **`EVIOCGRAB`** 讀取 **`/dev/input/event5`**，配對完成即釋放給原生相機
- 直接使用 ALSA **`/dev/snd/pcmC0D2c`** 擷取單聲道麥克風音訊
- 安裝可逆的開機自動啟動 hook：`/system/etc/install-recovery.sh`

> 若你的 Glass 仍在較舊的未 root 韌體，請先更新到 **`XRH35`（XE24）**，並確認 `adb shell id` 顯示 `uid=0(root)`。

---

## 系統架構

```
+-----------------------------------------------------------------------+
| Google Glass Explorer Edition (XRH35, OMAP4430 + BCM4330 + TWL6040)   |
|                                                                       |
|  /dev/ttyO1 (BT 4.0 H4 UART @ 921600) <---> glass_muse (root daemon)  |
|    - BTstack GATT Server + SM ("MuseGadget-XXXXXX")                   |
|    - 安全驗證：MG Control 與 Data 寫入皆強制檢查 mgtp_matched()       |
|    - 動態 BLE 連線參數：                                              |
|        * 串流中：7.5-15 ms interval, latency=0（自動維持低延遲）      |
|        * 閒置時：30-50 ms interval, latency=4（省電）                 |
|    - xplat/mg_link_setup      (P-256 ECDH, HKDF, AES-256-GCM, Proof) |
|    - xplat/mg_device_session  (0x89, MGDS_DATA=1 雲端頭像同步)       |
|    - xplat/lc3fx              (優先：16 kHz 10 ms 40B @ 32 kbps)      |
|    - xplat/libsbc             (備援播放 + 麥克風上傳 bitpool=14)      |
|    - xplat/tinyh264           (0x84 H.264 baseline 影片解碼器)        |
|    - xplat/libvpx_vp8         (0x84 VP8 影片解碼器)                   |
|    - 有序可靠 ctrl_q FIFO + 200 ms 節流 buffer_update                 |
|    - /dev/input/event5        (僅 set_up=0 配對時暫借；配對後釋放)    |
|    - /dev/snd/pcmC0D2c        (16 kHz 單聲道麥克風 -> SBC 36B)        |
|                                                                       |
|      <-- UDP 127.0.0.1:49996 (TAP / STOP_PLAY / ON_HEAD / OFF_HEAD)   |
|      |-- UDP 127.0.0.1:49999 (state|batt|sub / RELOAD) ------------+  |
|      |-- UDP 127.0.0.1:49998 (40 ms 批次 16 kHz PCM) --------------+  |
|      |-- UDP 127.0.0.1:49997 (h264/vp8 解碼 RGB565 畫面) ----------+  |
|                                                                    v  |
|  MuseAvatar.apk (app.ixo.GlassMuseGadget/.AvatarActivity, 硬體加速)   |
|    - App 名稱 & Glass VOICE_TRIGGER：「Muse Gadget」                  |
|    - 三層 FrameLayout：                                               |
|        1. 下層：WaveView（左右兩側對稱半透明波動光暈）                |
|        2. 中層：TextureView（30 FPS 循環播放 idle/working MP4）       |
|        3. 上層：透明 AvatarView（左上 1.5x 狀態字、電量、音量條、     |
|                 說話律動與加速度計視差）                              |
|    - 48 kHz zero-GC AudioTrack（1.2 s pre-buffer、192 KB 緩衝、       |
|      4.0x soft-knee limiter、API 19 pause()+flush() 重置）            |
|    - ON_HEAD_STATE_CHANGED 監聽（取下 30 秒自動斷線省電）             |
|    - 頭像載入優先順序：                                               |
|        0. 即時 H.264/VP8 串流（UDP 49997）                            |
|        1. 雲端同步 MP4 動畫（/sdcard/muse_idle.mp4, working.mp4）     |
|        2. MSPIX01 / MSPIX02 像素頭像包（/sdcard/muse_avatar.bin）     |
|        3. 自訂靜態圖片（/sdcard/muse_avatar.png|.jpg）                |
|        4. 內建眨眼/微笑動畫臉                                         |
+-----------------------------------------------------------------------+
```

---

## 官方 `muse-gadget-sdk/xplat/` 整合狀態

| 函式庫 | 狀態 | 用途 |
| --- | --- | --- |
| `xplat/mg_link_setup` | 實機驗證 | P-256 ECDH、HKDF-SHA256、AES-256-GCM、`provision_v2`、`mg_token_proof (34)` |
| `xplat/lc3fx` | 實機驗證 | 定點數 LC3（`mg_data_type_audio_lc3 = 19`，`16 kHz / 10 ms / 40 B @ 32 kbps`）— **BLE 4.0 即時不卡頓** |
| `xplat/libsbc` | 實機驗證 | 麥克風編碼上傳（`bitpool=14`, `36 B/frame`, 打包 `468 B`）與播放備援 |
| `xplat/mg_device_session` | 實機驗證（`MGDS_DATA=1`） | `mg_command_session (0x89)` 加密憑證與 BLE 自動同步雲端 MP4 頭像 |
| `xplat/tinyh264` | 已整合編譯 | `mg_command_stream_video (0x84)` H.264 解碼 -> UDP `49997` |
| `xplat/libvpx_vp8` | 已整合編譯 | `mg_command_stream_video (0x84)` VP8 解碼 -> UDP `49997` |
| `xplat/ble_commands` | 略過（不需要） | 已由自建 BTstack GATT Server 處理 |
| `xplat/mg_rng` | 略過（不需要） | 直接使用 Linux `/dev/urandom` |

---

## 操作手勢與電源管理

所有語音與播放操作皆集中在**右側鏡架觸控板**（透過本機 loopback `UDP 127.0.0.1:49996` 傳給 `glass_muse`），**把實體 Camera 鍵完整還給 Glass 原生拍照 / 錄影**：

| 操作 / 感測器 | 功能 |
| --- | --- |
| **單指 Tap（觸控板）** | **One-Press Talk**：按一下開始說話，靜音 **`1.3 s`** 自動送出；錄音中再 Tap 一下提早送出。首次配對（`set_up == 0`）時也可確認配對。 |
| **前後滑動（觸控板）** | 調整音量 `+` / `-`（畫面顯示音量條） |
| **雙指 Tap（觸控板）** | **打斷 Muse 說話**（立即停止並清空音訊緩衝） |
| **長按（觸控板）** | 先保留（避免誤觸發單擊） |
| **下滑（觸控板）** | 退出 / 關閉 HUD 回到 Glass 主畫面 |
| **從主畫面重新啟動** | 在時鐘主畫面點一下觸控板選擇 **`Muse Gadget`**（或說 **`OK, Glass, Muse Gadget`**） |
| **Camera 按鈕（右上方）** | **原生 Glass 相機**（短按拍照、長按錄影）。僅在首次配對（`set_up == 0`）時暫時借用，配對完成後自動釋放。 |
| **眨眼（Wink）** | 維持系統預設動作（拍照） |
| **電源鍵（鏡架內側）** | 保留給系統休眠、喚醒與強制重啟 |
| **配戴偵測（On-Head）** | 戴上眼鏡：喚醒螢幕並恢復 BLE 廣播自動重連。取下眼鏡滿 **`30 秒`**：停止音訊、斷開 BLE、暫停廣播並釋放 `WakeLock` 進入省電模式。 |

> **安全性說明**：`glass_muse` 在執行任何 BLE 麥克風、播放、影像、設定與資料指令前，皆強制驗證 **`mgtp_matched(&g_proof)`**；未驗證前僅允許握手必需的 `status (10)`、`token_proof (34)` 與 `session (0x89)`。

---

## 關鍵經驗整理（BLE 4.0 + Android 4.4 / API 19）

1. **`mg_data_type_audio_lc3` 是 `19`（`0x13`），不是 `2`（`ADPCM`）**：先前誤報 `2` 導致 Muse App 永遠退回 `60 kbps` SBC（`7500 B/s`），超過 BCM4330 BLE 4.0 實測頻寬（`~39–42 kbps`），造成長回覆第二句起卡頓。改成 `19` 後順利協商 **`32 kbps` LC3（`4000 B/s`）**，實測吞吐量達 `41.6 kbps`（`130%` 即時速度）。
2. **Android 會主動把 BLE 切進 `latency=5` 省電模式（等效延遲 `180 ms`）**：必須在 `mic_start` / `playback_start` 時主動要求 `7.5–15 ms, latency=0`，並在 `HCI_SUBEVENT_LE_CONNECTION_UPDATE_COMPLETE` 監聽串流期間若被改回高延遲就重新拉回；播放結束再放鬆回 `30–50 ms, latency=4` 省電。
3. **遵守官方 `200 ms` `buffer_update` 節流頻率**：每收到一包 `480 B` 就回 `buffer_update` 會塞爆半雙工 BLE 4.0 上行通道。改為 `200 ms` 一次搭配 `64 KB` 視窗後穩定許多。
4. **`muse-gadget-sdk` 協定細節**：
   - `mg_command_sub_feature` 為 **`0xFE`**，非 `0x00`。
   - `mg_link_setup` 的 `node_id` 必須是 **`"gadget-%02x%02x%02x"`**（改名會讓 HKDF 金鑰推導失敗）。
   - `MG_SESSION_MIN_MESSAGE` 為 **`4096`**（`2048` 會被 App 拒絕）。
   - `stream_audio sub=2` 是 TLV 結構（`1=codec`, `2=sample_rate`, `3=bitrate`, `4=channels`, `5=frame_size`）。
5. **Android 4.4 / API 19 與 Linux `3.4.94` 雷區**：
   - `VideoView` 底層是 `SurfaceView`，會穿透到一般 View 後面；請使用開啟 `hardwareAccelerated="true"` 的 **`TextureView`**。
   - OMAP4 API 19 重複使用 `AudioTrack` 時必須呼叫 `pause(); flush();`（不能用 `stop(); flush();`）。
   - 音訊執行緒預先配置 `DatagramPacket` 與 `outBuf`（zero-GC），並將 PCM 合併為 `40 ms`（`640` samples）送出以避開 Dalvik GC 停頓。
   - 在 `onPause()` 主動關閉阻斷式 UDP socket 並加上 `setSoTimeout`，避免切換相機回來發生 thread/port leak。
   - NDK 28 的 `rename()` 會呼叫 `SYS_renameat2`（Linux `3.4.94` 不支援），請改用 `open/write/fsync/close`。
   - 計算經過時間與 VAD 靜音時務必使用**同一個 `CLOCK_MONOTONIC` 時鐘源**。

---

## 前置需求與依賴下載

```bash
git clone --depth 1 https://github.com/bluekitchen/btstack.git
git clone --depth 1 https://github.com/facebookincubator/muse-gadget-sdk.git
```

需要安裝的工具：
- Android NDK `28.2.13676358`（`armv7a-linux-androideabi21-clang`）
- Android SDK `build-tools/36.0.0`（或 `35.0.0`）、`platforms/android-34+`、`platform-tools/adb`
- JDK（`javac`、`keytool`）

---

## 編譯

### 1. Native BLE / 音訊 / 影像 Daemon（`glass_muse`）
```bash
make -C glass_muse -j4
# 輸出：glass_muse/glass_muse（約 2.6 MB 靜態連結 ARMv7）
```

### 2. Android HUD Companion（`MuseAvatar.apk`，套件名 `app.ixo.GlassMuseGadget`）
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

## 部署、首次配對與開機自動啟動

### 1. 申請你自己的 SDK Token
每位使用者都**必須**申請自己的個人 SDK Token（`mgst_...`）：
1. 前往 **https://gadgets.muse.ai/settings/sdk-tokens** 登入並建立 SDK Token。
2. 請妥善保管（與個人帳號綁定），**切勿 commit 到 Git 或公開分享**。

### 2. 推送執行檔並安裝 HUD
```bash
ADB="$HOME/Library/Android/sdk/platform-tools/adb"
"$ADB" push glass_muse/glass_muse /data/local/tmp/glass_muse
"$ADB" push glass_muse/start_muse_charm.sh /data/local/tmp/start_muse_charm.sh
"$ADB" push glass_muse/install_autostart.sh /data/local/tmp/install_autostart.sh
"$ADB" shell chmod 755 /data/local/tmp/glass_muse /data/local/tmp/start_muse_charm.sh /data/local/tmp/install_autostart.sh
"$ADB" install -r MuseAvatar/MuseAvatar.apk
```

### 3. 首次配對（僅第一次需要 `--sdk-token`）
當裝置上尚無 `/data/local/tmp/glass_muse_creds.bin`（`set_up=0`）時：
```bash
# 關閉原生 Android 藍牙並啟動 HUD
"$ADB" shell "service call bluetooth_manager 8"
"$ADB" shell "am start -n app.ixo.GlassMuseGadget/.AvatarActivity"

# 使用你自己的 SDK token 啟動首次配對
"$ADB" shell "/data/local/tmp/glass_muse --no-hud --sdk-token YOUR_MGST_TOKEN_HERE"
```
1. 在手機開啟 **官方 Meta Muse App**，新增裝置 **`MuseGadget-XXXXXX`**（Glass 藍牙 MAC 後三碼）。
2. 當 Glass 畫面提示 **`PRESS CAMERA KEY`** 時，按一下 **Camera 鍵**（或單擊觸控板）確認實體擁有權。
3. 配對完成後，憑證與 `proof_k` 會存於 `/data/local/tmp/glass_muse_creds.bin`（權限 `0600`），Camera 鍵也會立即自動釋放還給原生相機。之後重開機不需再輸入 `--sdk-token`。

### 4. 啟用開機自動啟動（獨立運作模式）
```bash
"$ADB" shell "sh /data/local/tmp/install_autostart.sh"

# 立刻於背景獨立啟動（不綁定 USB / 終端機）
"$ADB" shell "nohup /data/local/tmp/glass_muse --no-hud --timeout 0 > /data/local/tmp/glass_muse.log 2>&1 </dev/null &"
```

常用維護指令：
```bash
# 查看即時 log
"$ADB" shell "tail -n 40 /data/local/tmp/glass_muse.log"

# 清除配對憑證並重新配對
"$ADB" shell "rm -f /data/local/tmp/glass_muse_creds.bin"

# 移除開機自動啟動 hook
"$ADB" shell "sh /data/local/tmp/install_autostart.sh --remove"
```

> **資安提醒**：`/data/local/tmp/glass_muse_creds.bin` 僅存在你的 Glass 裝置上（`0600`），已排除於 Git 之外；切勿將任何 `mgst_...` token 提交至公開 repo。
