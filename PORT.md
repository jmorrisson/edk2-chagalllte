# Exynos 5420 (`SM-T805Y` / `chagalllte`) EDK2 ARM32 UEFI Porting Log

This log records every verified hardware, bootloader, memory-map, driver, and build-pipeline finding for the standalone ARM32 EDK2 UEFI port (`Exynos5420Pkg`) on the Samsung Galaxy Tab S 10.5 LTE (`SM-T805Y`, codename `chagalllte`).

---

## Findings Log

### Finding 1: Boot Image Format, Partition Size, and Samsung `SEANDROIDENFORCE` Trailer
- **Sources:**
  - `android_device_samsung_chagalllte-lineage-24.0-20261128/BoardConfig.mk`
  - `android_device_samsung_universal5420-common-lineage-24.0-20261128/BoardConfigCommon.mk`
  - `android_hardware_samsung-lineage-24.0-20261128/mkbootimg.mk`
- **Verified Details:**
  - Target architecture: `arm` (`armv7-a-neon`, `armeabi-v7a`, runtime `cortex-a15`).
  - Bootloader board name: `universal5420` (`exynos5420`, Linux 3.4 board-file platform — **no** separated DTB / `dt.img`).
  - `BOARD_KERNEL_BASE := 0x10000000`
  - `BOARD_KERNEL_PAGESIZE := 2048`
  - `BOARD_KERNEL_IMAGE_NAME := zImage`
  - `BOARD_BOOTIMAGE_PARTITION_SIZE := 8388608` (8 MiB hard upper limit for `boot.img`).
  - **Samsung Trailer Requirement:** `hardware/samsung/mkbootimg.mk` appends the 16-byte raw ASCII string `SEANDROIDENFORCE` (no trailing newline) to the end of `boot.img` after `mkbootimg`. Our packaging script MUST append `SEANDROIDENFORCE` and verify final image size `<= 8,388,608` bytes.
  - Note: S-Boot ignores the cmdline inside `boot.img` and supplies its own kernel cmdline/ATAGS.
  - Storage paths from `fstab.universal5420`:
    - Internal eMMC: `/dev/block/platform/dw_mmc.0/by-name/{BOOT,RECOVERY,SYSTEM,CACHE,USERDATA,EFS,PERSDATA,OTA}`
    - External microSD: `/devices/platform/dw_mmc.2/mmc_host/mmc*`

---

### Finding 2: Live Device Telemetry (`SM-T805Y`, S-Boot `T805YDOU1CVG1`, ADB Root in Recovery)
- **Source:** Live ADB capture from connected `SM-T805Y` (`chagalllte`, serial `33003e32a7c46251`, hw_rev `7`).
- **Verified `/proc/cmdline` excerpts:**
  - `console=ttySAC2,115200n8 androidboot.console=ttySAC2`
  - `androidboot.hardware=universal5420 androidboot.bootdevice=dw_mmc.0 androidboot.baseband=mdm`
  - `androidboot.bootloader=T805YDOU1CVG1 androidboot.hw_rev=7`
  - `sec_log=0x200000@0x26000000 sec_tima_log=0x200000@0x26202000 sec_avc_log=0x40000@0x26404000`
  - `s3cfb.bootloaderfb=0x67000000 lcdtype=5410823`
- **Verified `/proc/cpuinfo`:**
  - `ARMv7 Processor rev 3 (v7l)` — `CPU implementer 0x41`, `CPU variant 0x2`, `CPU part 0xc0f` (Cortex-A15 r2p3), `CPU architecture 7`, features `vfp edsp neon vfpv3 tls vfpv4 idiva idivt`.
- **Verified `/proc/iomem`:**
  - `20000000-df9fffff : System RAM` (`EXYNOS5420_PA_SDRAM = 0x20000000`, stops at `0xDFA00000` TrustZone boundary)
  - `12200000-12201fff : dw_mmc.0` (eMMC, GIC IRQ 107)
  - `12210000-12211fff : dw_mmc.1` (SDIO Wi-Fi, GIC IRQ 108)
  - `12220000-12221fff : dw_mmc.2` (microSD, GIC IRQ 109)
  - `12c20000-12c200ff : exynos4210-uart.2` (`ttySAC2`)
  - `14400000-1443ffff : exynos5-fb.1` (FIMD1), `14500000-14507fff : s5p-mipi-dsim.1`, `145a0000-145a007f : s5p-mic`
  - `67000000-67f9ffff : exynos5-fb.1` (16,384,000 bytes = `2560 * 1600 * 4`)
- **Verified `/sys/class/graphics/fb0/*`:**
  - `modes = U:2560x1600p-60`, `bits_per_pixel = 32`, `stride = 10240` (`2560 * 4` bytes).
- **Verified eMMC Partition Layout (`dw_mmc.0/by-name`):**
  - `BOOT -> /dev/block/mmcblk0p9` (8,192 KB = 8 MiB)
  - `RECOVERY -> /dev/block/mmcblk0p10` (10,240 KB = 10 MiB)

---

### Finding 3: CRITICAL — S-Boot `T805YDOU1CVG1` Actual Kernel Load & Jump Address (`0x20008000` vs `0x10008000`)
- **Source:** Live `BOOT` partition header (`mmcblk0p9`) + disassembly of live S-Boot binary (`mmcblk0boot0`, linked at `0x23E00000`, file offset `0x7C00`) + `arch/arm/mach-exynos/include/mach/map.h` & `Kconfig`.
- **Critical Hardware Discovery:**
  1. Although the Android `boot.img` header on `SM-T805Y` stores `kernel_addr = 0x10008000` (`--base 0x10000000 --kernel_offset 0x00008000 --ramdisk_offset 0x01000000 --tags_offset 0x00000100 --pagesize 2048`), on Exynos 5420 **`0x10000000`–`0x1FFFFFFF` is SFR/MMIO register space** (CHIPID/CMU/PMU), **NOT DRAM**. Physical DRAM (`EXYNOS5420_PA_SDRAM` / `CONFIG_EXYNOS_MEM_BASE`) begins at **`0x20000000`**.
  2. Direct disassembly of S-Boot `T805YDOU1CVG1` proves S-Boot **ignores** `boot_img_hdr.kernel_addr` and hardcodes physical DRAM addresses:
     - `VA 0x23E0586C` / `0x23E05954`: loads `boot.img` starting at **`0x20007800`** (2048-byte Android boot header occupies `0x20007800`–`0x20007FFF`; kernel payload begins directly at **`0x20008000`**).
     - `VA 0x23E05964`: copies ramdisk (if present) to **`0x22000000`**.
     - `VA 0x23E05608`–`0x23E05684`: loads `*(uint32_t *)0x23E54438` = **`0x20008000`**, prints `"Starting kernel at 0x20008000..."`, sets `r0 = 0`, `r1 = mach_type`, `r2 = ATAGS`, and executes `LDR pc, [r11, #0]` -> jumps directly to **`0x20008000`**!
  3. **XIP EDK2 Consequence:** Because EDK2 `PrePi` is Execute-In-Place (XIP), linking `CHAGALLLTE_UEFI.fd` at `0x10008000` / `0x10008040` would cause an immediate abort into CMU MMIO space on the first absolute branch!
  4. **Verified Solution:**
     - Prepend a **4 KB (`0x1000`-byte) ARM32 Linux `zImage` header stub** before `CHAGALLLTE_UEFI.fd` (matching the live `SM-T805Y` `zImage` layout: 8 × `0xE1A00000` NOPs at `0x00`–`0x1C`, `0xEA0003F6` (`b +0xFE0` -> lands at `+0x1000`) at `0x20`, magic `0x016F2818` at `0x24`, `_start = 0x00000000` at `0x28`, `_end = 0x1000 + len(FD)` at `0x2C`, zero-padded to `0x1000`).
     - Link `CHAGALLLTE_UEFI.fd` at 4 KB-aligned **`PcdFdBaseAddress = 0x20009000`** (`BaseAddress = 0x20009000`, `Size = 0x00200000`, `BlockSize = 0x00001000`). When S-Boot loads the kernel payload at `0x20008000`, the stub sits at `0x20008000`–`0x20008FFF` and jumps cleanly to `PrePi` at **`0x20009000`**.
     - Retain `--base 0x10000000 --kernel_offset 0x00008000 --ramdisk_offset 0x01000000 --tags_offset 0x00000100 --pagesize 2048` in `mkbootimg` to match the stock `SM-T805Y` `BOOT` header, and append `SEANDROIDENFORCE`.

---

### Finding 4: Timer Architecture (MCT `0x101C0000` + 24 MHz Crystal -> ARM Generic Timer)
- **Sources:** `arch/arm/mach-exynos/mach-universal5420.c`, `arch/arm/mach-exynos/mct.c`, `arch/arm/mach-exynos/include/mach/regs-mct.h`, S-Boot scan.
- **Verified Details:**
  - Board reference crystal: `clk_xxti.rate = 24000000` (24 MHz).
  - Exynos 5420 Cortex-A15 ARMv7 Architected Generic Timer (`CNTPCT`/`CNTVCT`) is clocked directly by the MCT global counter (`0x101C0000`).
  - S-Boot does **not** write `CNTFRQ` in NS world; `ArmPlatformInitialize()` must ensure `MCT_G_TCON` (`0x101C0240`) has `MCT_G_TCON_START` (`BIT8`, `0x100`) set (polling `MCT_G_WSTAT` at `0x101C024C` `BIT16` and clearing it), and `chagalllte.dsc` must explicitly set `gArmTokenSpaceGuid.PcdArmArchTimerFreqInHz|24000000` so `ArmGenericTimerCounterLib` and `ArmPkg/Drivers/TimerDxe/TimerDxe.inf` operate reliably without relying on Secure-world `CNTFRQ`.
  - GIC-400 addresses verified in `map.h`: `EXYNOS5_PA_GIC_DIST = 0x10481000`, `EXYNOS5_PA_GIC_CPU = 0x10482000`.

---

### Finding 5: Physical Keypad GPIOs, UART2, and DWMMC Hardware Verification
- **Sources:** `arch/arm/mach-exynos/board-chagall-input.c`, `arch/arm/mach-exynos/include/mach/gpio-chagall-3g-rev00.h`, `drivers/gpio/gpio-samsung.c`, `arch/arm/mach-exynos/board-universal5420-mmc.c`, `drivers/mmc/host/dw_mmc.h`, `arch/arm/plat-samsung/include/plat/regs-serial.h`.
- **Keypad GPIOs (all Active-Low, Wake-up GPIO base `0x13400000`, `GPX0DAT = 0x13400C04`, `GPX2DAT = 0x13400C44`):**
  - `GPIO_VOL_UP` = `EXYNOS5420_GPX0(2)` -> `0x13400C04` bit 2 -> `SCAN_UP`
  - `GPIO_VOL_DOWN` = `EXYNOS5420_GPX0(3)` -> `0x13400C04` bit 3 -> `SCAN_DOWN`
  - `GPIO_HOME_KEY` = `EXYNOS5420_GPX0(5)` -> `0x13400C04` bit 5 -> `CHAR_CARRIAGE_RETURN`
  - `GPIO_nPOWER` = `EXYNOS5420_GPX2(2)` -> `0x13400C44` bit 2 -> `SCAN_ESC`
- **UART2 (`ttySAC2`, `0x12C20000`):**
  - Verified active in S-Boot (`MOVT r3, #0x12C2`).
  - Offsets: `ULCON = +0x00`, `UCON = +0x04`, `UFCON = +0x08`, `UTRSTAT = +0x10` (bit 0 = RX ready, bit 1 = TX buffer empty, bit 2 = TX shifter empty), `UFSTAT = +0x18`, `UTXH = +0x20`, `URXH = +0x24`.
- **DWMMC (`dw_mmc.0` @ `0x12200000` eMMC, `dw_mmc.2` @ `0x12220000` microSD):**
  - `DATA_240A_OFFSET = 0x200` (FIFO data register is at `+0x200`, NOT `+0x100`).
  - `fifo_depth = 0x40` (64 × 32-bit words).
  - `dw_mmc.0` (eMMC): permanent (`DW_MCI_CD_PERMANENT`), `bus_hz = 166.5 MHz` (`666 MHz / 4`), 8-bit capable, `CMD6` (`SWITCH`) has **no data phase**.
  - `dw_mmc.2` (microSD): uses external GPIO card detect (`DW_MCI_CD_GPIO`: `GPIO_T_FLASH_DETECT = EXYNOS5420_GPX2(4)`, active-low at `0x13400C44` bit 4) in addition to `CDETECT` (`+0x050`), with SD slot power controlled by `GPIO_TF_EN = EXYNOS5420_GPY2(0)`. `CMD6` on SD **does** have a 64-byte data phase (`CMD_DATA_EXP`).

---

### Finding 6: MicroSD (`dw_mmc.2`) Card-Detect Polarity & Package Verification
- **Sources:** `arch/arm/mach-exynos/board-universal5420-mmc.c` lines 373–620.
- **Verified Details:**
  - `dw_mmc.2` uses `cd_type = DW_MCI_CD_GPIO` (`exynos_dwmci2_get_cd` reads `GPIO_T_FLASH_DETECT = EXYNOS5420_GPX2(4)` at `0x13400C44` bit 4, active-low: `0` = card present, `1` = card absent).
  - Power rail enable is `GPIO_TF_EN = EXYNOS5420_GPY2(0)` (output high = ON, low = OFF; S-Boot leaves rails initialized).
  - Updated `DwMmcIsCardPresent()` in `Exynos5420Pkg/Drivers/DwMmcHcDxe/DwMmcHcDxe.c` to read `GPX2_4` directly for `dw_mmc.2` so an unconnected internal `CDETECT` pin cannot trigger false-positive card presence.
  - **Storage safety note:** `DwMmcHcDxe` only mounts existing FAT32/GPT partitions (`FS0:`, `FS1:`) read/write on demand and never formats or modifies the microSD card.
- **Package & Pipeline Status:**
  - Full standalone `Exynos5420Pkg` created with exact directory layout (`.dec`, `.dsc`, `.fdf`, `chagalllteLib`, `SerialPortLib`, `SimpleFbDxe`, `KeypadDxe`, `DwMmcHcDxe`) — zero external repo dependencies and strictly ARM32 (`-march=armv7-a -mcpu=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=softfp`).
  - Standalone Python packager (`scripts/pack_bootimg.py`) + Linux/WSL build script (`scripts/build_chagalllte.sh`) created to wrap `CHAGALLLTE_UEFI.fd` (`XIP @ 0x20009000`) with the 4 KB ARM32 `zImage` stub (`0x20008000` -> `b 0x20009000`), `SM-T805Y` Android v0 `boot.img` offsets, `SEANDROIDENFORCE` trailer, and 8 MiB size guard.

---

### Finding 7: `pack_bootimg.py` Byte-Level Verification & Host Build Environment
- **Verified in WSL2 (`Ubuntu-24.04`):**
  - `scripts/pack_bootimg.py` self-tested cleanly with `python3`.
  - Generated Android v0 boot header (`ANDROID!`, `kernel_addr=0x10008000`, `ramdisk_addr=0x11000000`, `tags_addr=0x10000100`, `page_size=2048`), page-1 ARM32 `zImage` stub (8 × `0xE1A00000` NOPs, `0xEA0003F6` branch to `+0x1000`, magic `0x016F2818`, `_start=0`, `_end=0x1000+len(FD)`), and trailing `SEANDROIDENFORCE` match the live `SM-T805Y` `BOOT` partition (`mmcblk0p9`) byte-for-byte.
  - Audited `Exynos5420Pkg/` tree: exact 15-file layout matching specification, **zero** `AARCH64` references, zero external Exynos repo dependencies.
  - Host WSL2 (`Ubuntu-24.04`) already has `gcc`, `make`, `python3`, and `git`; ready to install `gcc-arm-linux-gnueabi`, `iasl`, `nasm`, `uuid-dev`, clone upstream `edk2`, and run `scripts/build_chagalllte.sh` on request.

### Finding 8: Agent Execution Checklist Verification (4/4 Passed)
- **Check 1 (XIP Base Address & zImage Stub Alignment):**
  - `chagalllte.dsc` `PcdFdBaseAddress` = `0x20009000`
  - `chagalllte.fdf` `BaseAddress` = `0x20009000`
  - `scripts/pack_bootimg.py` `ZIMAGE_STUB_SIZE` = `0x1000`, branch at `+0x20` = `0xEA0003F6` (`0x20 + 8 + 0x3F6 * 4 = 0x1000`).
  - Matches live S-Boot `T805YDOU1CVG1` physical RAM kernel load/jump address (`0x20008000` + `0x1000` = `0x20009000`), avoiding the `0x10008000` CMU/PMU MMIO trap while keeping `boot.img` header `--base 0x10000000 --kernel_offset 0x00008000`.
- **Check 2 (MMIO Device Mappings in `chagalllteMem.c`):**
  - All 7 MMIO bases (`0x02020000`, `0x10000000`, `0x10480000`, `0x10D20000`, `0x12200000`, `0x13400000`, `0x14400000`) verified present and mapped as `ARM_MEMORY_REGION_ATTRIBUTE_DEVICE` (7/7).
- **Check 3 (`.dsc` vs `.fdf` Component Parity):**
  - 34/34 INFs in `[Components.common]` of `chagalllte.dsc` match `[FV.FVMAIN]` + `[FV.FVMAIN_COMPACT]` in `chagalllte.fdf` with 0 discrepancies.
- **Check 4 (GUID Format & Uniqueness + `.dec` Hygiene):**
  - All 13 custom/platform GUIDs across `.dec`, `.dsc`, `.fdf`, `.inf`, and `.c` files verified valid RFC 4122 hex format and 100% unique (0 invalid, 0 duplicates).
  - Removed unused `[Includes.common] Include` from `Exynos5420Pkg.dec` to prevent EDK2 `build` missing-directory warnings.

### Finding 9: Investigation of `sonic011gamer/edk2-exynos` & Applied Port Improvements
- **Source:** `https://github.com/sonic011gamer/edk2-exynos` (inspected in scratch; zero dependencies added to `Exynos5420Pkg`).
- **Architecture Comparison:**
  - `sonic011gamer/edk2-exynos` targets 64-bit `AARCH64` Exynos SoCs (`exynos7420`, `exynos7885`, `exynos9820`, `exynos990`) and depends on external forks (`Common/edk2`, `Common/edk2-platforms`, `SimpleInit`, `BootShim.S`). None of its AArch64 assembly or external repos are used in our strictly 32-bit `ARM` standalone `Exynos5420Pkg`.
- **Battle-Tested Exynos S-Boot Lessons Applied to `Exynos5420Pkg`:**
  1. **`DxePcdLib` + `MdeModulePkg/Universal/PCD/Dxe/Pcd.inf`:** `ExynosCommonDsc.inc` highlighted that `VariableRuntimeDxe`, `HiiDatabaseDxe`, and `UiApp` rely on dynamic PCDs (`[PcdsDynamicDefault.common]`). Switched default `PcdLib` to `DxePcdLib` (keeping `BasePcdLibNull` for `SEC`, `DxeMain.inf`, and `Pcd.inf`) and added `Pcd.inf` to both `chagalllte.dsc` (`[Components.common]`) and `chagalllte.fdf` (`APRIORI DXE` + `[FV.FVMAIN]`, now 35/35 parity).
  2. **ARM32 GCC5 Compiler Intrinsics & Page Alignment:** Added `NULL|ArmPkg/Library/CompilerIntrinsicsLib/CompilerIntrinsicsLib.inf` and `NULL|MdePkg/Library/BaseStackCheckLib/BaseStackCheckLib.inf` (required so GCC5 ARM32 `__aeabi_*` calls link cleanly), `ArmGicArchSecLib` for `SEC`, and `-z common-page-size=0x1000` `DLINK_FLAGS`.
  3. **BDS Reboot Loop & Early Keypad Connection Guards:** Added `PcdResetOnMemoryTypeInformationChange|FALSE` (prevents infinite reset loop on first boot with emulated NV vars), `PcdConInConnectOnDemand|FALSE` (connects `KeypadDxe` immediately so buttons interrupt autoboot), `PcdCpuDxeProduceDebugSupport|FALSE`, and `PcdDefaultTerminalType|4` (`TTYTERM`).
  4. **Samsung TrustZone Generic Timer Workaround (`USE_PHYSICAL_TIMER = FALSE` / `BROKEN_CNTFRQ`):** `exynos7420` switches to `ArmGenericTimerVirtCounterLib` (`CNTVCT`, PPI 27) because Samsung TrustZone leaves NS-PL1 virtual timer accessible even when physical timer/CNTFRQ is restricted. Switched `chagalllte.dsc` to `ArmGenericTimerVirtCounterLib`. *(Note for hardware bring-up: if live `CNTFRQ` reads `0` on `SM-T805Y`, upstream `ArmArchTimerLib` will need a small `PcdArmArchTimerFreqInHz` fallback just like `edk2-exynos`'s `ArmArchTimerLib.c`!)*
  5. **Early Watchdog Disable (`0x101D0000` `s3c2410-wdt`):** Added `Exynos5420DisableWatchdog()` in `chagalllteLib.c` (`WTCON &= ~(BIT5 | BIT2 | BIT0)`, verified in `plat/regs-watchdog.h`) so S-Boot's `sec_watchdog.sec_pet=5` cannot trigger spontaneous resets during UEFI boot/shell.
  6. **Coherent `SimpleFbDxe` Blt:** Wrapped `SimpleFbBlt()` in `TPL_NOTIFY` and added targeted `WriteBackDataCacheRange()` on modified scanlines (plus full clean on init/`SetMode`) so FIMD1 DMA always sees coherent pixels.
  7. **Reference Hardware Registers Recorded for Future Features:**
     - Exynos 5420 PMU Cold Reset: `EXYNOS_SWRESET = 0x10040400` (write `1`).
     - Exynos 5420 PMU Power Off: `EXYNOS_PS_HOLD_CONTROL = 0x1004330C` (clear `BIT8`).
     - Bring-up Debugging Tip: `edk2-exynos` uses a `FrameBufferSerialPortLib` to render `DEBUG()` logs directly onto the screen when no UART2 619kΩ JIG cable is connected; we can toggle an optional FB mirror later if needed during first-boot bring-up.

### Finding 10: Evaluation of `sc-ah/android_kernel_samsung_exynos7870` (Not Compatible)
- **Source:** `https://github.com/sc-ah/android_kernel_samsung_exynos7870` (fork of `followmsi/android_kernel_samsung_exynos7870`, branch `12`).
- **Assessment:** **Cannot be added to `Exynos5420Pkg`.**
  - It is a **Linux Android kernel** (not EDK2 UEFI firmware) targeting the **64-bit AArch64 Exynos 7870** (Cortex-A53), completely incompatible with 32-bit ARMv7-A **Exynos 5420** (Cortex-A15).
  - Its 4 custom commits (`fd31d3e9`–`09def851`) apply `exynos-kvm-patch` (`init/vmm.elf`, `arch/arm64/kvm/hyp-init.S`), an AArch64 EL2/KVM hook specific to Exynos 7870's Samsung VMM/RKP hypervisor.
  - Including it would violate our strict ARM32 architecture and zero-external-dependency constraints. Any Linux kernel later chainloaded by our UEFI must target **ARM32 Exynos 5420** (`chagalllte`).

### Finding 11: Deep Research of `J0SH1X/Exynos5Pkg` (Real-Silicon ARM32 Exynos 5420 Reference) & Upgrades Applied
- **Source:** `https://github.com/J0SH1X/Exynos5Pkg` — a real-silicon-verified ARM32 EDK2 UEFI port for the sibling `universal5420` tablet (**Samsung Galaxy Tab Pro 12.2 WiFi, `v1awifi`**, identical Exynos 5420 SoC, FIMD1 `2560x1600`, `0x20000000` DRAM base, `GPX0_2/3/5` + `GPX2_2` buttons, `dw_mmc.0` eMMC, `dw_mmc.2` microSD, `UART2 @ 0x12C20000`, `MCT @ 0x101C0000`, `GIC-400 @ 0x10481000/0x10482000`).
- **Critical Real-Silicon Exynos 5420 Traps Discovered & Fixed in `Exynos5420Pkg`:**
  1. **Primary-Core `WFE` Hang (`ArmPlatformIsPrimaryCore`):** Samsung S-Boot enters the payload on a single active CPU whose MPIDR is often LITTLE cluster `L0` (`Aff1=1, Aff0=0`, also observed in our live `SM-T805Y` `dmesg`), NOT `0x0000`. Upstream `PeiUniCore` parks any non-primary core in `WFE`, permanently hanging boot. Fixed `ArmPlatformIsPrimaryCore` in `Exynos5420Pkg/Library/chagalllteLib/ArmPlatformHelper.S` to unconditionally return `1`.
  2. **Exynos 5420 Hardware MCT Timer (`MctTimerLib` + `MctTimerDxe`):** Real Exynos 5420 silicon does not use ARM Generic Timer (`CNTFRQ == 0` under S-Boot/TrustZone; zero `arch_timer` entries in live `SM-T805Y` `/proc/interrupts`). Implemented standalone 24 MHz **`MctTimerLib`** (`0x101C0000` `G_CNT_L/U`) and **`MctTimerDxe`** (`G_COMP0` -> Interrupt Combiner `0x10440000` group 23 bit 3 -> **GIC SPI 23 = INTID 55**, confirmed by live `SM-T805Y` `/proc/interrupts` line `443: combiner mct_comp_irq`), including the Exynos double-write `MCT_G_INT_CSTAT` clear quirk. Replaced `ArmArchTimerLib` and `ArmPkg/Drivers/TimerDxe` in `chagalllte.dsc` & `chagalllte.fdf`.
  3. **Exynos 5420 `dw_mmc.0` (eMMC) Silicon Errata (`DwMmcHcDxe.c`):**
     - **eMMCP SMU Bypass (verified in `SM-T805Y` `arch/arm/mach-exynos/dev-dwmci.c`):** Channel 0 has a Security Management Unit (`MPSBEGIN0=0x1200`, `MPSEND0=0x1204`, `MPSCTRL0=0x120C`) that blocks eMMC transfers unless put in bypass (`MPSBEGIN0=0`, `MPSEND0=0xFFFFFFFF`, `MPSCTRL0=0xF1`).
     - **Leftover S-Boot `UHS_REG` DDR Bit:** S-Boot leaves `UHS_REG (+0x74)` DDR bit (`BIT16`) set, surviving controller reset and corrupting 4/8-bit SDR reads. `DwMmcHcDxe` now clears `UHS_REG = 0` and writes `CLKSEL = 0x03040000` on reset.
     - **Channel 0 CPU PIO Hardware Limitation:** On Exynos 5420 channel 0, CPU FIFO reads never pop the FIFO (`TBBCNT` stays 0); `DwMmcHcDxe` now uses **32-bit IDMAC bounce-buffer DMA** (with `InvalidateDataCacheRange`/`WriteBackDataCacheRange`) on `dw_mmc.0` (eMMC) while preserving CPU PIO (`+0x200`) on `dw_mmc.2` (microSD), plus `CTRL_INT_ENABLE` (`BIT4`) with `INTMASK=0`.
  4. **Runtime-Safe PMU Reset & Shutdown (`ExynosResetLib`):** Implemented `Exynos5420Pkg/Library/ExynosResetLib/` using Exynos 5420 PMU (`0x10040000`, `SWRESET +0x400`, `INFORM2 +0x808`, `INFORM3 +0x80C` for `download`/`recovery` reboot modes, `PS_HOLD +0x330C` bit 8 power-off, and `SetVirtualAddressMap` pointer conversion).
  5. **PrePi LZMA Pool Size & Clean HOB Carving:** Increased `PcdSystemMemoryUefiRegionSize` from 32 MB to **64 MB (`0x04000000`)** to prevent `DecompressFirstFv()` `EFI_OUT_OF_RESOURCES`, and added `CarveReservedRange()` in `chagalllteMem.c` so `0x26000000`–`0x264FFFFF` (`sec_log`/`TIMA`) is cleanly split out of `EFI_RESOURCE_SYSTEM_MEMORY`.
  6. **Early ARM32 CPU/Watchdog/MMU/Cache Sanitizer in 4 KB `zImage` Stub (`scripts/pack_bootimg.py`):** Embedded a 20-instruction ARM32 sanitizer at `+0x40` inside our 4 KB stub (SVC mode, IRQ/FIQ masked, `s3c2410-wdt` `0x101D0000` stopped, MMU/D-cache/Alignment/HighVectors/TRE/AFE disabled, I-cache + branch prediction enabled, `TLBIALL`/`BPIALL`/`ICIALLU` + `DSB`/`ISB`), branching cleanly to `+0x1000` (`0x20009000`) while preserving `r1`/`r2`.
- **Additional Reference Assets Noted in `J0SH1X/Exynos5Pkg` for Future Milestones:**
  - Runtime FIMD1 window auto-discovery (`FrameBufferConfigLib.c`)
  - DWC3 USB device-mode boot-log streaming (`UsbFnDxe` + `UsbLogDxe` + `Tools/usblog.py` over `0x12000000`)
  - SMP core parking (`MpParkDxe`), ACPI tables (FADT/MADT/CSRT/DSDT), and touchscreen (`TouchDxe`, Note: `SM-T805Y` uses Synaptics DSX RMI4 at I2C0 `0x20`, GPX1_6 INT — already verified in `board-chagall-input.c`).
- **Post-Upgrade 4-Point Checklist:** 4/4 PASS (`DSC/FDF = 0x20009000`, 7/7 MMIO `DEVICE`, 35/35 DSC/FDF INFs, 16 unique valid GUIDs, zero `AARCH64`).


### Finding 12: Switched Debug Logging from UART2 JIG Cable to Live USB3.0 DRD0 (`UsbFnDxe` + `UsbLogDxe`)
- **Hardware Verification on `SM-T805Y` (`chagalllte`):**
  - Confirmed in `lineageos_chagalllte_defconfig`, `board-universal5420-usb.c`, `setup-usb-phy.c`, `drivers/usb/dwc3/exynos-drd.c`, live `/proc/iomem`, and live `/proc/interrupts`:
    - **USB3.0 DRD0 Controller (Synopsys DWC3):** `0x12000000` (`exynos-dwc3.0` / `exynos-ss-udc.0`, High-Speed USB 2.0 peripheral mode).
    - **USB3.0 DRD0 PHY:** `0x12100000` (`PMU_USBDEV_PHY_CONTROL = 0x10040704`, CMU `0x10010000` FSYS clocks, 24 MHz `XusbXTI` reference).
    - **PHY Tuning (`CONFIG_CHAGALL` verified verbatim in kernel):** `PHY_PARAM0 = 0x24d4e6e4`, `PHY_PARAM1 = 0x03fff020`, `SQRXTUNE = 0x3` (0%), `TXVREFTUNE = 0xB` (+10%), `LOW_VBOOST` quirk enabled (`CR 0x15 = 0xA409`, `CR 0x12 = 0x8000`, `CR 0x1006 = 0xC80` rx eq 4).
    - **Interrupt:** `EXYNOS5_IRQ_USB3_DRD0` = SPI 72 -> **GIC INTID `104`** (live `/proc/interrupts`: `104: xhci_hcd:usb2, exynos-ss-udc.0`).
- **Firmware Implementation in `Exynos5420Pkg` (100% self-contained against upstream `edk2`):**
  1. **1 MiB Boot Log Ring (`Exynos5420Pkg/Include/ExynosLogRing.h`):** Fixed ring buffer at `0x40F00000` (`LOG_RING_SIZE = 0x100000`, magic `'LOGR'`). Initialized early in `chagalllteLib.c` (`LogRingReset()`) and carved out as `EfiReservedMemoryType` in `chagalllteMem.c`.
  2. **USB Log Ring `SerialPortLib` (`Exynos5420Pkg/Library/SerialPortLib/SerialPortLib.c`):** Routes every `DEBUG()` and serial write from PrePi onwards into `LogRingAppend()`. UART2 mirroring is disabled by default (`#define EXYNOS5420_UART2_MIRROR 0`) — no 619kΩ JIG cable required.
  3. **MMU Device Mapping (`chagalllteMem.c`):** Added `EXYNOS5420_USB_DRD0_BASE = 0x12000000` (`Size = 0x00200000`, covering DWC3 `0x12000000` and PHY `0x12100000`) as `ARM_MEMORY_REGION_ATTRIBUTE_DEVICE`.
  4. **DWC3 Peripheral Driver (`Exynos5420Pkg/Drivers/UsbFnDxe/`):** Implements `EFI_USBFN_IO_PROTOCOL` on DRD0 (`0x12000000` / PHY `0x12100000` / GIC INTID `104`), interrupt-driven with DMA bounce buffers, clean `ExitBootServices` soft disconnect, and `SM-T805Y` / `Galaxy Tab S 10.5` device strings.
  5. **USB Boot Log & Debug Channel Driver (`Exynos5420Pkg/Drivers/UsbLogDxe/`):** Publishes vendor USB 2.0 High-Speed device **`1209:0001`** (`Samsung` / `Galaxy Tab S 10.5 UEFI log` / `SM-T805Y`):
     - **Interface 0, Bulk IN `0x81`:** Streams the entire `LOG_RING` from PrePi entry plus live output (survives USB bus resets).
     - **Interface 1, Bulk OUT `0x02` / IN `0x82`:** Interactive debug commands (`ping`, `peek`, `dump`, `poke`, `reboot [normal|download|recovery]`, `volumes`, `pull`, `push`).
  6. **Cross-Platform Host Tools (`scripts/usblog.py`, `scripts/usbdbg.py`):** Direct `ctypes` bindings for `libusb-1.0` (`libusb-1.0.so.0` on Linux/WSL2 and `libusb-1.0.dll` on Windows; zero pip dependencies). Both syntax-checked via `python3 -m py_compile` (PASS).
- **Post-USB-Switch 4-Point Checklist:** 4/4 PASS (`DSC/FDF = 0x20009000` matching `0x20008000 + 0x1000`, 8/8 MMIO `DEVICE` mappings including `0x12000000`, 37/37 DSC/FDF INFs, 14 unique valid GUIDs across `Exynos5420Pkg`, zero `AARCH64` references).


### Finding 13: First Clean ARM32 EDK2 Build (`edk2-stable202408` + GCC 13.3.0) & Early VFP/NEON Stub Fix
- **Build Host:** WSL2 `Ubuntu-24.04` (`x86_64`), `arm-linux-gnueabi-gcc` 13.3.0, upstream `edk2-stable202408` (`b158dad150`) in space-free native ext4 workspace `/root/edk2-chagalllte/edk2` symlinked to `Exynos5420Pkg` (zero external Exynos repos).
- **Submodules Required:** Only 5 upstream submodules needed (`berkeley-softfloat-3`, `BaseTools/Source/C/BrotliCompress/brotli`, `MdeModulePkg/Library/BrotliCustomDecompressLib/brotli`, `MdePkg/Library/BaseFdtLib/libfdt`, `MdePkg/Library/MipiSysTLib/mipisyst`) — avoids stalling on unused unit-test submodule `subhook`.
- **Compile Fixes Discovered & Resolved for `edk2-stable202408` + GCC 13:**
  1. **GCC 13 `-mcpu=cortex-a15` vs `-march=armv7-a` Conflict:** Upstream `tools_def.txt` prepends `-march=armv7-a`, which GCC 13 rejects alongside `-mcpu=cortex-a15` under `-Werror`. Updated `[BuildOptions.ARM]` in `chagalllte.dsc` to `-march=armv7-a -mtune=cortex-a15 -mfpu=neon-vfpv4 -mfloat-abi=softfp`.
  2. **EDK2 202408 Library/PCD/Struct Updates:** Added `UefiDecompressLib`, `ShellCEntryLib`, `TpmMeasurementLibNull`, `BasePlatformHookLibNull`; removed deprecated `StackCheckLibNull` & `PcdCPUCoreSecondaryStackSize`; moved display/console geometry & timeout PCDs into `[PcdsDynamicDefault.common]`; added `MdeModulePkg/MdeModulePkg.dec` to `ExynosResetLib.inf`; updated `ARM_CORE_INFO` in `chagalllteLib.c` to single `Mpidr` field; mapped framebuffer as `ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED` (ARMv7 Normal Non-Cacheable / Write-Combining in `MdePkg/Include/Library/ArmLib.h`); replaced non-standard `INLINE` with `static inline` in `ExynosLogRing.h` and `SimpleFbDxe.c`.
  3. **Critical Pre-Boot VFP/NEON Trap Caught by Disassembly (`scripts/pack_bootimg.py`):** `arm-linux-gnueabi-objdump -d` on compiled `ArmPlatformPrePiUniCore.dll` revealed GCC `-mfpu=neon-vfpv4` emitted `vmov.i32 d16, #0` / `vstr d16, [...]` inside `PeiUniCore`. Added 8 ARM32 instructions (`0x8C`–`0xA8` in the 4 KB stub) to enable `CPACR` CP10/CP11 full access, clear `ASEDIS`/`D32DIS`, and set `FPEXC.EN = 1` before branching to `0x20009000`, preventing an immediate Undefined Instruction exception if S-Boot leaves VFP disabled.
- **Verified Build Artifacts (`output/`):**
  - `FVMAIN`: `2,252,360` bytes uncompressed -> `FVMAIN_COMPACT`: `615,736` bytes (`29%` of `2 MiB` FD).
  - `output/CHAGALLLTE_UEFI.fd`: `2,097,152` bytes (XIP @ `0x20009000`, SHA-256 `7ff27b071bd8d3775ef668661f6a87f31f9650428340fdf45930c1ac27c9fe64`).
  - `output/chagalllte-uefi-zImage`: `2,101,248` bytes (4 KB ARM32 sanitizer + VFP enable stub + FD, SHA-256 `f3e4b055f3f7089c1adc14cd3c394fbbcc208c0a9da26939043ac6f6ca67cf7b`).
  - `output/chagalllte-uefi-boot.img`: `2,103,312` bytes / `8,388,608` max (`ANDROID!` v0 header + `SEANDROIDENFORCE`, SHA-256 `516bf6df6ac217cee849ce9fd00d587e248c5dda0e5e5d786fed0abd35763d78`).


### Finding 14: Dual Early Framebuffer Console + USB Log Mirror & Pre-Flash Backup/Staging
- **Shared-Cursor Early Framebuffer Boot Console (`SerialPortLib.c` + `ExynosLogRing.h` + `SimpleFbDxe.c`):**
  - Stored `FbCursor` (`(Row << 16) | Col`) and `FbFlags` (`LOG_RING_FB_INITED`, `LOG_RING_FB_HANDOFF`) inside the 16-byte header of `LOG_RING` at `0x40F00000` so PrePi, DxeCore, and all DXE modules share one continuous on-screen boot log console on `0x67000000` (`2560x1600`, 2× scaled 8×8 ASCII font = `160 cols × 80 rows`, bright white on dark navy `#0A1428` with cyan wrap bar) while simultaneously appending every byte to `LOG_RING` for USB streaming (`1209:0001` EP `0x81`).
  - `SimpleFbDxe` preserves the early boot log during `SimpleFbDxeInitialize` and calls `LogRingHandoffFramebuffer()` on the first `SimpleFbSetMode()` / `SimpleFbBlt()` call so UEFI's `GraphicsConsoleDxe` / Boot Manager / Shell cleanly takes over the display without text collision.
- **Rebuilt & Verified Image:**
  - `output/chagalllte-uefi-boot.img`: `2,103,312` bytes, SHA-256 `bb03ee1628a75a0bce4d50e3b50dd5621ab6f7575680ea8e427ee6ba7336393b` (`FVMAIN_COMPACT`: `618,576` bytes, 29% full).
- **Safe Pre-Flash Preparation Completed (Zero Flash / microSD Writes):**
  - Backed up stock `BOOT` (`/dev/block/mmcblk0p9`) via ADB to `backup/stock-boot-mmcblk0p9.img` (`8,388,608` bytes, `ANDROID!` magic, bit-for-bit SHA-256 verified `e8dc95b52d5c1a581bc6017705e13bd54e36e4a4e959be7fa71ee10d71849eb3`).
  - Staged `output/chagalllte-uefi-boot.img` to TWRP RAM (`/tmp/chagalllte-uefi-boot.img`), bit-for-bit SHA-256 verified (`bb03ee1628a75a0bce4d50e3b50dd5621ab6f7575680ea8e427ee6ba7336393b`).


### Finding 15: First Real-Silicon Boot Success on `SM-T805Y` (`chagalllte`)!
- **Flash & Verification:** Flashed `chagalllte-uefi-boot.img` (`2,103,312` bytes) to `/dev/block/mmcblk0p9` (`BOOT`), verified read-back SHA-256 bit-for-bit (`bb03ee1628a75a0bce4d50e3b50dd5621ab6f7575680ea8e427ee6ba7336393b`), and rebooted via ADB.
- **First-Try Hardware Bring-Up Proof (`pnputil /enum-devices /connected`):**
  - `Instance ID: USB\VID_1209&PID_0001\SM-T805Y`
  - `Device Description: Galaxy Tab S 10.5 UEFI log`
- **What This Proves Working on Real Exynos 5420 Silicon:**
  - S-Boot `T805YDOU1CVG1` verified `SEANDROIDENFORCE`, loaded the image at `0x20008000`, and executed our 4 KB ARM32 CPU/watchdog/MMU/cache/VFP/NEON sanitizer stub → jumped cleanly to XIP FD at `0x20009000`.
  - `PeiUniCore` (PrePi) + `chagalllteLib`/`chagalllteMem` + LZMA decompression + `DxeCore` + `ArmGicDxe` + `CpuDxe` + `MctTimerDxe` (24 MHz MCT, GIC INTID 55) + `UsbFnDxe` (DWC3 DRD0 `0x12000000`, PHY `0x12100000`, `CONFIG_CHAGALL` tuning, GIC INTID 104) + `UsbLogDxe` all booted cleanly on the very first attempt!


### Finding 16: `SM-T805Y` (`S6TNMR7` Super AMOLED) `FIMD1 TRIGCON` (`0x144201A4`) Hardware TE Trigger Discovery & Fix
- **Root Cause of Frozen Samsung Splash Screen:** First real-silicon boot enumerated `USB\VID_1209&PID_0001\SM-T805Y` cleanly, proving PrePi/DXE/GIC/MCT/USB all booted, yet the AMOLED panel remained on S-Boot's "Samsung Galaxy Tab S" splash.
- **Verified in `SM-T805Y` Kernel & Live S-Boot (`mmcblk0boot0.bin`):**
  - `mmcblk0boot0.bin` offsets `0x811C0..0x811C8` confirm `2560 × 1600 @ 0x67000000` (`0xA00`, `0x640`, `0x67000000`).
  - `lineageos_chagalllte_defconfig` enables `CONFIG_LCD_MIPI_S6TNMR7=y`, `CONFIG_FB_MIC=y`, and **`CONFIG_FB_HW_TRIGGER=y`** (Panel Self-Refresh with internal AMOLED GRAM).
  - `drivers/video/s3c-fb.c` (`s3c_fb_hw_trigger_set()` / `s3c_fb_enable_trigger()`) + `regs-fb.h` show **`FIMD1 TRIGCON` (`0x14400000 + 0x201A4 = 0x144201A4`)** requires **`BIT31 | BIT4 | BIT3`** (`HWTRIGEN_PER_RGB | HWTRGMASK_I80_RGB | HWTRGEN_I80_RGB`, clearing SW trigger bits `BIT1|BIT0`) plus `VIDCON0` (`0x14400000`) `ENVID | ENVID_F` (`BIT1|BIT0`) to send hardware TE-triggered frames from `0x67000000` to the panel GRAM.
- **Fix Applied & Rebuilt (6s clean build):**
  - Added `Exynos5420EnableFimdHwTrigger()` in `chagalllteLib.c` (during early `ArmPlatformInitialize()`) and `SimpleFbTriggerRefresh()` in `SimpleFbDxe.c`.


### Finding 17: Full Real-Silicon UEFI Display & BDS Milestone on `SM-T805Y` (`chagalllte`)!
- **Result:** Build #2 (`ccf519f6d3388f2e9094c60018da81da12f77cb46acb18c593d7590de4185ac4`) with the `FIMD1 TRIGCON` (`0x144201A4`) hardware TE trigger fix immediately lit up the **2560×1600 Super AMOLED display** and booted all the way through PrePi, DXE, `SimpleFbDxe`, `GraphicsConsoleDxe`, `KeypadDxe`, `DwMmcHcDxe`, `MmcDxe`, `Fat`, `UsbFnDxe`/`UsbLogDxe` (`1209:0001`), and `BdsDxe` to the live UEFI prompt: **`Press Escape for boot options`**!
- **Confirmed:** The earlier `usbipd` `Device in error state` was a Windows `usbipd` Code-28/reset quirk rather than a firmware crash — the tablet booted cleanly all the way to BDS. Adding Microsoft OS 1.0 WCID (WinUSB) descriptors to `UsbLogDxe` will allow zero-driver native Windows log capture.


### Finding 18: `KeypadDxe` `gEfiConsoleInDeviceGuid` Fix, Default UEFI Shell, MCT EOI Order & WinUSB WCID (Build #3)
- **Physical Button Root Cause:** Confirmed `SM-T805Y` GPIO pinout in `gpio-chagall-3g-rev00.h` (`GPX0_2` Vol Up, `GPX0_3` Vol Down, `GPX0_5` Home, `GPX2_2` Power), matching `KeypadDxe.c` 100%, but `KeypadDxe` did not install `gEfiConsoleInDeviceGuid` (`MdeModulePkg/Include/Guid/ConsoleInDevice.h`), causing `ConSplitterDxe` (`ConSplitter.c:945`) to ignore `KeypadDxe`.
- **Fixes Applied in Build #3 (`e5a5d89b99f7abbc3b236dca4f1b75f14863b2ee5d8664ef2e0f219a9b62c51b`):**
  1. Installed `&gEfiConsoleInDeviceGuid, NULL` in `KeypadDxe.c` (added `MdeModulePkg.dec` + `[Guids] gEfiConsoleInDeviceGuid` to `KeypadDxe.inf`).
  2. Enabled `gArmTokenSpaceGuid.PcdUefiShellDefaultBootEnable|TRUE` in `chagalllte.dsc` so BDS falls back cleanly to **UEFI Shell** if no EFI OS is present.
  3. Cleared `MCT_G_INT_CSTAT` (twice) *before* GIC `EndOfInterrupt` in `MctTimerDxe.c` so level-triggered SPI 23 deasserts cleanly prior to EOI.
  4. Added Microsoft OS 1.0 WCID descriptors (`0xEE` `"MSFT100"` + vendor `0x20` Extended Compat ID `"WINUSB"` for Interface 0 & Interface 1) and bumped `bcdDevice` to `0x0101` in `UsbLogDxe.c` for automatic native Windows WinUSB binding.


### Finding 19: `DwMmcHcDxe` DDR52/SDR Mode Mismatch (`RINTSTS=0x000180A8`) Diagnosed via Live Screen & Fixed (Build #5)
- **Live On-Screen Diagnostic (Build #4 Photo):** Revealed `MmcDxe` had identified the internal eMMC (`dw_mmc.0`) and read `EXT_CSD`, then failed every block transfer with `DwMmcHcDxe[0]: IDMAC read failed RINTSTS=0x000180A8 IDSTS=0x0000E000 DES0=0x8000000C` (`DCRC` + `EBE`), locking `PartitionDxe`/`BdsDxe` in an error loop (which starved physical buttons and USB).
- **Root Cause (`EmbeddedPkg/Universal/MmcDxe/MmcIdentification.c:287-309`):** `MmcDxe` detected `EMMCHS52DDR1V8` in `EXT_CSD` and called `DwMmcSetIos(52 MHz, 8-bit, EMMCHS52DDR1V8)`. Because `DwMmcSetIos()` accepted DDR without switching DWMMC out of SDR (`UHS_REG = 0`), the eMMC card transmitted DDR while DWMMC sampled SDR (`DCRC + EBE`).
- **Fix Applied in Build #5:**
  - Rejected `EMMCHS52DDR1V2` and `EMMCHS52DDR1V8` (`EFI_UNSUPPORTED`) in `DwMmcSetIos()` so `MmcDxe` steps down cleanly to 8-bit SDR (`EMMCHS52`/`EMMCHS26`) matching `UHS_REG = 0` and `CLKSEL = 0x03040000`.
  - Also cleared HS400 `DDR200_RDDQS (+0x180)` and `CDTHRCTL (+0x100)` during `DwMmcResetController()`.
  - Re-enabled clean `LogRingHandoffFramebuffer()` in `SimpleFbDxe.c` for crisp UEFI UI / Shell rendering.
  - Confirmed Windows **automatically bound `winusb.inf`** to both `MI_00` and `MI_01` of `1209:0001` via our Build #4 MS OS 1.0 WCID descriptors (`bDeviceClass = 0x00`, `bcdDevice = 0x0102`)!


### Finding 20: Exynos 5420 CMU `CPLL` Clock Divider Calculation & 25 MHz SDR eMMC Fix (Build #6)
- **Root Cause of Remaining Build #5 Hang:** Even after rejecting DDR52 in Build #5, `DwMmcHcDxe` still assumed `PcdDwMmcClockInHz = 50 MHz` when computing `DWMMC_CLKDIV`, whereas real Exynos 5420 silicon feeds `dw_mmc.0` from `CPLL` (`666 MHz / 1`, divided by `CLKSEL / 4 = 166.5 MHz` CIU). Setting `TargetFreqHz = 25 MHz` against a hardcoded `50 MHz` `SourceClockHz` produced `CLKDIV = 1`, driving the eMMC card at **~83.25 MHz (overclocked above the 52 MHz SDR limit)** → continuous `DCRC + EBE` errors!
- **Fixes Applied in Build #6 (`5cefc9ea1b99ffc40ed24db1c5808367e700baa8a2337f1d4d93b37b305adee2`, 5s clean build, 4-point checklist passed):**
  1. Added `DwMmcInitCmuClock()` in `DwMmcHcDxe.c` to configure `CMU_CLK_GATE_IP_FSYS`, `CMU_CLK_SRC_MASK_FSYS`, `CMU_CLK_SRC_FSYS` (`CPLL`), and `CMU_CLK_DIV_FSYS1` (`/ 1`), reading live `CLK_CPLL_CON0` (`0x10020120`) to compute the exact CIU clock (`166.5 MHz`) so `CLKDIV = 4` yields a clean **~20.8 MHz** SDR card clock.
  2. Also rejected `EMMCHS52` in `DwMmcSetIos()` so `MmcDxe` steps cleanly to `EMMCHS26` (26 MHz, clamped to 25 MHz, 8-bit SDR) with `UHS_REG = 0` and `CLKSEL = 0x03040000`, and logged `SetIos` parameters.
  3. Temporarily kept the live on-screen `DEBUG()` console enabled in `SimpleFbDxe.c` for Build #6 hardware verification.


### Finding 21: All 4 Physical Buttons + MCT + eMMC Single-Block Proven Live; Upstream `MmcBlockIo.c` Single-Block Infinite Loop Fixed via Chained Multi-Block IDMAC (Build #7)
- **Live Hardware Milestones Confirmed via Build #6 Photos (`20261202_002222.jpg`..`20261202_002454.jpg`):**
  - **All 4 physical hardware buttons verified working live:** `btn[0]` Vol Up (`scan=0x1` UP), `btn[1]` Vol Down (`scan=0x2` DOWN), `btn[2]` Home (`ch=0xD` ENTER), `btn[3]` Power (`scan=0x17` ESC).
  - **MCT Timer + BDS countdown verified:** `MctTimerDxe: tick #1000`, `[Bds]BdsWait(5)..(4)..(3)`, `Boot0000: UiApp`, `Boot0001: UEFI Shell`, `UsbFn: connected, high speed`.
  - **eMMC `dw_mmc.0` CMU clock & identification verified:** `SetIos freq=26000000 width=8 timing=1 (ciu=166500000)`, `BlockSize: 512`, `LastBlock: 1D59FFF` (15.76 GB / 16 GB internal eMMC), and single-block MBR/GPT reads succeeded!
- **Exact Root Cause of `MmcTransferBlock(MMC_CMD65554)` Infinite Loop:**
  - Upstream `edk2-stable202408` `EmbeddedPkg/Universal/MmcDxe/MmcBlockIo.c:256-367` has a bug when `IsMultiBlock()` returns `FALSE`: for any read > 512 bytes (such as `PartitionDxe` reading the 16 KB GPT entry array), `RemainingBlock` starts at `1`, decrements to `0` after the first sector, then sets `BlockCount = 0` → `Cmd = MMC_CMD18 (65554)`, `ConsumeSize = 0`, looping `while (BytesRemainingToBeTransfered > 0)` forever.
  - Additionally, `MmcBlockIo.c:224` calls `NotifyState(MmcTransferState)` after every block transfer, which caused `DwMmcNotifyState` to re-gate the clock (`UpdateClock timeout`).
- **Fixes Applied in Build #7 (`177599851e160aa4a802c3580a4eaf3cdebaf3e7c4bbe506b14dc8b344080f7f`, 5s clean build, 4-point checklist passed):**
  1. Enabled `DwMmcIsMultiBlock() -> TRUE` in `DwMmcHcDxe.c`, implemented deferred `CMD17/18/24/25` execution with 64 KB chained 4 KB IDMAC descriptors (16 descriptors, `BLKSIZ = 512`, explicit `CMD12` stop after multi-block transfers + redundant `CMD12` absorption for `MmcBlockIo.c:216`), and removed clock re-programming from `MmcTransferState`.
  2. Re-enabled clean `LogRingHandoffFramebuffer()` in `SimpleFbDxe.c` and moved per-press `KeypadDxe` debug logs to `DEBUG_VERBOSE` for clean UEFI Boot Manager / Shell UI rendering.


### Finding 22: MAJOR MILESTONE — Live UEFI Interactive Shell v2.2 + Full 16 GB eMMC (All 21 GPT Partitions + FAT32) + Correct RGB Colors on `SM-T805Y`! (Build #7 Verified → Build #8 Polish)
- **Live Real-Silicon Breakthrough (Build #7 Photos `20261202_005546.jpg`, `20261202_005740.jpg`, `20261202_005744.jpg`):**
  - Booted all the way into **`UEFI Interactive Shell v2.2` / `EDK II` / `UEFI v2.70 (Exynos5420Pkg (SM-T805Y / chagalllte))`** (`Shell> _`) on real Exynos 5420 hardware!
  - Multi-block 64 KB chained IDMAC on `dw_mmc.0` read the entire 16 GB internal eMMC GPT table cleanly, enumerating **`BLK0` (raw eMMC) + `BLK1..BLK21` (all 21 GPT partitions, including 12 GB `USERDATA` `0x1786000` blocks)** and mounting **`gEfiSimpleFileSystemProtocolGuid` (FAT32)**!
  - Confirmed RGB color channel order (`SIMPLEFB_SWAP_RB = 0`) is exact: bright yellow `BLK*:` / `Shell>` highlights rendered with zero R/B swap.
- **Two Polish Fixes Applied in Build #8 (`30ced01bf17f34e8106f82b9f74712cda626b6a44252383d198ddd2bdef65ed7`, 5s clean build, 4-point checklist passed):**
  1. **Eliminated `"Card should be MMC"` boot delay (`DwMmcHcDxe.c`):** Added `DWMMC_ENABLE_MICROSD 0` gate on `dw_mmc.2` so `MmcDxe` does not probe the unpowered microSD slot (`GPIO_TF_EN = GPY2(0)` is off at S-Boot handoff while `GPX2(4)` reads low with a card inserted), keeping the user's microSD untouched and making boot instant.
  2. **Clean Full-Screen GOP Handoff (`SimpleFbDxe.c`):** Added `SimpleFbEnsureHandoff()` triggered on the first `SimpleFbBlt()` *or* `SimpleFbSetMode()` call (since `GraphicsConsoleDxe` calls `Blt` directly without calling `SetMode(0)`), calling `LogRingHandoffFramebuffer()` and clearing the 2560×1600 screen to pure black so early `SerialPortLib` / `TerminalDxe` text never bleeds behind the UEFI UI or Shell.


### Finding 23: End-to-End Remote USB Testing & Zero-Error 1,121-Line Live Boot Log Verified on `SM-T805Y` (Build #8)
- **USB Debug Stack Verified Live (`1209:0001` via `usbipd` → WSL2 `libusb-1.0`):**
  - `scripts/usbdbg.py ping` → **`PONG`** over USB 2.0 High-Speed bulk (`EP 0x02 / 0x82`).
  - Live hardware register peeks via `scripts/usbdbg.py peek`:
    - `0x144201A4` (`FIMD1 TRIGCON`): `0x80000018` (hardware TE AMOLED refresh active)
    - `0x1220006C` (`dw_mmc.0 VERID`): `0x5342250a` (Synopsys DW_MMC `2.50a`)
    - `0x101C0100` (`MCT_G_CNT`): `0x00000002_260981da` (live 24 MHz counter running)
  - `scripts/usblog.py` captured the complete **1,121-line live boot log** from PrePi through `Shell>` (`logs/boot-20261202-011258.log`) with **zero hardware/driver errors**:
    - `MctTimerDxe`: `Armed MCT G_COMP0 on GIC INTID 55 (Success)` → `tick #1` → `tick #1000`
    - `SimpleFbDxe`: `2560x1600@32bpp GOP at 0x67000000 (size 0xFA0000)`
    - `KeypadDxe`: `Initialized 50ms GPIO keypad (GPX0_2/3/5, GPX2_2)`
    - `DwMmcHcDxe[0]`: `SetIos freq=26000000 width=8 timing=1 (ciu=166500000)` → all 21 eMMC GPT partitions (`BLK0..BLK21`) enumerated cleanly (`BOTA0`..`USERDATA`)
    - `Exynos5420UsbFnDxe` / `Exynos5420UsbLogDxe`: `DWC3 release 200A`, `connected, high speed`
    - `BdsDxe`: Clean 5s countdown → `[Bds]Booting UEFI Shell (default)` → `Shell>`!


### Finding 24: Remote `ExynosResetLib` Recovery Reboot, Live USB Virtual Keyboard (`SimpleTextIn`), Complete `devices`/`memmap` Verification, & MicroSD `S2MPS11_LDO13` Root Cause (Builds #9–#10)
- **Hands-Free `ExynosResetLib` Verified on Real Silicon:**
  - `scripts/usbdbg.py reboot recovery` triggered `ExynosResetLib` (`INFORM2=0x12345678`, `INFORM3=0x12345674`, `SWRESET=1`) and rebooted the `SM-T805Y` directly into TWRP recovery (`33003e32a7c46251 recovery`) with zero button presses!
- **Remote USB Virtual Keyboard Implemented & Verified Live (Build #10, SHA-256 `7ef8302806ae3316de62db9a52995cfb6f92373efe54515d31a24c4f23997e2a`):**
  - Added `USBDBG_KEY` (`Command 10`) + `EFI_SIMPLE_TEXT_INPUT[_EX]_PROTOCOL` + `gEfiConsoleInDeviceGuid` (`VenHw(542005B2-...)`) in `UsbLogDxe.c`/`.inf` and `type`/`key` subcommands in `scripts/usbdbg.py`.
  - Remotely typed `ver`, `devices`, and `memmap` into the live `SM-T805Y` UEFI Interactive Shell over USB 2.0 High-Speed and captured full responses:
    - `devices`: Verified `SimpleFbDxe` (`5420FB01`), `KeypadDxe` (`5420AB01`), `UsbLogDxe` virtual keyboard (`542005B2`), `Primary Console Input` (3 parents), `Primary Console Output` (2 parents), and `DwMmcHcDxe[0]` (`5420DC00`) with all 21 GPT child handles (`4C..60`).
    - `memmap`: Verified **3,044 MB** (`3,191,865,344 Bytes`) total memory with exact carve-outs: `0x26000000-0x264FFFFF` (5 MB Samsung Debug/TIMA), `0x40F00000-0x40FFFFFF` (1 MB `LOG_RING`), `0x67000000-0x67FFFFFF` (16 MB Framebuffer), `0x10040000-0x1004FFFF` (Runtime PMU MMIO), and TrustZone `0xDFA00000-0xE0000000` strictly unmapped.
- **MicroSD (`dw_mmc.2`) Hardware Finding:**
  - Verified in `board-universal5420-mmc.c` / `board-smdk5420-power.c` + live `usbdbg.py peek` (`0x13410100 = 0x1/0x3F`, `0x13410040 = 0x02222222/DAT=0`, `0x12220048 = 0x206` `DATA_BUSY`): powering `GPY2(0)` (`GPIO_TF_EN`) alone leaves `GPC2` I/O lines unpowered because **`S2MPS11_LDO13` (`vqmmc` 2.8V)** on the S2MPS11 PMIC is off at S-Boot handoff.
  - Added `GPIO_T` (`0x13410000`) mapping in `chagalllteMem.c`, `DwMmcInitMicroSdBoard()`, small-block `FIFOTH` handling, and triple-layered read-only protection on `dw_mmc.2` in `DwMmcHcDxe.c`, gated behind `DWMMC_ENABLE_MICROSD 0` until an `HSI2C4`/`S2MPS11` LDO13 driver enables `vqmmc`.


### Finding 25: Live UEFI Setup UI Screenshot + Full S2MPS11 PMIC (`HSI2C3`) Bring-Up + Strictly Read-Only 64 GB microSDXC (`FS0:`) Mounted Live! (Builds #11–#14)
- **Live 2560×1600 Framebuffer Screenshots Over USB (`scripts/fb2png.py`):**
  - Dumped `0x67000000` (`16,384,000` bytes) directly via `usbdbg.py dump` and captured pixel-perfect PNG screenshots of both the UEFI Interactive Shell (`Pictures\sm-t805y-uefi-shell.png`) and the UEFI Setup / Boot Manager UI (`Pictures\sm-t805y-uefi-setup.png` via `usbdbg.py type exit --enter`), confirming pure OLED black handoff and exact RGB color channel order.
- **S2MPS11 PMIC Bring-Up on `HSI2C3` (`0x12CD0000`, `GPB2(2,3)` `SFN(3)` @ `0x140100A0`):**
  - Mapped `EXYNOS5420_GPIO_B_BASE` (`0x14010000`, 64 KB `DEVICE`) in `chagalllteMem.c`.
  - Implemented self-contained polling `HSI2C3` master (`400 kHz` from `ACLK_66_PERIC`) in `DwMmcHcDxe.c` talking to `S2MPS11` at 7-bit address `0x66` (`0xCC >> 1`):
    - Verified live read: `S2MPS11 ID=0x83 before: LDO13(vqmmc)=0x14 LDO19(vtf)=0x28`
    - Enabled `S2MPS11_REG_L13CTRL (0x49) = 0xE8` (`VMMC2_2.8V_AP`, 2.80 V ON) and `S2MPS11_REG_L19CTRL (0x4F) = 0xE8` (`vtf_2.8v`, 2.80 V ON), verified read-back `0xE8 / 0xE8`.
- **Two Subtle DWMMC / Upstream EDK2 SDXC Bugs Fixed Cleanly Inside `DwMmcHcDxe.c` (Zero Upstream EDK2 Patches):**
  1. **Stale `CMD_DONE` leak after `RTO` (`DwMmcIssueRawCommand`):** On Synopsys DWMMC, `RTO` (BIT8) fires ~1 CIU clock before `CMD_DONE` (BIT2). Waiting for `RINTSTS_CMD_DONE | RINTSTS_HLE` (after `CMD_START` clears) ensures `CMD1`'s companion `CMD_DONE` is cleared with `RTO` and never leaks into `CMD5`/`CMD8`. Also bypassed `CMD5` (SDIO probe) with `EFI_TIMEOUT` on memory-only slots.
  2. **Upstream `edk2-stable202408` `Mmc.h:42` SDXC >32 GB truncation bug:** Upstream `HC_MMC_CSD_GET_DEVICESIZE` masks `(Response[2] & 0x40)` instead of `0x3F`, truncating 64 GB SDXC `C_SIZE` from `0x76F4FFF` to `0x36F4FFF` and causing `PartitionValidMbr` to reject the MBR partition. Added `DwMmcFixSdxcLastBlockNotify()` (`gEfiBlockIoProtocolGuid` notify) in `DwMmcHcDxe.c` to restore the exact 22-bit CSD v2.0 `LastBlock` before `PartitionDxe` runs.
- **Build #14 Live Verification (`41c533ffd64b3c5c6cb7b9bcd505e8bdd011ee49599abd9eaf86c4219a198860`, 5s clean build, 4-point checklist passed):**
  - `usbdbg.py volumes` → `0: VenHw(5420DC02-805A-4C68-9D02-122200000002)/HD(1,MBR,0x00FB71FE,0x800,0x76F47C0)` (64 GB microSDXC FAT32, **strictly triple-layered READ-ONLY**).
  - Remotely ran `dir fs0:` in UEFI Shell over USB and listed all 7 files + 18 directories on the 64 GB microSDXC card cleanly!


### Finding 26: Synaptics `s5710` Touchscreen Driver (`TouchDxe`) Brought Up Live on Real `SM-T805Y` Silicon! (Build #15)
- **Hardware Verified Against `board-chagall-input.c`, `board-chagall-pmic.c`, `gpio-chagall-3g-rev00.h`, & Live Silicon Probe:**
  - **Touch Controller:** Synaptics RMI4 / DSX **`s5710`** at 7-bit I2C address **`0x20`** on **`S3C_I2C0` (`0x12C60000`, `GPB3(0,1)` `SFN(2)` @ `0x140100C0`)**.
  - **Power Rails:** S2MPS11 PMIC (`0x66` on `HSI2C3`) **`LDO24` (`0x54` = `0xF2`, `tsp_3.3v` 3.30 V)** and **`LDO32` (`0x5C` = `0xD6`, `tsp_1.8v` 1.90 V)**.
  - **Interrupt Pin:** Active-low **`GPX1(6)`** (`0x13400C24` bit 6); coordinates `0..2559 × 0..1599` with `x_flip = TRUE`, `y_flip = TRUE`.
- **Standalone Driver Implemented (`Exynos5420Pkg/Drivers/TouchDxe/TouchDxe.c` + `.inf`, Build #15 SHA-256 `2a1a808d5b57e2af10a7189b3b6196b710f86eb199655ffe92a72681814d3e73`, 5s clean build, 38/38 INFs 4-point checklist passed):**
  - Powers on `LDO24` + `LDO32` via `HSI2C3`, dynamically scans RMI4 Page 0 PDT (`F01` + `F12` 8-byte finger records), and polls `GPX1(6)` on a 10 ms timer.
  - Publishes standard **`EFI_ABSOLUTE_POINTER_PROTOCOL`** (`2560×1600`, `VenHw(54207001-...)`) plus touch-gesture **`EFI_SIMPLE_TEXT_INPUT[_EX]_PROTOCOL`** (`gEfiConsoleInDeviceGuid`: swipe up/down → Up/Down, swipe left → Esc, quick tap → Enter) for direct touch navigation in UEFI Setup / Boot Manager.
  - Verified live on `SM-T805Y`: `TouchDxe: Synaptics 's5710' ready @ I2C0 0x20 (F01=0x04/0x0D F12=0x06 mask=0x04 off=0)` and confirmed real multi-point finger tracking (`finger down (2218,1237) z=55 -> up (2235,851)`, taps, and swipes across full `2560×1600` range).
- **Finding 27 (Hardware-Reduced ACPI 5.1, VFPv4/NEON Boot Enable, Shell `acpiview`, `FvSimpleFileSystemDxe`, and Standalone `BOOTARM.EFI` Diagnostic — Live-Verified on Real `SM-T805Y` Silicon!):**
  - Enabled belt-and-suspenders VFPv4/NEON access (`CPACR` CP10/CP11 full access + `FPEXC.EN`) in `Exynos5420Pkg/Library/chagalllteLib/ArmPlatformHelper.S` (`ArmPlatformPeiBootAction`).
  - Added complete Hardware-Reduced ACPI 5.1 table set under `Exynos5420Pkg/AcpiTables/` (`AcpiTables.h`, `Facp.aslc`, `Madt.aslc`, `Gtdt.aslc`, `Dsdt.asl`, `AcpiTables.inf` with `FILE_GUID = 7E374E25-8E01-4FEE-87F2-390C23C606CD`) and wired `AcpiTableDxe`, `AcpiPlatformDxe`, `UefiShellAcpiViewCommandLib` (`acpiview`), `FvSimpleFileSystemDxe` (read-only FV mount `FS1:`), and `[Rule.Common.USER_DEFINED.ACPITABLE]` (`RAW ACPI |.acpi` + `RAW ASL |.aml`) into `chagalllte.dsc` & `chagalllte.fdf` (43/43 DSC/FDF match, `PcdAcpiExposedTableVersions = 0x3C`, `FVMAIN_COMPACT` 31% full).
  - Built standalone ARM32 UEFI diagnostic application `Exynos5420Pkg/Applications/BootArmTest/` (`BootArmTest.c` + `BootArmTest.inf`, exported to `output/BOOTARM.EFI`, PE32 ARM Thumb EFI application, SHA-256 `4d8461cd076de00bfe2509a7450e1af6e7b3936d763d939bbe65751285fd242a`) and flashed Build #17 (`output/boot-chagalllte-uefi.img`, SHA-256 `4a835fb847f10a3508a567cdcd3191070ace750e90250307826f132f3e73be2a`, bit-for-bit verified on `/dev/block/mmcblk0p9`).
  - **Live Silicon Verification (`acpiview` + `fs1:\BootArmTest.efi`):**
    - `acpiview` across all installed ACPI 5.1 tables (`RSDP`, `XSDT`, `FACP` rev `5.1` 268 B, `DSDT` 194 B, `GTDT` rev `2` 96 B, `APIC` rev `3` 372 B): **`0 Error(s), 0 Warning(s)`** (`output/screenshot-acpi.png`, `output/screenshot-acpi-summary.png`).
    - Live `BootArmTest.efi` silicon readings (`output/screenshot-bootarmtest.png`):
      - **CPU:** `MIDR=0x412FC0F3 (Cortex-A15 r2p3)`, `MPIDR=0x80000000 (Aff1=0, Aff0=0)`, `CPSR=0x80000013 (SVC)` → **`MADT_MPIDR=MATCH`**.
      - **VFPv4 / NEON:** `CPACR=0x00F00000 (CP10/11=FULL)`, `FPEXC=0x40000000 (EN=1)`, live NEON `vadd.i32` = `0x12345678` (**PASS**).
      - **Architected Timer Silicon Note:** `CNTPCT` actively ticks at **`24.000 MHz`** locked 1:1 with Exynos MCT (`240,137` ticks / 10 ms vs `240,137` MCT ticks), while `CNTFRQ` reads **`0 Hz`** because S-Boot drops to Non-Secure SVC without writing `CNTFRQ` (important for future Windows `hal.dll` bring-up).
      - **GOP / Touch / FS:** `2560×1600` (`FB=0x67000000`), Synaptics `AbsolutePointer` (`2559×1599`), and `3` read-only volumes (`FS0:`/`FS1:` FVs + `FS2:` 64 GB FAT32 microSDXC untouched).
- **Finding 28 (Windows 10 ARM32 WinPE Build 16299 first boot attempt):**
  - Staged `output/winpe-arm32-media/` (ADK `bootarm.efi`, `BCD`, `boot.sdi`, `sources/boot.wim`, 184.79 MB) and copied to the FAT32 microSD via TWRP (`/external_sd/EFI`, `/Boot`, `/sources`; existing files untouched, checksums verified).
  - Live: `fs2:\EFI\Boot\bootarm.efi` -> `bootmgfw.efi` loads and runs, **Windows logo displays**, then hangs permanently (USB log link drops, no further progress).
  - Suspect: `CNTFRQ=0`. Non-Secure write of `CNTFRQ` (`mcr p15,0,r0,c14,c0,0`) raises **Undefined Instruction** on SM-T805Y (SVC, NS), so firmware cannot set it; only Secure PL1 (S-Boot/TZ) can. Cause of the hang is not yet confirmed.
  - microSD read speed is NOT the cause: `boot.wim` reads at ~8.8 MiB/s (64 KiB and 1 MiB chunks), i.e. ~20 s for 168 MB.
  - Samsung secure-monitor route tried: `smc #0` with `r0=-101 (SMC_CMD_REG)`, `r1=SMC_REG_ID_CP15(14,0,0,0)=0x3800`, `r2=24000000`, `r3=0` (Exynos Linux ABI). **Result: CPU hangs inside the monitor** (USB pings time out, hard reset needed). Do not retry as-is.
  - Observation: our USB log is serviced by a `TPL_CALLBACK` timer event, so a dead USB link means the CPU stopped running normal firmware (hang), not a clean exit.


### Finding 29: `TimestampDxe`, ACPI 6.0 `CSRT` + `halextmct.dll`, Persistent OS Log Ring (`0x9E000000`), and Hands-Free BugCheck Capture (Builds #18–#20)
- **Clean `ExitBootServices()` Confirmed (Build #18):** Added `MdeModulePkg/Universal/TimestampDxe/TimestampDxe.inf`; `winload.efi` loaded `boot.wim` (~21 s) and cleanly triggered `ExitBootServices()`.
- **Exynos 5420 Windows ARM32 ACPI 6.0 & HAL Extension Requirements (Builds #19–#20):**
  - Because `CNTFRQ = 0` in Non-Secure SVC and Exynos 5420 S-Boot has no PSCI, replaced `Gtdt.aslc` with `Exynos5420Pkg/AcpiTables/Csrt.aslc` (`VEN_SAMS&DEV_5420`, MCT `0x101C0000`, 24 MHz, GSI 55, shared OS log ring `0x9E000000`), upgraded `Facp.aslc` (ACPI 6.0 rev 6, `ArmBootArch = 0` no PSCI), `Madt.aslc` (ACPI 6.0 rev 4, `CPU0` only, `LocalApicAddress = 0x10482000`, `GICD GicVersion = 2`), `Dsdt.asl` (`CPU0` only), and `PcdAcpiExposedTableVersions = 0x20` (XSDT-only).
  - Carved an uncached 512 KiB persistent OS log ring (`0x9E000000–0x9E07FFFF`, `ExynosOsLog.h`, survives Exynos PMU warm reset with zero DRAM bit-flips) in `chagalllteMem.c` and logged `"UEFI: ExitBootServices\n"` in `UsbFnDxe.c`.
  - Cross-compiled and test-signed ARM32 Thumb `halextmct.dll` (Code Signing + HAL Extension `1.3.6.1.4.1.311.61.5.1` EKUs) in WSL2 and injected `halextmct.dll` + `ControlSet001\Control\OSExtensionDatabase\VEN_SAMS&DEV_5420` into `sources/boot.wim` (`testsigning` + `nointegritychecks` in `BCD`).
  - Instrumenting `halextmct.dll` with `KeRegisterBugCheckCallback` + PMU `SWRESET` (`0x10040400 = 1`) cleanly captured BugCheck **`0x5C (0x200, 0x05250631, 0x1, 0xC000000D)`** (`HAL_INITIALIZATION_FAILED`, `HalpInterruptParseMadt`, `STATUS_INVALID_PARAMETER`).


### Finding 30: Disassembling WinPE 16299 `hal.dll` & ACPI 6.0 Parking Protocol Fix (Build #21)
- Disassembled `HalpInterruptParseMadt` (`0x8002174c`) in WinPE 16299 `hal.dll`: when PSCI is absent (`FACP.ArmBootArch = 0`), `hal.dll` requires **every** enabled MADT GICC entry — even single-core BSP `CPU0` — to set `ParkingProtocolVersion = 1` and a non-zero 4 KiB `ParkedAddress`, returning `STATUS_INVALID_PARAMETER (0xC000000D)` otherwise.
- Reserved 16 KiB (`0x9E080000–0x9E083FFF`, 4 × 4 KiB uncached pages) in `chagalllteMem.c` and set `ParkingProtocolVersion = 1`, `ParkedAddress = 0x9E080000` in `Madt.aslc` (**Build #21**, SHA-256 `2de54770e294217794eba4b4cca0c754a26929a16879cb2911ad3b4d52408bb2`).
- **Live Result:** Cleared `HalInitSystem` Phase 0 completely — Windows initialized GIC-400 + MCT counter, armed the MCT comparator, and fired its first real hardware GIC-400 timer IRQ (`halextmct: irq1!`) before catching BugCheck **`0xD1 (0x40f00000, 0xFF, 0, 0x8153ce75)`** (`DRIVER_IRQL_NOT_LESS_OR_EQUAL` during a UEFI Runtime Service call at `IRQL = 0xFF`).


### Finding 31: Runtime-Safe `DXE_RUNTIME_DRIVER`s + `MctRuntimeTimerLib` — Windows 10 ARM32 WinPE Booted to Live Windows Shell on `SM-T805Y`! (Build #22)
- **Root Cause of `0xD1 (P1 = 0x40f00000)`:** `DXE_RUNTIME_DRIVER`s (specifically `RealTimeClockRuntimeDxe` / `VirtualRealTimeClockLib`) inherited `BaseDebugLibSerialPort` (writing to unmapped physical `LOG_RING` `0x40F00000`) and unvirtualized `MctTimerLib` (reading physical `0x101C0000`) after `SetVirtualAddressMap()`.
- **Fix Implemented:**
  - Added standalone `Exynos5420Pkg/Library/MctRuntimeTimerLib/` (`MctRuntimeTimerLib.c` + `.inf`), marking `0x101C0000` (4 KiB) as `EFI_MEMORY_UC | EFI_MEMORY_RUNTIME`, converting `mMctBase` via `EfiConvertPointer()`, and performing read-only `G_CNT` reads at OS runtime.
  - Updated `[LibraryClasses.common.DXE_RUNTIME_DRIVER]` in `chagalllte.dsc` to use `BaseDebugLibNull`, `BaseSerialPortLibNull`, and `MctRuntimeTimerLib`.
  - **Build #22 Audit & Flash:** SHA-256 `855b0be9bfab674347d44acf0dc29af3cc7fdf9960306c3ed1dfc7cb7ed7f675` (`44/44` DSC/FDF parity, `0` `AARCH64` refs, `0` runtime driver references to `0x40F00000` / `SerialPortWrite`, verified bit-for-bit on `/dev/block/mmcblk0p9`).
- **Live Hardware Milestone:** **Windows 10 ARM32 WinPE (Build 16299) booted all the way to the live Windows Command Prompt shell (`X:\windows\system32>`)** on real Samsung Galaxy Tab S 10.5 LTE (`SM-T805Y`, Exynos 5420) silicon!
- **Power / Current-Draw Note:** When powered only via a 500 mA PC USB port (without a Windows PMIC/charger driver raising USB input current), the 2560×1600 Super AMOLED + Cortex-A15 boot peak can trigger an under-voltage shutdown (black screen right after the Windows logo) if battery voltage sags; connecting a wall power adapter provides sufficient current and boots cleanly into Windows shell.


### Finding 32: 4-Core Cortex-A15 SMP (`MpParkDxe`), Exynos MCT Equality-Comparator Fix, Standalone Auto-Boot (`startup.nsh`), and Unified Log Extractor! (Builds #23–#25)
- **Standalone 4-Core Cortex-A15 SMP Driver (`Exynos5420Pkg/Drivers/MpParkDxe/`):**
  - Implemented `MpParkDxe.c` + `Park.S` + `MpParkDxe.inf` (zero external dependencies, `45/45` DSC/FDF parity), waking cores 1–3 via PMU `ARM_CORE_CONFIGURATION(1..3)` + `SYSRAM_NS` (`0x0207301C`), enabling VFP/NEON (`CPACR`), parking all 4 cores in dedicated **uncached reserved RAM (`0x9E080000–0x9E084FFF`)**, and dynamically publishing the 4-CPU ACPI 6.0 `MADT` (`388` bytes, `acpiview -s APIC`: `0 Errors / 0 Warnings`; static `Madt.aslc` removed from `AcpiTables.inf`).
  - Verified live on `SM-T805Y`: all 3 secondary cores park in `0 us` (`MPIDR=0x80000001..3`, `GIC=1..3`, `ACTLR=0x00000040`), and Windows 10 ARM32 `KeStartAllProcessors` wakes and releases all 4 cores (`procId=1, 2, 3`, `jump=0`, `jmpSeen=~0xA0246008`).
- **Root-Caused & Fixed Exynos 5420 MCT Equality-Comparator Past-Deadline SMP Stall in `halextmct.dll`:**
  - Per-CPU `0x9E000000` trace showed all 4 cores came online, `MctArmTimer` #3 armed pseudo-periodic mode, `irq = 100` fired on CPU 0, and then clock ticks stopped permanently with no BugCheck.
  - **Root cause:** Unlike the ARM Generic Timer (`>=`), Exynos 5420 `MCT_G_COMP0` triggers on **exact equality (`G_CNT == G_COMP0`)**. The upstream `halextmct.c` 10-period catch-up check (`LastCompareValue + PeriodicInterval`) programmed a **past** compare value whenever SMP bring-up delayed IRQs by 1–9 periods, stalling all future timer interrupts permanently.
  - **Fix:** Enforced a minimum `100 µs` (`2400` ticks @ 24 MHz) future lead time in both `MctArmTimer` and `MctAcknowledgeInterrupt`, with post-`WSTAT` counter re-verification so `G_COMP0` can never be programmed in the past. Also removed forced BugCheck auto-reboot (keeping `0x9E000000` logging + `VolUp+VolDown` ~2 s emergency warm-reset chord).
  - **Live Result (Build #25 `a01d6ae4...` + fixed `boot.wim` `02fc5653...`):** **4-core Cortex-A15 Windows 10 ARM32 WinPE booted cleanly into the live Windows shell (`X:\windows\system32>`)** automatically via `startup.nsh` on the wall charger!
- **Unified Diagnostic Log Extractor & Battery Telemetry Proof (`scripts/extract_logs.ps1` + `extract_logs.py`):**
  - Auto-detects UEFI (`1209:0001`) or TWRP/ADB and saves timestamped bundles (`uefi-boot.log`, `oslog.txt`/`oslog.bin`, Exynos 5420 hardware/PMU/mailbox registers, optional `screen.png`, TWRP battery/thermal telemetry, and `/external_sd/winpe_logs/`).
  - Captured live TWRP battery telemetry (`capacity=9% -> 4%`, `voltage_now=3.643V -> 3.620V`, `current_now=-435 mA` discharging on 500 mA PC USB, SoC `56 °C`, battery `38.3 °C`), proving PC-USB shutdowns were low-battery UVLO sag rather than overheating.

### Finding 33 — Build 26 Expanded DSDT & 6 Windows 10 ARM32 Drivers (USB, eMMC, microSD, GPIO, I2C0, Synaptics `s5710` Touch)
- **Expanded DSDT (`Exynos5420Pkg/AcpiTables/Dsdt.asl`, Build 26, `SHA-256: 1d8a6e26...846605`):**
  - Declared all 7 SM-T805Y hardware devices alongside `CPU0..CPU3` (`acpiview -s DSDT`: `Length 941`, `0 Errors / 0 Warnings`):
    - `UFN0` (`EXYN5001`, `0x12000000` `0x10000`, GSI `104`) — Live Windows USB log & debug (`exynosdwc3.sys`, `1209:0001`)
    - `EMMC` (`EXYN5007`, `0x12200000` `0x2000`) — Internal eMMC Storport (`exynosemmc.sys`)
    - `SDC0` (`EXYN5017`, `0x12220000` `0x2000`) — External microSD Storport (`exynossd.sys`)
    - `I2C0` (`EXYN5002`, `_UID 0`, `0x12C60000` `0x100`) — S3C I2C0 touch bus (`exynosi2c.sys`)
    - `GPIO` (`EXYN5003`, `0x13400000`, `0x10440000`, `0x14000000`, 11 bank IRQs `110, 64, 64, 57, 58, 110, 110, 110, 56, 61, 63`) — GpioClx (`exynosgpio.sys`)
    - `BTNS` (`PNP0C40`, pins `18, 37, 26, 27`) — Windows inbox Button Array (`buttonconverter.sys`)
    - `TSC0` (`EXYN5020`, `I2cSerialBus 0x20` on `\_SB.I2C0` + `GpioInt Level ActiveLow` pin `86` / `GPX1(6)`) — Synaptics RMI4 `s5710` touchscreen (`s5710.sys` under `mshidkmdf.sys`)
- **Custom SM-T805Y Synaptics RMI4 `s5710` HID Touchscreen Driver (`s5710.sys`):**
  - Written as a KMDF 1.13 HID lower filter under `mshidkmdf.sys` (`ACPI\EXYN5020` / `ACPI\VEN_EXYN&DEV_5020`), using SPB `I2cSerialBus` 8-bit register read/write and passive-level `GpioInt` ISR (`GPX1_6`), reporting 10-finger multi-touch (`2560×1600`, `227×142 mm`, `x_flip=1, y_flip=1`).
- **Two Windows 10 16299 ARM32 Driver-Loading Root Causes Found & Fixed:**
  1. **Certificate `notBefore` vs `VirtualRealTimeClockLib` `BUILD_EPOCH`:** `VirtualRealTimeClockLib.obj` compiled 5.5 hours before `testsign.crt`'s `notBefore`, causing `WinVerifyTrust` to reject `.cat` packages. Fixed by generating a backdated test driver cert (`2020-01-01..2036-12-31`) installed into `boot.wim`'s `SOFTWARE\Microsoft\SystemCertificates\{ROOT,TrustedPublisher}`. All 6 drivers then returned `DrvLoad: Successfully loaded ... rc=0`.
  2. **`CM_PROB_DRIVER_FAILED_LOAD (0x27)` with `0xC0000018` (`STATUS_CONFLICTING_ADDRESSES`) + `0xE000024B` (`Catalog did not contain file hash`):** Captured from `setupapi.dev.log`. `lld-link /DRIVER` without explicit MSVC WDK flags emitted user-mode PE defaults (`ImageBase=0x00400000`, `FileAlignment=0x200`, missing `LARGEADDRESSAWARE`, `TSAWARE=0x8000`, WDK 19041 `LOADCFG=0xAC`, plus 4KB page-crossing `THUMB_MOV32` relocs), and `mkcat.py` emitted SHA-1 CATv1 instead of SHA-256 CATv2. Fixed by relinking all 6 drivers with `/BASE:0x10000 /ALIGN:0x1000 /FILEALIGN:0x1000 /LARGEADDRESSAWARE /TSAWARE:NO /SUBSYSTEM:NATIVE,10.00 /OSVERSION:10.0 /DYNAMICBASE /NXCOMPAT /FIXED:NO /SECTION:INIT,d`, `-falign-functions=16` (`0` page-crossing relocs), normalizing `LOADCFG` `0xAC -> 0xA0`, and generating signed CATv2 SHA-256 catalogs (`osslsigncode verify -catalog` passed on all 6). Staged & SHA-256 verified on `/external_sd/sources/boot.wim` (`a6670da4...ef0085e`) pending battery charge & live test.

### Finding 34 — Live Windows 10 ARM32 Bring-Up of All 6 Core Drivers & Build 27 (`ACPI0011` + `exynosbtn.sys`)
- **Fixed `/SECTION:INIT,d` → `/SECTION:INIT,erd` (`0x7E` / `0xC0000005`):**
  - Initial `boot.wim` v4 boot hit `SYSTEM_THREAD_EXCEPTION_NOT_HANDLED (0x7E)` (`P1=0xC0000005` inside `exynosdwc3!FxDriverEntry` at `INIT` `+0x8000`) because `/SECTION:INIT,d` stripped `READ + EXECUTE` (`0x60000000`) leaving `0x02000020`. Switching to `/SECTION:INIT,erd` (`0x62000020`, matching inbox `buttonconverter.sys`) resolved it immediately.
- **Live Silicon Verification (All 6 Core Drivers Running Simultaneously in Windows 10 ARM32 Build 16299):**
  - `exynosdwc3.sys` (`ACPI\EXYN5001`): Live Windows USB (`1209:0001`, GSI 104, `DWC3 release 200a up`) streaming `OS_LOG` over USB and supporting remote PMU `SWRESET` recovery reboot via `usbdbg.py poke` (`0x10040808`/`0x1004080C`/`0x10040400`).
  - `exynosgpio.sys` (`ACPI\EXYN5003`): GpioClx + Interrupt Combiner mapped (`14` resources, first GSI `110`).
  - `exynosi2c.sys` (`ACPI\EXYN5002`): S3C `I2C0` at `0x12C60000`, target `0x20` at `100000 Hz`.
  - `s5710.sys` (`ACPI\EXYN5020`): Synaptics `s5710` ready (`F01=0x04/0x0d F12=0x06 mask=0x04 off=0, 2560x1600`), `GPX1/31(6)` active-low `GpioInt` enabled, **live touch input verified** (`first touch report` -> `401 reports delivered`, finger coordinates `1176,1088` → `1227,1070`).
  - `exynossd.sys` (`ACPI\EXYN5017`): `card present at boot, 124735488 blocks, 4-bit, 50000000 Hz` (~`59.5 GiB` microSD, active SCSI reads).
  - `exynosemmc.sys` (`ACPI\EXYN5007`): `eMMC ready, 30777344 blocks (15028 MiB), 8-bit` (active SCSI reads/writes).
- **Build 28 (`3020f15e...4a392e`) & `exynosbtn.sys` Hardware Buttons (LIVE VERIFIED):**
  - Restored `BTNS` to `PNP0C40` in `Dsdt.asl` (inbox `hidinterrupt.inf` pre-claimed `ACPI0011` during `wpeinit`, blocking `exynosbtn.inf` from binding) and updated `exynosdwc3.c` USB strings to `Galaxy Tab S 10.5 Windows log` / `SM-T805Y` (auto-sharing `usbipd` across UEFI and Windows).
  - `exynosbtn.sys` (`34,320` B, KMDF 1.13 HID lower filter for `ACPI\PNP0C40`) bound cleanly and enabled all 4 GPIO edge interrupts (`GPX2(2)` Power, `GPX0/26(5)` Windows/Home, `GPX0/25(2)` Vol+, `GPX0/25(3)` Vol−). Live `OS_LOG` confirmed `down`/`up` events on every button (`exynosbtn: power down/up`, `Windows down/up`, `volume up down/up`, `volume down down/up`).
  - **All 7/7 Windows 10 ARM32 drivers (`exynosdwc3`, `exynosgpio`, `exynosi2c`, `s5710`, `exynosbtn`, `exynossd`, `exynosemmc`) are now 100% live-verified on real SM-T805Y silicon.**
- **Standalone Public GitHub Repository Published:**
  - Created and compile-verified `https://github.com/jmorrisson/edk2-chagalllte` (`main`, `BSD-2-Clause-Patent`) containing standalone `Exynos5420Pkg`, host tools, `PORT.md`, Windows companion patches (`halextmct` + `s5710`), and native `2560×1600` UEFI framebuffer screenshots.

### Finding 35 — Build 29 Battery (`exynosbatt.sys`) & Wi-Fi (`exynoswlan.sys`) Live-Verified (`9/9` Drivers Active)
- **Build 29 (`f6c1d22e...958a0d`):** Added `BAT0` (`EXYN5008`, `0x14010000` `0x1000`) and `WLAN` (`EXYN5009`, `0x12210000` `0x1000`, GSI `108`) to `Dsdt.asl`.
- **Battery (`exynosbatt.sys`, `46,608` B, KMDF 1.13):**
  - Verified live against SM-T805Y's `MAX17050` fuel gauge (`GPB0_3/4`, bus 18) and `MAX77888` charger/MUIC (`GPB3_6/7`, bus 17): `MAX17050 version 0x00ac`, `MAX77888 PMIC_ID 0x09 0x04`, `306 / 7500 mAh`, `USB cable: input limit 475 mA, charge current 480 mA, VBUS 3`, registered with `battc.sys`.
- **Wi-Fi (`exynoswlan.sys`, `62,992` B, NDIS 6.30):**
  - Verified live against SM-T805Y's Broadcom `BCM4354` (`dw_mmc1`, `GPY7_7` `WLAN_EN`, `GPC1` SDIO, GSI `108`): downloaded `bcmdhd_sta.bin` (`533,810` B) + `nvram_net.txt_4354_a1` (`2,740` B), `firmware wl0: Feb 27 2015 19:14:03 version 7.26.5.18 (r533009) FWID 01-dac4c31b`, `adapter ready, card interrupt on`.
- **All `9/9` Windows 10 ARM32 drivers are now live-verified on real SM-T805Y silicon.**

---

## Artifacts, Architecture, Memory Map & Remaining TODOs

| Document | Description |
|---|---|
| [Implementation Plan](docs/implementation_plan.md) | Current Build 27 + `exynosbtn.sys` completion plan and repo sync steps |
| [Task List & Remaining TODOs](docs/task.md) | Completed milestones and remaining verification checklist |
| [Architectural Walkthrough](docs/walkthrough.md) | End-to-end boot flow (S-Boot → zImage Sanitizer → EDK2 → 4-core Windows 10 ARM32) and driver stack |
| [Memory Map & MMIO Reference](docs/memory_map.md) | Complete SM-T805Y DRAM layout, reserved/excluded regions, and Exynos 5420 MMIO/IRQ table |
