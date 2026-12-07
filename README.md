# P4_Launcher_In_S31_Flavors

**Gil Tal's ESP32-P4 Launcher, ported to the Waveshare ESP32-S31 4.3-inch board.**

Run applications from an SD card without reflashing the board for every app.
The launcher stays in flash; `.papp` applications are loaded into PSRAM, linked
to the launcher's services, and started from the Home screen.

This is an **early-adopter S31 port**, not an official S31 release of the upstream
P4 project. It preserves the PAPP ecosystem while adapting display, input, audio,
networking and board support to the S31. Compatibility is tested app by app:
the presence of a P4 app in this repository or the Store is not a guarantee that
it works on the S31.

Based on [ESP32_P4_Launcher by Gil Tal](https://github.com/giltal/ESP32_P4_Launcher).
The upstream README was the template for this document and is preserved in
[docs/README_UPSTREAM_P4.md](docs/README_UPSTREAM_P4.md).

| Item | This port |
|---|---|
| Repository | `P4_Launcher_In_S31_Flavors` |
| Tested board | Waveshare ESP32-S31 Touch LCD 4.3C |
| Board ID | `waveshare_s31_43` |
| ESP-IDF target | `esp32s31` |
| Required ESP-IDF | **6.1.1 only** |
| Launcher source version | `0.40.1` |
| PAPP ABI | `2.0-preview` |
| Display | 800 x 480 RGB565 |
| Memory | 16 MB PSRAM, 16 MB flash |
| Status | Working early release; compatibility and memory limits still being investigated |

## Contents

- [Screens](#screens)
- [The PAPP concept](#the-papp-concept)
- [What's included](#whats-included)
- [Hardware](#hardware)
- [Getting started](#getting-started)
- [Preparing the SD card](#preparing-the-sd-card)
- [Controls](#controls)
- [Applications and compatibility](#applications-and-compatibility)
- [Writing your own PAPP](#writing-your-own-papp)
- [Sharing your app](#sharing-your-app)
- [The SDK](#the-sdk)
- [How loading works](#how-loading-works)
- [Developing and testing](#developing-and-testing)
- [Performance and memory](#performance-and-memory)
- [Repository layout](#repository-layout)
- [Known limitations](#known-limitations)
- [Credits and licensing](#credits-and-licensing)

## Screens

The launcher retains the upstream Home, folders, Store, settings and app-menu
design. The images below are **upstream P4 screenshots**, included as a UI
reference and credited to the original project; they are not S31 screenshots
or evidence of S31 compatibility.

| Home and folders | Settings |
|---|---|
| ![Upstream P4 Home folders](docs/images/folders.png) | ![Upstream P4 settings](docs/images/settings.png) |

## The PAPP concept

PAPP stands for **PSRAM App**. A `.papp` is a relocatable program on the SD card,
not another complete ESP-IDF firmware image.

| | Separate firmware per app | PAPP |
|---|---|---|
| Storage | Flash partitions | Files on SD |
| Installation | Flash an image | Copy or download an app |
| Switching | Usually reboot | Return to Home and launch another app |
| Size limit | Flash partition | Available runtime memory |
| Hardware access | App-specific drivers | Launcher service interfaces |

Apps use the SDK for display, audio, input, files, networking and other services.
The loader checks required interfaces, relocates the image and supplies those
interfaces before starting it. Compatibility layers adapt older application
glue to the current services.

This is not desktop process isolation or SD-backed virtual memory. App code
shares the device with the launcher, and a bad memory access can still reset it.
Only run applications from authors you trust.

## What's included

### Launcher

- Home screen with app icons, folders, search and settings.
- SD-based app loading, lifecycle management and resource cleanup.
- PAPP service interfaces and older-app compatibility layers.
- Board-specific RGB display, capacitive touch, audio and storage support.
- USB input and controller mapping through the launcher input pipeline.
- Wi-Fi, network time, sockets and verified HTTPS.
- Content browser, app menus, volume controls and screenshots.
- Store/download support inherited from the P4 launcher.
- Serial and authenticated Wi-Fi DevLink for development.
- Source, documentation, build tools, tests and third-party notices.

### S31-specific work in this snapshot

- Board support for the Waveshare S31 4.3C and ESP-IDF 6.1.1.
- Synchronous display handoff and framebuffer ownership protection.
- CPU RGB565 copy and exact 2x scaling for the tested presentation paths.
- A **40 FPS maximum app presentation rate** to reduce display starvation.
- The full default certificate bundle, with certificate verification enabled,
  following the older S31 weather/map HTTPS setup.
- NetSurf allocation diagnostics and fixes for measured out-of-memory crashes
  in scheduling, CSS cleanup and status-text handling.

P4 board packages and application sources remain in the tree as reference and
for compatibility work. They are not newly certified by this S31 release.

## Hardware

| Part | S31 port |
|---|---|
| Board | Waveshare ESP32-S31 Touch LCD 4.3C |
| Display | 800 x 480 RGB panel, RGB565, two hardware framebuffers |
| Touch | Capacitive touch through the board support package |
| PSRAM / flash | 16 MB / 16 MB |
| Storage | microSD mounted by the launcher as `/sd` |
| Networking | Board Wi-Fi through the S31 board/network integration |
| Audio | Board codec and speaker through launcher services |
| Input | Touch and USB input; controller support depends on protocol/model |

The S31 RGB display path is not the P4 MIPI-DSI display path. The port deliberately
does not transplant the old ESP32-S3 RGB restart workaround into ESP-IDF 6.1.1.
See [the porting notes](docs/PORTING_GUIDE.md) for the measured behavior.

## Getting started

This repository starts as a **source and community-app snapshot**. It does not
claim a published S31 firmware release, browser-flash package or final installer
catalogue. Until those are published, build the launcher from source.

**Do not flash a Guition/P4 firmware image onto the S31.** The upstream P4
releases are not S31 firmware.

### 1. Set up ESP-IDF 6.1.1

Install Espressif's ESP-IDF **6.1.1** environment with ESP32-S31 support.
Use its activated PowerShell/ESP-IDF terminal. This port's validated environment
is 6.1.1; do not substitute 6.1 or the P4 README's 5.5.x environment.

For an installation at `C:\Espressif\v6.1.1\esp-idf`:

```powershell
$env:IDF_TOOLS_PATH = 'C:\Espressif'
. 'C:\Espressif\v6.1.1\esp-idf\export.ps1'
idf.py --version
```

Confirm the installed IDF version before building. The activation banner may
abbreviate the version; the SDK installation must still be 6.1.1.

### 2. Build for the S31

From the repository root:

```powershell
Set-Location .\launcher
idf.py -B build_waveshare_s31_43 -DLX_BOARD=waveshare_s31_43 build
```

The board argument is required: the inherited CMake default still selects a P4
board. S31 selection sets the target to `esp32s31`. The saved S31 configuration
and dependency lock are included, along with the current managed-component
source snapshot. Keep the checked-in S31 generated board configuration; do not
regenerate it from a different board or SDK.

### 3. Flash

Connect the board's USB programming port. Replace `COM29` with its actual port:

```powershell
idf.py -B build_waveshare_s31_43 -DLX_BOARD=waveshare_s31_43 -p COM29 flash
idf.py -B build_waveshare_s31_43 -DLX_BOARD=waveshare_s31_43 -p COM29 monitor
```

A first installation needs the bootloader, partition table and app produced by
the build. Do not assume an app-only image is a complete first-flash package.

## Preparing the SD card

1. Use a supported FAT32 or exFAT microSD card.
2. Copy the **contents** of [SDcard](SDcard) to the card root.
3. Put apps in app folders under `apps`; retain their icons and required data.
4. Add your own legally obtained ROMs, BIOS files and game data where needed.
5. Insert the card, boot the launcher and configure Wi-Fi in Settings.

Example:

```text
apps/
  Community/
    gorgewing/
      gorgewing.papp
      icon.png
config/
  gamepads.txt
roms/
saves/
```

Community binaries and metadata are included in [community](community).
Some entries instead point to downloads maintained by their authors. Read each
app's metadata and README for data files, licensing and requirements.

The starter card contains the upstream shareware/freeware starter data, not a
collection of commercial ROMs or BIOS files. See [SDcard/README.md](SDcard/README.md).
Never publish your SD Wi-Fi settings, cookies, personal saves or private data.

### Store and future downloads

The inherited Store catalogue and online firmware-update URLs still point to
Gil Tal's upstream P4 repository. They have **not** been redirected to this
repository yet. This snapshot does not promise an S31-specific online catalogue.

The intention is to host S31 releases and installation downloads here once the
repository and packages are ready. Upstream publishing tools contain upstream
repository URLs; do not use them to publish an S31 release until those targets
and manifests are deliberately updated. The inherited automatic Store publisher
is gated off for this fork in the meantime.

## Controls

- **Touch:** select apps and use Home, settings and app UI.
- **USB keyboard/mouse:** use the launcher's existing input pipeline; individual
  apps determine which keyboard/mouse actions they support.
- **Controller:** use the app's documented controls and Settings mapping.
- **Home/app menu:** pause, adjust volume, take a screenshot or exit where the
  app supports the launcher menu.

Controller protocols are not interchangeable. The PDP Xbox One controller
`0e6f:02ea` has S31-specific startup/report handling; this is not a claim that
every Xbox One controller works. See [the input porting notes](docs/PORTING_GUIDE.md).

## Applications and compatibility

The source tree retains the P4 emulator/game ports: NES, GB/GBC, Genesis, SMS,
SNES, Neo Geo, Atari systems, PC Engine, ZX Spectrum, GBA, Doom, Quake,
Duke Nukem 3D and OpenTyrian, plus tools and education apps.
It also includes [NetSurf](apps/netsurf/README.md) and shared community packages.

**Included does not mean S31-tested.** P4-specific instructions, services,
accelerators or memory requirements can require adaptation. A 32 MB P4 app
workload may not fit the S31's 16 MB PSRAM even when the binary loads.

| Test/area | Recorded S31 result |
|---|---|
| Gorgewing gameplay/menu | CPU exact-2x presentation fixed the reported display instability |
| Driftrock | User reported stable gameplay/menu |
| HTTPS example page | Loaded after switching to the full CA bundle |
| NetSurf, guarded build with JavaScript disabled | Wikipedia and Slashdot each stayed running for 60 seconds; full rendering unverified |
| NetSurf, normal build/default settings | Wikipedia exited on JavaScript context OOM; Slashdot stayed running for 60 seconds with memory/API errors; neither rebooted |

The NetSurf source includes the tested crash fixes. Existing prebuilt apps are
preserved packages, not a claim that every binary was rebuilt from this modified
snapshot. Rebuild an app to obtain the current source changes.

## Writing your own PAPP

Use the SDK, not board-specific ESP-IDF calls, inside an app. Start with the
small examples under [apps](apps) and the public API in
[papp-sdk/include/papp/papp.h](papp-sdk/include/papp/papp.h).

In an activated toolchain terminal, from the repository root:

```powershell
python .\papp-sdk\tools\papp_build.py --name hello --src .\apps\hello\main.c
python .\apps\netsurf\build.py
python .\apps\netsurf\build.py --heap-check
```

The last command creates a separate guarded diagnostic PAPP. Guards consume
extra memory; they are diagnostic tools, not a memory-capacity fix.

Keep dependencies optional when possible, check errors and test with S31 memory
limits. Do not assume the available P4 FAST/JIT memory or SIMD paths exist here.

## Sharing your app

Follow [community/README.md](community/README.md): include the app package or
download metadata, icon, version, author, license and source link where required.
Retain the original author's attribution and redistribution terms.

```powershell
python .\tools\community.py
```

Permission to share an app does not replace its license obligations. If it uses
GPL, LGPL, AGPL or another source-disclosure license, provide the applicable
source and build information through the required distribution mechanism.

## The SDK

The public header and ABI definitions are the authority; interface versions are
checked independently when an app loads.

| Area | Interfaces |
|---|---|
| System and memory | `SYS`, `MEM` |
| Files | `FS` |
| Display, audio and input | `DISP`, `AUDI`, `INPT` |
| Threads and UI | `THRD`, `UI` |
| Networking | `NET` |
| Optional hardware services | `BLE`, `USBH`, `PWR`, `HIDD`, `IRQ`, where provided |

See [the public API](papp-sdk/include/papp/papp.h),
[the file format](components/papp_abi/include/papp_abi.h), and the compatibility
layers under [apps/common](apps/common). The S31 board's implemented capabilities,
not the upstream P4 feature list, determine what is available at runtime.

## How loading works

1. Validate the PAPP header, checksums and manifest.
2. Check required service versions and available memory.
3. Allocate and load the app image, then initialize BSS.
4. Apply relocations and resolve service imports.
5. Prepare executable memory and start the app task.
6. On exit, stop remaining work and reclaim tracked resources.

```text
Application source -> RISC-V ELF -> PAPP packer -> .papp on SD
                                           -> S31 launcher services -> hardware
```

Programs live on SD, but active code, data, page layout and decoded images still
need physical RAM. There is no transparent SD swap for browser allocations.

## Developing and testing

[tools/papp_dev.py](tools/papp_dev.py) provides serial/Wi-Fi upload, run, logs,
screenshots, input injection and crash reports. Wi-Fi DevLink must be explicitly
enabled in Settings and used only on a trusted network: its TCP transport is not
encrypted.

The inherited DevLink Python tool currently has a Python 3.11 parsing issue;
use Python 3.12 for that host tool until it is fixed. App/firmware builds use the
validated IDF 6.1.1 environment. Do not commit device PINs or credentials.

For a crash, symbolize against the **exact ELF matching the installed PAPP**.
An older installed app and a newly rebuilt app can have different addresses.

Focused host tests are in [tests/host](tests/host), including S31 presentation,
allocator diagnostics, NetSurf scheduling, CSS ownership and text-allocation
failure paths. The new OOM tests use MSVC on Windows; run them from a terminal
initialized with `vcvars64.bat`.

Further reading:

- [Porting notes and measured results](docs/PORTING_GUIDE.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Testing notes](docs/TESTING.md)
- [Inherited work plan](docs/WORKPLAN.md)
- [NetSurf build and diagnostics](apps/netsurf/README.md)

Older P4 documents retain their original context. Where they differ from this
port, use the S31 notes and current code rather than assuming P4 behavior.

## Performance and memory

- The S31 app-present cap is **40 FPS**, not a promise of 40 FPS for every game.
- Recorded Gorgewing samples were approximately **26-31 FPS**, averaging
  **29.2 FPS** across six samples, with zero reported audio underruns.
- An idle measurement with Wi-Fi connected and no app running showed
  **12.94 MiB free PSRAM** and approximately **161 KiB free internal RAM**.
- NetSurf's approximately 5.5 MB app image, stack and buffers leave room for the
  approximately **6 MB app heap** observed during the large-page tests.
- NetSurf's 18 MB arena setting is a growth ceiling, not an upfront allocation
  and not a guarantee that this much memory exists on the S31.

These are observations from this board/configuration, not guaranteed capacities.
Do not use upstream P4 FPS or 32 MB memory figures as S31 benchmarks.

## Repository layout

```text
launcher/                  ESP-IDF launcher project and saved S31 configuration
  managed_components/      retained dependency source snapshot and licenses
boards/waveshare_s31_43/    S31 board support and checked-in generated configuration
boards/                    inherited P4 board packages
components/                loader, compositor, audio, input, UI, NET and other services
papp-sdk/                  public API, runtime, linker scripts and app build tools
apps/                      app sources, compatibility layers and vendored libraries
community/                 shared packages, metadata, notices and external source links
SDcard/                    starter-card folders, icons and permitted starter data
drivers/                   inherited optional hardware drivers
tools/                     development, catalogue and release tooling
tests/                     host and device tests
docs/                      architecture, screenshots, upstream README and S31 notes
```

Build outputs, editor settings, Python caches and nested Git repositories are
not included. Managed dependency sources and their notices are intentionally
retained for this initial S31 source snapshot. ESP-IDF itself remains an external
toolchain dependency.

## Known limitations

- Early release; PAPP ABI remains a preview.
- No blanket guarantee for all P4 apps or optional services.
- 16 MB PSRAM is a real limit; large browser pages can still exhaust memory.
- NetSurf's JavaScript/DOM support is incomplete, and complete rendering of the
  tested large pages has not been verified.
- Some display workloads may still need investigation beyond the tested CPU paths.
- A persistent per-app CPU/PPA selection setting is not implemented yet.
- RTC, IMU and battery/I2C probe errors were observed in recent testing and remain
  outside the completed browser/display fixes.
- App cleanup is not a security sandbox; a fault can still affect the launcher.
- Prebuilt packages and future firmware/catalogue publication need release-specific
  compatibility and corresponding-source checks.

## Credits and licensing

**Original launcher and PAPP ecosystem:** [Gil Tal](https://github.com/giltal),
[ESP32_P4_Launcher](https://github.com/giltal/ESP32_P4_Launcher), and
[RetroESP32-P4](https://github.com/giltal/RetroESP32-P4).
This repository builds on that work; it does not replace or claim authorship of it.

**S31 port:** the S31 launcher/adapter work and the Waveshare S31 board-support
integration preserved in this tree.

**Other contributors:** community app authors, emulator/game-engine authors,
NetSurf and its libraries, LVGL, Espressif, Waveshare and the upstream driver
contributors. Their source notices and package metadata remain in place.

The original project code is under the [MIT License](LICENSE), including
**Copyright (c) 2026 Gil Tal**. That notice is retained unchanged.
The root MIT license does **not** relicense third-party code, fonts, game data,
or community apps.

| Component | License/source information |
|---|---|
| Launcher, SDK and original project glue | [LICENSE](LICENSE) and source headers |
| NetSurf and bundled libraries | [apps/netsurf](apps/netsurf), including the individual COPYING/LICENSE files |
| Many emulator/game cores | GPL/LGPL or other terms in their source folders |
| Genesis/gwenesis | AGPLv3; see `apps/genesis/core/LICENSE` |
| SNES/snes9x | Its own non-commercial terms; see its source license |
| MAME-derived Z80 and Chocolate Duke3D | Individual source/license notices; do not assume MIT |
| Fonts | Bundled font notices, including DejaVu and Montserrat/OFL |
| Managed components and drivers | Their own LICENSE/NOTICE files and source headers |
| Community apps | Each `app.json`, package README, license and source/download link |
| Shareware/freeware starter data | Original data rights; not relicensed as project source |

Source for the launcher and locally included app ports is published in this tree,
including our current modifications and build scripts. Some community packages
are maintained externally; this repository retains their supplied source links
and metadata rather than claiming their source is included locally.

When distributing binaries, check each component's license and provide the
matching corresponding source, modifications and build information where required.
This source snapshot is a starting point for that process, not a blanket
certification of compliance for every bundled or future binary.

Game names, logos and screenshots remain the property of their respective owners.
Keep the source notices and attribution when forking or redistributing this port.
