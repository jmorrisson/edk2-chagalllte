# [WIP] edk2-chagalllte — Standalone ARM32 EDK2 UEFI for Samsung Galaxy Tab S 10.5 LTE (`SM-T805Y`)

Standalone **ARM32** EDK2 UEFI firmware (`Exynos5420Pkg`) for the **Samsung Galaxy Tab S 10.5 LTE** (`SM-T805Y` / `chagalllte`, Exynos 5420 octa-core big.LITTLE, 4× Cortex-A15 + 4× Cortex-A7, 2560×1600 Super AMOLED).

**Verified on real SM-T805Y silicon:** Boots **4-core Cortex-A15 Windows 10 ARM32 WinPE (Build 16299.rs3_release)** natively on the 2560×1600 Super AMOLED display, with full ARM MP Parking Protocol v1 SMP, ACPI 6.0 tables, live USB debug/logging (`1209:0001`), eMMC & microSD boot storage, hardware buttons, and Synaptics RMI4 `s5710` touchscreen.

> **100% Standalone:** Depends **only** on upstream [tianocore/edk2 (`edk2-stable202408`)](https://github.com/tianocore/edk2). No third-party Exynos UEFI forks or binary blobs required.

---

## Screenshots (Native 2560×1600 Framebuffer Captures)

| UEFI Setup & Boot Manager | UEFI Shell (`dw_mmc0` eMMC + `dw_mmc2` microSD) |
|---|---|
| ![UEFI Setup Menu](docs/screenshots/uefi-setup-menu.png) | ![UEFI Shell Storage](docs/screenshots/uefi-shell-storage.png) |

| Build 26 ACPI 6.0 DSDT (`acpiview -s DSDT`: 0 Errors / 0 Warnings) |
|---|
| ![UEFI acpiview DSDT](docs/screenshots/uefi-acpiview-dsdt.png) |

---

## Hardware Support Status (SM-T805Y / `chagalllte`)

| Subsystem | UEFI Driver (`Exynos5420Pkg`) | Status on Real Silicon |
|---|---|---|
| **Boot Shim & MMU/VFPv4** | `scripts/pack_bootimg.py` + `chagalllteLib` | ✅ Verified — boots directly from Samsung S-Boot (`mmcblk0p9`), disables WDT, enables NEON/VFPv4 |
| **Display (2560×1600 Super AMOLED)** | `SimpleFbDxe` + FIMD1 GRAM keep-alive | ✅ Verified — native 2560×1600 32-bpp GOP (`0x46000000`) |
| **System Timer (Boot & OS Runtime)** | `MctTimerDxe` + `MctTimerLib` + `MctRuntimeTimerLib` | ✅ Verified — 24 MHz Exynos 5420 MCT; virtualized read-only runtime `TimerLib` (zero `0x40F00000` runtime faults) |
| **4-Core Cortex-A15 SMP** | `MpParkDxe` (`Park.S` + dynamic ACPI 6.0 MADT) | ✅ Verified — all 3 secondary Cortex-A15 cores park in `0 us` (`MPIDR 0x80000001..3`); `CPUs online: 4` in Windows 10 ARM32 |
| **ACPI 6.0 Tables** | `AcpiTables` (`FACP`, `CSRT`, `DSDT`) + `MpParkDxe` (`APIC`) | ✅ Verified — `acpiview` 0 Errors / 0 Warnings; exposes `CPU0..3`, `UFN0`, `EMMC`, `SDC0`, `I2C0`, `GPIO`, `BTNS`, `TSC0` |
| **Internal eMMC (`dw_mmc0`)** | `DwMmcHcDxe` (IDMAC + eMMCP SMU bypass) | ✅ Verified — read/write hardware access (`0x12200000`) |
| **External microSD (`dw_mmc2`)** | `DwMmcHcDxe` + S2MPS11 `LDO13`/`LDO19` + `GPY2(0)` | ✅ Verified — boots `bootarm.efi` + `boot.wim` (`185 MB`) from FAT32 microSD |
| **Touchscreen (Synaptics `s5710`)** | `TouchDxe` (I2C0 `0x20`, `GPX1_6`, S2MPS11 `LDO24`/`LDO32`) | ✅ Verified — `EFI_ABSOLUTE_POINTER_PROTOCOL` + UEFI Setup touch gestures |
| **Hardware Buttons** | `KeypadDxe` (`GPX0_2/3/5`, `GPX2_2`) | ✅ Verified — VolUp / VolDown / Home / Power navigation in UEFI |
| **Live USB Debug & Log (`1209:0001`)** | `UsbFnDxe` (DWC3 `0x12000000`) + `UsbLogDxe` | ✅ Verified — live RAM log streaming, peek/poke/dump, reboot (`normal`/`recovery`/`download`), Shell keystrokes, FAT file transfer |
| **Power / Reset** | `ExynosResetLib` | ✅ Verified — PMU warm/recovery/download reboot; persistent `OS_LOG` at `0x9E000000` |
| **Windows 10 ARM32 (Build 16299)** | `windows/halextmct` + `windows/s5710` | ✅ 4-core WinPE desktop & `cmd.exe` live-verified; 6 Windows device drivers staged & under bring-up |

---

## Repository Layout

```text
.
├── Exynos5420Pkg/             # Standalone ARM32 EDK2 platform package (45/45 DSC/FDF parity)
│   ├── AcpiTables/            # FACP, CSRT (Exynos MCT HAL ext), DSDT (4x A15 + 7 SM-T805Y devices)
│   ├── Applications/          # BootArmTest diagnostic app
│   ├── Drivers/               # DwMmcHcDxe, KeypadDxe, MctTimerDxe, MpParkDxe, SimpleFbDxe, TouchDxe, UsbFnDxe, UsbLogDxe
│   ├── Include/               # ExynosLogRing.h (0x40F00000), ExynosOsLog.h (0x9E000000)
│   ├── Library/               # chagalllteLib, ExynosResetLib, MctTimerLib, MctRuntimeTimerLib, SerialPortLib
│   ├── Exynos5420Pkg.dec
│   ├── chagalllte.dsc
│   └── chagalllte.fdf
├── scripts/
│   ├── build_chagalllte.sh    # One-command ARM32 EDK2 build + boot.img packager
│   ├── pack_bootimg.py        # Standalone SM-T805Y boot.img packager (zImage sanitizer + SEANDROIDENFORCE)
│   ├── usbdbg.py              # Host USB debug client (ping/peek/poke/dump/reboot/volumes/pull/push/type/key)
│   ├── usblog.py              # Live UEFI RAM log streamer over USB 1209:0001
│   ├── extract_logs.py        # Unified UEFI + TWRP diagnostic bundle & screenshot collector
│   ├── extract_logs.ps1       # Windows PowerShell wrapper (auto-detects UEFI 1209:0001 or TWRP ADB)
│   └── fb2png.py              # Raw 2560x1600 BGRA framebuffer to PNG converter
├── windows/                   # Companion Windows 10 ARM32 patches & custom SM-T805Y drivers
│   ├── halextmct/             # Exynos 5420 MCT equality-comparator SMP fix patch
│   └── s5710/                 # Synaptics RMI4 s5710 KMDF HID touchscreen lower-filter driver
├── PORT.md                    # Complete engineering log (Findings 1–33)
└── scripts/ci-build-uefi.yml  # GitHub Actions CI template (copy to .github/workflows/ to enable)
```

---

## Building from Source (Linux / WSL2)

### Prerequisites (Ubuntu 24.04 / Debian)
```bash
sudo apt-get update
sudo apt-get install -y \
  build-essential uuid-dev iasl git nasm python3 \
  gcc-arm-linux-gnueabi binutils-arm-linux-gnueabi
```

### Build & Package
```bash
./scripts/build_chagalllte.sh DEBUG
```
This automatically:
1. Clones `tianocore/edk2` (`edk2-stable202408`) + required submodules into `~/edk2-chagalllte/edk2` (if not already present).
2. Compiles EDK2 `BaseTools`.
3. Builds `Exynos5420Pkg/chagalllte.dsc` (`-a ARM -t GCC5`).
4. Packages `output/chagalllte-uefi-boot.img` (~2.1 MiB, with 4 KB ARM32 zImage sanitizer stub + `SEANDROIDENFORCE` trailer).

---

## Flashing Safely (TWRP Recovery)

> [!CAUTION]
> Always back up your stock `BOOT` partition (`/dev/block/mmcblk0p9`) in TWRP before flashing, and verify the `BOOT` symlink and SHA-256 readback before rebooting!

```bash
# 1. Verify BOOT symlink points to /dev/block/mmcblk0p9
adb shell readlink -f /dev/block/platform/dw_mmc.0/by-name/BOOT

# 2. Backup stock boot partition
adb shell dd if=/dev/block/mmcblk0p9 of=/external_sd/stock-boot-backup.img bs=4096

# 3. Push, flash, and SHA-256 verify UEFI boot.img
adb push output/chagalllte-uefi-boot.img /tmp/uefi-boot.img
adb shell "dd if=/tmp/uefi-boot.img of=/dev/block/mmcblk0p9 bs=4096 conv=fsync && sync"
sha256sum output/chagalllte-uefi-boot.img
adb shell "head -c $(stat -c%s output/chagalllte-uefi-boot.img) /dev/block/mmcblk0p9 | sha256sum"

# 4. Reboot into UEFI
adb reboot
```

**Emergency Recovery:** Hold **VolDown + Power (8 s)** to force power off, then immediately hold **VolUp + Home + Power** to enter TWRP Recovery.

---

## Host USB Debugging (`1209:0001`)

While in UEFI (or UEFI Shell), the tablet exposes a custom USB device (`1209:0001`):
- **Interface 0 (`0x81`):** Live UEFI RAM log ring (`scripts/usblog.py`)
- **Interface 1 (`0x02`/`0x82`):** Live memory peek/poke/dump, reboot, UEFI Shell typing, FAT volume file push/pull (`scripts/usbdbg.py`)

```bash
python3 scripts/usbdbg.py ping
python3 scripts/usbdbg.py reboot recovery
python3 scripts/usbdbg.py type "acpiview -s DSDT" --enter
python3 scripts/extract_logs.py --out logs/capture
```

On Windows + WSL2, attach `1209:0001` with `usbipd-win` (or run `.\scripts\extract_logs.ps1` which handles `usbipd` attachment automatically).

---

## Windows 10 ARM32 Companion Notes

See [`windows/README.md`](windows/README.md) and [`PORT.md`](PORT.md) (Findings 22–33) for:
- **Exynos 5420 MCT Equality-Comparator SMP Fix** (`windows/halextmct/halextmct-smp-equality-fix.patch`): Why 4-core SMP Windows 10 ARM32 stalls after ~100 ticks on Exynos `MCT_G_COMP0` and how enforcing `>= 100 us` future lead time + post-`WSTAT` verification resolves it cleanly.
- **Synaptics RMI4 `s5710` HID Touch Driver** (`windows/s5710/`): 10-finger KMDF 1.13 HID lower filter for `ACPI\EXYN5020`.
- **Windows 10 16299 ARM32 Driver Linking & CATv2 SHA-256 Signing:** Exact `lld-link` flags (`/BASE:0x10000 /ALIGN:0x1000 /FILEALIGN:0x1000 /LARGEADDRESSAWARE /TSAWARE:NO /SUBSYSTEM:NATIVE,10.00`) required to avoid `CM_PROB_DRIVER_FAILED_LOAD` (`0xC0000018`).

---

## Credits & References
- [Tianocore EDK2](https://github.com/tianocore/edk2) (`edk2-stable202408`)
- [J0SH1X / Exynos5Pkg & ExynosNtHalExts & exynos5_woa_drivers](https://github.com/J0SH1X) — invaluable Exynos 5420 ARM32 Windows reference architecture (DWC3 USB log channel, ARM MP Parking Protocol, MCT HAL extension, and Exynos5 Windows drivers)
- Samsung Exynos 5420 / `chagalllte` LineageOS kernel & board definitions for verified GPIO, PMIC (`S2MPS11`), FIMD1, and Synaptics RMI4 wiring

## License
Released under the **BSD-2-Clause-Patent** license (matching EDK2). See [`LICENSE`](LICENSE).
