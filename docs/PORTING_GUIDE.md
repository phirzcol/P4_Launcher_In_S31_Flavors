# Porting the launcher to a new board

The launcher core never touches hardware directly: it goes through the BSP contract in
`components/bsp/include/bsp.h`. A board is one folder, `boards/<id>/`, and apps (`.papp`) never
change: they ask for the display size, draw into their own surface, and the compositor scales and
rotates it onto the panel. The same SD card runs on every board.

Written from the second and third ports, the Guition JC1060P470C (7" 1024x600, `boards/guition_p4_7`)
and the M5Stack Tab5 (720x1280, `boards/m5stack_tab5`), each done in an afternoon. A contributed one, the Waveshare
dev kit with a Raspberry Pi DSI touch display (`boards/waveshare_p4_rpi_dsi`), has its own notes in
`docs/PORT_WAVESHARE_P4.md`: a panel that can't take RGB565, and a refresh rate below 50 Hz.

## ESP32-S31 port status

The experimental `waveshare_s31_43` package uses ESP-IDF 6.1.1 and adapts the existing S31 board
configuration, display, touch, SD, audio and sensors. The PAPP loader uses application-owned executable
PSRAM and cache handling based on the existing S31 launcher. Native Wi-Fi, ESP-NOW and the built-in
dual-mode Bluetooth controller are integrated, but have not been tested on this launcher on hardware.
The target is the P4 launcher's versioned PAPP v2 interfaces, not the older S31 launcher's separate app ABI.
Touch remains enabled; failed touch reads do not stop the launcher. USB boot keyboards and mice use
the existing input pipeline. The PDP Xbox One controller `0e6f:02ea` uses its original S31 startup and
report protocol and feeds the standard PAPP gamepad/joystick interfaces. Other Xbox One models are not
claimed as supported by this driver.

S31 uses ESP-IDF 6.1.1's full default CA bundle, matching the older S31
weather/map-tile HTTPS service. NetSurf loaded plain HTTP on hardware, but
`https://example.com/` failed with "No matching trusted root certificate found"
when using the reduced common-CA bundle. Certificate verification remains
enabled; the user confirmed the example page loaded after the update.
P4's bundle defaults are unchanged.
The full-bundle IDF 6.1.1 build passed and was flashed app-only on COM29 with
hash verification and a successful launcher boot. The first post-flash status
had no network connection or valid RTC reading and logged I2C/IMU probe failures;
restore connectivity before judging the HTTPS retest.
The user confirmed the example page loaded after this update, but larger pages
still fail. NetSurf logged app-arena/JavaScript allocation failures; those are
separate from the observed missing-root error. With JavaScript temporarily
disabled, Wikipedia's Main Page still caused a panic; exact installed runtime
bytes place the fault in TLSF free-list removal, indicating heap corruption
without identifying the original bad write/free. Slashdot stayed running for
the 45-second comparison but had only 494,192 bytes of free PSRAM; page-render
success was not verified. The temporary Choices file was removed afterward,
restoring the original default configuration.

A separate guarded NetSurf PAPP subsequently traced allocation-failure crashes
to an unchecked scheduler callback allocation, failed CSS selection freeing a
borrowed parent/root bloom filter, and blank-style cleanup destroying an
uninitialized composition output. All three have focused host regression tests.
With those fixes, Wikipedia remained running for 60 seconds without a guard
failure or reset, but full rendering was not verified. Slashdot still rebooted:
the matching diagnostic ELF traced a null string passed from the browser status
cache to `fbtk_set_text` after allocation failure. Browser status and widget text
setters now check replacement allocations, log failure and preserve the old text.
All six host regression tests pass. With the updated guarded app, Wikipedia and
Slashdot each remained running for 60 seconds without a guard fault or reboot;
both stopped cleanly afterward. Full rendering and JavaScript-on stability have
not been verified.
The diagnostic arena reached 6 MB with only about 0.4 MB free external PSRAM.
These fixes do not increase physical memory or guarantee large-page rendering.
Tests temporarily disable JavaScript and restore the original Choices afterward.
The normal installed NetSurf and launcher firmware are not replaced by diagnostic
uploads.

The subsequent bounded pass used a non-guarded IDF 6.1.1 build containing the
same fixes at `/sd/launcher/diagnostics/netsurf-candidate.papp`, with existing
settings/defaults and no JavaScript override. Wikipedia exited the app after
`duk_qjs: uncaught error outside a call: Error: no memory for a context`;
the launcher stayed up and reclaimed the app's allocations. Slashdot remained
running for 60 seconds, but logged JavaScript out-of-memory errors and unsupported
API errors, with 427,824 bytes of free PSRAM. Neither test rebooted the device.
Both reached a 6 MB arena; removing guards did not eliminate memory exhaustion.
The candidate was stopped afterward, and the normal installed browser and
launcher firmware remain unchanged. Page-render completeness is not verified;
further memory-policy changes await review of these results.

S31 presentation follows the older S31 launcher's synchronous display handoff:
the compositor scales into the hidden framebuffer and waits for the submitted
RGB DMA buffer switch before returning, for app frames and launcher/UI frames.
The S31 board gates completion notifications to an outstanding submission and
does not release a timed-out framebuffer for reuse. The P4 asynchronous present
worker is unchanged. As in the old S31 display service, unscaled RGB565 frames
are CPU-copied with cache writeback, and scaled PPA output is cache-invalidated
before publishing. Panel timing, scaling geometry and audio buffering are unchanged.
S31 app frames are paced before transformation at a maximum of 40 FPS
(at least 25,000 us between transformation starts), with no catch-up bursts
after stalls. Launcher/UI drawing and the P4 path are not rate-limited.
The 26 MHz panel timing gives about 63.4 Hz, so every second VSYNC alone
would allow about 31.7 FPS rather than enforcing the selected app-frame cap.
This does not add the old S31 DISP v4 direct-surface ABI. These
handoff changes require Gorgewing gameplay and app-to-Home testing on hardware
before they can be claimed to resolve persistent horizontal shifting. The first
synchronous-handoff-only hardware test still shifted immediately, although the
user reported better stability afterward; that change alone is not a fix.
The subsequent cache/copy-parity test also shifted immediately. The game log
showed 36-41 FPS with zero audio-ring underruns before the 30 FPS limit was added.

The 30 FPS build ran Gorgewing at 29.3-29.7 FPS without shifting during gameplay
in the user's test, but its own Start/Select menu still triggered persistent
shift/wrap. The experimental S31 path expands exact 2x RGB565 frames with
CPU row-pair writes, following the old S31 Video PAPP scaler, without rereading
the destination row. Other scales still use PPA. The initial test retained the
30 FPS limit and did not change P4 rendering. Pixel/offset, cache, pacing and P4
regression tests passed, and the IDF 6.1.1 build was flashed app-only on COM29
with hash verification and a successful launcher reboot. Physical display
validation initially remained pending. The user subsequently confirmed this
CPU-scaling build fixed stability. The next experiment raises only the app
cap to 40 FPS; stability at this higher rate is not yet confirmed.
The 40 FPS pacing regression passed for 1 ms and 10 ms ticks; the IDF 6.1.1
build was flashed app-only on COM29, hash-verified and boot-verified.
The requested app-specific launcher toggle remains to be implemented.
The user also reports Dustline shifts like Gorgewing and shares its menu,
whereas Driftrock remains stable and has a different menu. This correlation
makes shared menu presentation a candidate, not a confirmed cause. Test
gameplay, the game's menu, resume and return to Home in all three apps.

When no USB keyboard or mouse is connected, the QMI8658 accelerometer supplies a tilt-controlled pointer.
It centers on startup and after reconnect; Settings > Tilt can center it again, adjust sensitivity
(10-100%, default 50%), reverse axes or swap them. The old S31 launcher's saved sensitivity and axis
settings are read if no P4-launcher tilt settings exist. BOOT short-press clicks, double-press toggles
drag, and a long press invokes HOME. Connecting a keyboard or mouse disables tilt until both are removed;
holding BOOT for HOME remains available.

The pointer operates the home screen and launcher-drawn app dialogs. For touch-oriented PAPPs it also
emulates touch, with physical touch taking priority. An app that calls the INPT mouse API instead receives
native mouse input and synthetic touch is disabled for that run; such apps must handle mouse input themselves.
The accelerometer is also available through the existing INPT analog channels. These input paths and the
specific controller, keyboard/mouse combination and damaged-touch fallback still require hardware testing.
The USB control-transfer limit is 3000 bytes, as in the original S31 launcher, to allow larger device
descriptors to enumerate.

DevLink uses UART0 at 115200 baud through the board's CH343 USB-to-serial bridge, as in the older S31
launcher. Select its serial port with `python tools\papp_dev.py --port COMx info` (the port number depends
on the PC). Console text and DevLink frames share this connection. The UART transport has not yet been
verified on the board.

The Bluetooth-enabled firmware builds, but this is not yet a validated launcher port. Display buffer
reuse, device lifecycles and existing PAPP binary compatibility still require board testing. FAST internal
executable memory is unavailable. The S31 USB HID device service and USB Bluetooth dongle transport are
not supported. USB hubs with low/full-speed devices behind a high-speed hub require transaction translator
support that the IDF host driver does not provide. The CAM service has no S31 camera backend. The ES8389
microphone clock workaround follows the S31 comprehensive test and requires hardware validation; the
microphone is currently used only by camera recording. The S31 home screen estimates battery percentage
from voltage, as in the original S31 launcher (0% at 3250 mV, 100% at 4220 mV); it does not change the
gauge's configured capacity or infer charging status. PWR v2 exposes this voltage and estimate to apps via
`read_battery` (or `papp_battery_read()`); the PWR v1 charger-status read and charging control remain
unsupported on S31. The P4 partition-table migration is disabled
on S31. `papp_chip_rev()` returns -1 so apps can use their plain-C fallback rather than selecting a
P4-specific SIMD instruction set; binaries that unconditionally execute P4-only instructions cannot run
unchanged.

On Windows, with ESP-IDF 6.1.1 installed, build the S31 image without flashing:

```powershell
$env:IDF_TOOLS_PATH = 'C:\Espressif'
$env:PYTHONUTF8 = '1'
$env:ESP_BMGR_ASSIST_PREFLIGHT = '1'
. 'C:\Espressif\v6.1.1\esp-idf\export.ps1'
cd launcher
idf.py -B build_waveshare_s31_43 -D LX_BOARD=waveshare_s31_43 build
```

The board-manager preflight is warning-only because its generated files are kept in the board package,
not the helper's expected `launcher/components/gen_bmgr_codes` folder. CMake still builds the board's
generated component. The launcher's `.vscode/settings.json` selects this board, build directory and
ESP-IDF 6.1.1 installation for the extension.

After moving an SDK installation, a bootloader CMake cache can still reference the old SDK path.
If CMake reports that the bootloader source does not match its cached source, remove only
`launcher/build_waveshare_s31_43/bootloader/CMakeCache.txt` and its generated `CMakeFiles` directory,
then rerun the build. Do not erase the SDK configuration or board-generated source files.

## 1. The board package

```
boards/<id>/
├── sdkconfig.board            PSRAM, flash, chip revision, esp_hosted wiring for this board
└── board/
    ├── CMakeLists.txt         component "board", WHOLE_ARCHIVE, REQUIRES bsp + the drivers it uses
    ├── idf_component.yml      managed components this board needs, and the esp_hosted version
    ├── board_pins.h           every pin and size in one place
    ├── board.c                bsp_info (id, name, caps, panel size, display_rot), I2C bus, SD card
    ├── board_display.c        panel bring-up, 2 RGB565 framebuffers, flip on vsync, backlight
    ├── board_touch.c          points in landscape coordinates (apply display_rot here)
    ├── board_audio.c          codec at one fixed rate, 16-bit stereo
    ├── board_buttons.c        board buttons, paddle, battery; return "none" if the board has none
    └── board_rtc.c            real-time clock in UTC; ESP_ERR_NOT_SUPPORTED if the board has none
```

Start by copying the closest existing board. What each function must do is written next to it in
`bsp.h`.

## 2. Checklist

1. **Board facts.** Chip revision (`esptool chip_id`: v1.x needs `CONFIG_ESP32P4_SELECTS_REV_LESS_V3`),
   panel controller, resolution and native orientation, touch controller, codec and amplifier pin,
   SD card wiring, USB host port, ESP32-C6 wiring. A vendor demo or another project that runs on the
   board is the best source; copy its init tables rather than guessing.
2. **`bsp_info`.** `id` is used by updates and must be unique. `display_w/h` is the panel in its native
   orientation; `display_rot` is how the landscape picture maps onto it (0 for a landscape panel, 270
   for the 4.3" portrait panel).
3. **Display.** Two framebuffers, `bsp_display_show()` switches scan-out at the next refresh,
   `bsp_display_wait_flip()` waits for it. Clear both buffers before the backlight comes on.
   The framebuffers are RGB565. A panel that needs another format (the Waveshare 5" bridge takes
   only RGB888) keeps RGB565 shadow buffers and converts each frame in `bsp_display_show()` with the
   PPA; the blend engine is about twice as fast as the scaler (SRM) for this.
4. **Touch.** Report landscape coordinates scaled to the panel. The GT911 reports its own configured
   range (800x480 on the 7" board), so scale from that, not from the panel size. On the 7" board an
   I2C probe right after the panel reset upsets the GT911: talk to its addresses directly.
5. **Audio.** One fixed rate (48 kHz). The launcher's mixer resamples every app stream to it.
6. **Wi-Fi companion.** `esp_hosted` must suit the firmware on the board's ESP32-C6, so its version is
   pinned in the board's `idf_component.yml`: 2.12 on the Guition 4.3" and 7" (they shipped with C6 firmware
   2.0 and 2.3; a 2.12 launcher talks to both, and Settings → Update moves the C6 to 2.12.13), and
   1.4 with `esp_wifi_remote` 0.8.5 on the Tab5, as in M5Stack's demo (2.12 never got past SDIO card
   init there). `lx_net` only asks for `esp_wifi_remote` without a version. SDIO pins other than the
   P4 slot 1 defaults are set in `sdkconfig.board`; check the build log line `sdio_wrapper: GPIOs: ...`,
   since a setting with the wrong name for that esp_hosted version is silently ignored (on 1.4, D1 is
   `ESP_HOSTED_SDIO_PRIV_PIN_D1_4BIT_BUS`).
7. **Power rails.** Some boards switch the display reset, speaker, USB 5 V and C6 power through I2C
   I/O expanders (the Tab5 has two PI4IOE5V6408). Set them up first thing in `bsp_init`, copying the
   vendor's order and values.
8. **Real-time clock.** `bsp_rtc_get/set` in UTC. The launcher sets the system time from it at boot,
   and saves NTP time to it (and DevLink time when a time zone is set, which makes that real UTC).
9. **Capabilities.** Set `BSP_CAP_*` as each device comes up, so the launcher hides what is missing
   (no battery: the system bar and Settings leave it out).

## 3. Build and flash

Each board has its own build folder and sdkconfig. The component lock file (`dependencies.lock`, not in
git) and `managed_components/` are shared: when you switch to another board, run `reconfigure` once
(`idf.py -B build_<id> -DLX_BOARD=<id> reconfigure build`), or ninja looks for the other board's esp_hosted files:

```powershell
cd launcher
idf.py -B build_<id> -DLX_BOARD=<id> -p COMxx build flash
```

The image's project name is `launcher_<id>` (the first board, `guition_p4_43`, keeps `launcher` and
builds in `build/`). An update refuses an image whose project name differs, so a board never installs
another board's launcher, from the SD card or online.

## 4. Test

1. `python tools/papp_dev.py --port COMxx info` shows the board id, display size and capabilities.
   On Linux and macOS the port is `/dev/ttyACM*`; a board with a separate UART bridge (CH343) shows
   two, and DevLink is the USB-Serial-JTAG one.
   `bootlog` shows everything logged before DevLink came up: the place to look when a device doesn't start.
2. `shot` screenshots the home screen: check the layout uses the whole display.
3. Put the SD card from another board in, unchanged. Run apps of each kind: an emulator (NES), a v1
   game (Doom, Quake), an LVGL app (Clock). HOME must open the in-game menu.
4. `python tests/board/smoke.py --port COMxx` (relocation test, test apps, crash record).
5. Settings → Wi-Fi: scan, join, `papp_dev.py net` for the network self-test.
6. Copy another board's `launcher.bin` to `/sd/update/`: the board must refuse it at boot.

## 5. Releases

`python tools/make_release.py` packs every board built at the current version into one release:
`launcher_<id>_full.bin` beside each image is the first install (bootloader, partition table and launcher,
flashed at 0 from the ESP Tool web page or esptool). `latest.json` lists each under `"boards"`, and its top-level fields are `guition_p4_43`'s, where
launchers from before per-board releases look. A board with no entry is told there is no release for
it yet.

## Known differences between the two boards

| | Guition 4.3" | Guition 7" (JC1060P470C) |
|---|---|---|
| Panel | ST7701 480x800 portrait, `display_rot` 270 | JD9165 1024x600 landscape, `display_rot` 0 |
| Panel reset | GPIO 5 | GPIO 27 (V1 panel), GPIO 0 (2026 V2 panel: needs the other init table) |
| Backlight | on/off | PWM |
| Audio | ES8311, amplifier on GPIO 11 | ES8311, NS4150 amplifier on GPIO 20 |
| C6 firmware | shipped with esp_hosted 2.0.17; the launcher updates it to 2.12.13 | shipped with 2.3.x; updated to 2.12.13 |
| Extras | battery pin, GPIO pad add-on | RX8025T real-time clock (keeps UTC; set from NTP) |

The M5Stack Tab5: 720x1280 portrait panel (`display_rot` 90), one of three, told apart at boot by the
touch controller: ILI9881C with GT911 touch, or ST7123 / ST7121 with touch built in at 0x55 (its
firmware version register: 1 = ST7121, 3 = ST7123; init tables from M5Stack's BSP), ES8388
codec, RX8130 RTC, two PI4IOE5V6408 expanders (0x43: speaker amp, LCD reset; 0x44: C6 power, USB 5 V,
charging), C6 on SDIO CLK 12, CMD 13, D0-D3 11/10/9/8, reset 15. Its 2-cell battery (INA226 at 0x41)
isn't reported yet.

The Waveshare ESP32-P4-WIFI6-Touch-LCD-3.5 (`boards/waveshare_p4_35`, pins from Waveshare's BSP
component 2.0.2): 320x480 ST7796 on SPI (80 MHz), FT6336 touch at 0x38, ES8311 (amplifier on GPIO 53),
SDMMC with on-chip LDO 4, C6 on the default SDIO pins (CLK 18, CMD 19, D0-D3 14-17, reset 54), esp_hosted
1.4. The panel has its own GRAM, so the board emulates the double-buffered contract: the framebuffers are
a 768x512 virtual screen (the home screen needs about 800x480), and a push task scales each frame by
0.625 with the PPA and streams it to the panel through two DMA bounce buffers (byte-swapped, the panel
is big-endian). About 30 fps at most. Touch is mapped back up to 768x512. These boards ship with
ESP32-P4 **v3.2** silicon, which needs ESP-IDF 5.5.5 or later (Espressif advisory AR2026-004): on
5.5.2 it boot-loops on LP_WDT resets before the bootloader prints a line.

The Waveshare ESP32-P4 dev kit with a Raspberry Pi Touch Display (V1) or a copy (tested: Cuqi 5"): the same Function EV board wiring
as the Guition 7" (I2C, ES8311, SD, C6 on SDIO), amplifier on GPIO 53. The panel is a TC358762
DSI-to-DPI bridge on one lane, about 46.7 Hz, powered, reset and dimmed by an ATTINY88 at 0x45, with
FT5x06 touch (mirrored in both axes). It shows RGB565 wrapped sideways, so the board converts to RGB888
(above). No RTC, battery or buttons. USB host works only on the root port (the lower USB-A); the
on-board hub's ports need a Transaction Translator that ESP-IDF doesn't have.

A board sold with either chip generation gets one board id per generation, because an image runs on one
only (the ROM and memory map differ, and the bootloader checks the revision range). `boards/guition_p4_43_v3`
is the pattern: an `sdkconfig.board` with the v3 lines, and a `board/CMakeLists.txt` that builds
`guition_p4_43`'s sources with `BOARD_CHIP_V3` defined, which `board.c` turns into the other id and name. `boards/guition_p4_7_v3` does the same; there
`BOARD_CHIP_V3` also skips the panel detection (`detect_panel` in `board_display.c`): those boards all have the 2026 "New Panel",
which v1.x boards may have too.
