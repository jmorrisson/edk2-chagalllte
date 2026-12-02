# Implementation Plan — SM-T805Y (`chagalllte`) Windows 10 ARM32 Bring-Up

## Goal
Complete all three Windows 10 ARM32 (Build 16299) driver stacks on the Samsung Galaxy Tab S 10.5 LTE (`SM-T805Y`, Exynos 5420) and keep `edk2-chagalllte` in sync on GitHub.

## Current State (Verified on Real Silicon)
- **UEFI Firmware:** Build 27 (`1f835bad...af6`) flashed & SHA-256 verified on `/dev/block/mmcblk0p9`.
  - 4-core Cortex-A15 SMP (`MpParkDxe`), 2560×1600 Super AMOLED GOP (`SimpleFbDxe`), 24 MHz MCT (`MctTimerDxe` + `MctRuntimeTimerLib`), eMMC/microSD (`DwMmcHcDxe`), Synaptics `s5710` touch (`TouchDxe`), `UsbFnDxe`/`UsbLogDxe` (`1209:0001`), and `ACPI 6.0` tables (`FACP`, `CSRT`, `DSDT`, dynamic `MADT`).
- **Live-Verified Windows 10 ARM32 Drivers (6/6 loaded & running):**
  1. `exynosdwc3.sys` (`ACPI\EXYN5001`) — Live Windows USB log & debug (`1209:0001`, serial `SM-T805Y`, `USBDBG_READ`/`WRITE32` including remote PMU recovery reboot).
  2. `exynosgpio.sys` (`ACPI\EXYN5003`) — GpioClx + Interrupt Combiner (`11` banks).
  3. `exynosi2c.sys` (`ACPI\EXYN5002`) — SpbCx S3C `I2C0` @ `0x12C60000` (`100 kHz`).
  4. `s5710.sys` (`ACPI\EXYN5020`) — Custom Synaptics RMI4 `s5710` 10-finger HID touchscreen lower filter (`2560×1600`, `GPX1(6)` `GpioInt`, live touch verified).
  5. `exynossd.sys` (`ACPI\EXYN5017`) — microSD Storport (`dw_mmc2`, `124,735,488` blocks, 4-bit @ 50 MHz).
  6. `exynosemmc.sys` (`ACPI\EXYN5007`) — Internal eMMC Storport (`dw_mmc0`, `30,777,344` blocks, 8-bit).

## Remaining Steps
1. **Charge Tablet Battery** (was `3%` / `3.713 V` in TWRP) on wall charger to `>= 15–20%`.
2. **Deploy & Verify `exynosbtn.sys` (Hardware Buttons):**
   - `exynosbtn.sys` (`34,320` B) is already built, linked with Win10 ARM32 PE flags (`/SECTION:INIT,erd`), CATv2 SHA-256 signed, and staged in `output\winpe-arm32-media\sources\boot.wim` (`SHA-256: 84bac0e8...fc4be43`) matching `ACPI\ACPI0011` + `ACPI\PNP0C40`.
   - Push `boot.wim` to `/external_sd/sources/boot.wim` in TWRP (SHA-256 verified), reboot into Windows 10 ARM32, and verify `exynosgpio` enables `GPX2(2)` (Power), `GPX0(5)` (Home/Win), `GPX0(2)` (Vol+), and `GPX0(3)` (Vol−), and that button presses trigger live HID events.
3. **Final Verification & Repo Sync:**
   - Capture clean native 2560×1600 Windows desktop screenshot via USB (`1209:0001`).
   - Update `PORT.md` with final button verification and sync Build 27 `Dsdt.asl` + `PORT.md` + `docs/` to `jmorrisson/edk2-chagalllte`.
