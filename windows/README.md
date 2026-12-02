# Windows 10 ARM32 Companion Patches & SM-T805Y Drivers

This directory contains SM-T805Y (`chagalllte`) specific Windows 10 ARM32 (Build 16299) companions kept strictly isolated from the standalone `Exynos5420Pkg` UEFI firmware tree.

## 1. `halextmct/` — Exynos 5420 MCT Equality-Comparator SMP Fix

- **Patch:** [`halextmct/halextmct-smp-equality-fix.patch`](halextmct/halextmct-smp-equality-fix.patch) (applies cleanly on [`J0SH1X/ExynosNtHalExts`](https://github.com/J0SH1X/ExynosNtHalExts)).
- **Root Cause:** Unlike the ARM Generic Timer (`>=`), Exynos 5420 `MCT_G_COMP0` fires only on **exact equality** (`G_CNT == G_COMP0`). During 4-core SMP bring-up, interrupt latency can exceed 1–9 timer periods, causing a fixed catch-up rule to program a compare value *in the past* — stalling the system tick forever.
- **Fix:** Enforces a minimum `100 us` (`2400` MCT ticks) future lead time in both `MctArmTimer` and `MctAcknowledgeInterrupt`, verifies `G_COMP0` after `WSTAT` settles, and adds a `VolUp + VolDown` (~2 s) DRAM-preserving warm-reset chord.

## 2. `s5710/` — Synaptics RMI4 `s5710` HID Touchscreen Driver (`ACPI\EXYN5020`)

- **Files:** [`s5710/s5710.c`](s5710/s5710.c), [`s5710/s5710.inf`](s5710/s5710.inf)
- **Architecture:** KMDF 1.13 HID lower filter under inbox `mshidkmdf.sys`:
  - Talks to Synaptics RMI4 `s5710` (`0x20`) over SPB `I2cSerialBus` (`\_SB.I2C0`, `exynosi2c.sys`).
  - Passive-level `GpioInt` ISR on `GPX1(6)` (`EINT14`, pin 86 on `\_SB.GPIO`, `exynosgpio.sys`).
  - Reports up to 10 simultaneous contacts (`2560×1600`, `227×142 mm`, `x_flip = TRUE`, `y_flip = TRUE`).
  - UEFI `TouchDxe` powers on `S2MPS11` `LDO24` (3.3 V) and `LDO32` (1.9 V) and leaves them active for Windows.

## 3. Windows 10 16299 ARM32 Cross-Link & CATv2 Signing Notes

When cross-linking ARM32 `.sys` drivers on Linux/WSL2 with `clang` + `lld-link` against WDK 10.0.19041 for **Windows 10 16299 ARM32**:

1. **Mandatory `lld-link` flags** (prevents `CM_PROB_DRIVER_FAILED_LOAD` / `0xC0000018` `STATUS_CONFLICTING_ADDRESSES`):
   ```sh
   lld-link /DRIVER /RELEASE /SUBSYSTEM:NATIVE,10.00 /OSVERSION:10.0 /MACHINE:ARM \
     /BASE:0x10000 /ALIGN:0x1000 /FILEALIGN:0x1000 /LARGEADDRESSAWARE /TSAWARE:NO \
     /DYNAMICBASE /NXCOMPAT /FIXED:NO /SECTION:INIT,d ...
   ```
   Also compile with `-falign-functions=16` so no ARM32 `IMAGE_REL_BASED_THUMB_MOV32` relocation crosses a 4 KB page boundary, and normalize WDK 19041's `IMAGE_LOAD_CONFIG_DIRECTORY32` size from `0xAC` to `0xA0` (matching Windows 10 16299).
2. **Test-signing certificate validity:** Backdate `notBefore` (e.g. `2020-01-01`) so `WinVerifyTrust` always accepts catalogs regardless of UEFI `VirtualRealTimeClockLib` build epoch.
3. **Catalog format:** Emit Windows 10 **CATv2 SHA-256** (`OID_CATALOG_LIST_MEMBER2 = 1.3.6.1.4.1.311.12.1.3` + `OID_SHA256 = 2.16.840.1.101.3.4.2.1`) and install the test root certificate in `HKLM\SOFTWARE\Microsoft\SystemCertificates\{ROOT,TrustedPublisher}`.
