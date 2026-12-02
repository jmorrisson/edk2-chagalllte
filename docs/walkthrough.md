# Architectural Walkthrough — SM-T805Y (`chagalllte`) EDK2 UEFI & Windows 10 ARM32

## 1. Boot Flow (S-Boot → EDK2 → Windows 10 ARM32)
1. **Samsung S-Boot** loads `/dev/block/mmcblk0p9` (`boot.img`, `2,103,312` B + `SEANDROIDENFORCE`) to `0x20008000` (with `r2` ATAGs/DTB) and jumps to the 4 KB ARM32 zImage stub (`scripts/pack_bootimg.py`).
2. **4 KB zImage Sanitizer (`+0x40..+0xAC`):** Switches to SVC mode with IRQ/FIQ masked, disables the Exynos `s3c2410-wdt` watchdog (`0x101D0000`), disables MMU/D-cache, invalidates TLB/BP/I-cache, enables CP10/CP11 + `FPEXC.EN` (VFPv4/NEON), and branches to `CHAGALLLTE_UEFI.fd` XIP at `0x20009000` (`ArmPlatformPrePiUniCore`).
3. **SEC / PrePi & Memory Map (`chagalllteLib` + `chagalllteMem.c`):** Maps `2.0 GiB` DRAM (`0x40000000–0xBFFFFFFF`), excludes TrustZone/TZASC holes (`0x60000000–0x603FFFFF` and `0x9F000000–0xBFFFFFFF`), and reserves persistent ring buffers (`LOG_RING` at `0x40F00000`, `OS_LOG` at `0x9E000000`, `MpParkDxe` uncached parking at `0x9E080000–0x9E084FFF`).
4. **DXE Phase (`Exynos5420Pkg`, 45 modules):**
   - `SimpleFbDxe`: Reuses S-Boot's active `2560×1600` 32-bpp FIMD1 framebuffer (`0x46000000`) with `TRIGCON` keep-alive.
   - `MctTimerDxe` + `MctRuntimeTimerLib`: Drives UEFI 10 ms ticks from Exynos 5420 24 MHz MCT (`0x101C0000`) while exposing a strictly virtualized, read-only `TimerLib` to `DXE_RUNTIME_DRIVER`s (avoiding `0x40F00000` / unmapped MMIO faults after `SetVirtualAddressMap`).
   - `MpParkDxe`: Powers on Cortex-A15 cores 1–3 via PMU (`0x10040000`) + `SYSRAM_NS` (`0x0207301C`), parks them in `Park.S` (`0x9E080000`) with 4 KiB uncached mailboxes (`0x9E081000..0x9E084FFF`), and installs dynamic 4-CPU `MADT` (`ParkingProtocolVersion = 1`).
   - `DwMmcHcDxe`, `TouchDxe`, `KeypadDxe`, `UsbFnDxe`, `UsbLogDxe`: Bring up eMMC (`dw_mmc0`), microSD (`dw_mmc2` + `S2MPS11` `LDO13`/`LDO19`), Synaptics `s5710` touch (`I2C0` `0x20` + `S2MPS11` `LDO24`/`LDO32`), GPIO keypad, and USB 3.0 DRD0 (`1209:0001`).
5. **BDS & Windows Boot (`startup.nsh` → `bootarm.efi`):**
   - `bootarm.efi` loads `ntoskrnl.exe`, `hal.dll`, and `halextmct.dll` (with our `>= 100 µs` equality-comparator fix for `MCT_G_COMP0`), calls `ExitBootServices` (leaving clocks/PMIC rails active and stopping DWC3 DMA cleanly), wakes cores 1–3 via `MpParkDxe` mailboxes, and boots **4-core Windows 10 ARM32 WinPE (Build 16299)**.

## 2. Windows 10 ARM32 Driver Stack
- **USB Debug (`exynosdwc3.sys`, `ACPI\EXYN5001`):** Takes over DWC3 (`0x12000000`, GSI 104), streams `OS_LOG` (`0x9E000000`) over bulk IN `0x81`, and serves `USBDBG_PING/READ/WRITE32/RESET` on `0x02/0x82`.
- **Storage (`exynosemmc.sys` `EXYN5007`, `exynossd.sys` `EXYN5017`):** Virtual Storport miniports using IDMAC with uncached bounce buffers; `exynosemmc` drives `dw_mmc0` (`15,028 MiB`), `exynossd` drives `dw_mmc2` (`59.5 GiB` microSD).
- **Input (`exynosgpio.sys` `EXYN5003`, `exynosi2c.sys` `EXYN5002`, `s5710.sys` `EXYN5020`, `exynosbtn.sys` `ACPI0011`):** `exynosgpio` exposes 11 GpioClx banks + Interrupt Combiner (`0x10440000`); `exynosi2c` exposes `I2C0` via SpbCx; `s5710` runs as a `mshidkmdf` lower filter delivering 10-finger HID reports; `exynosbtn` handles Power/Home/Vol+/Vol− as a `mshidkmdf` lower filter.
