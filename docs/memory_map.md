# SM-T805Y (`chagalllte`, Exynos 5420) Memory Map & MMIO Notes

## 1. DRAM Layout (`chagalllteMem.c`)
Physical DRAM ranges declared in UEFI (`3.0 GiB` LPDDR3, with TrustZone/secure carveouts excluded).

| Physical Range | Size | Cache Attr | Purpose / Owner |
|---|---|---|---|
| `0x20008000 – 0x20008FFF` | `4 KiB` | XIP / Uncached | 4 KB ARM32 zImage sanitizer stub (`pack_bootimg.py`) |
| `0x20009000 – 0x20208FFF` | `2 MiB` | Write-Back | `CHAGALLLTE_UEFI.fd` XIP image (`FD` base) |
| `0x40000000 – 0x40EFFFFF` | `15 MiB` | Write-Back | Low DRAM (UEFI pool / boot allocations) |
| `0x40F00000 – 0x410FFFFF` | `2 MiB` | Uncached / Reserved | `LOG_RING` (`'LOGR'`) — UEFI boot log ring (`SerialPortLib`, never touched by `DXE_RUNTIME_DRIVER`) |
| `0x46000000 – 0x46FA0000` | `~15.6 MiB` | Write-Combining | `SimpleFbDxe` GOP framebuffer (`2560×1600×32` bpp BGRA, stride `2560`) |
| `0x60000000 – 0x603FFFFF` | `4 MiB` | **Excluded** | TrustZone / secure carveout (access causes synchronous external abort) |
| `0x9E000000 – 0x9E07FFFF` | `512 KiB` | Uncached / Reserved | `OS_LOG` (`'OSLG'`) — Persistent UEFI ring buffer (`ExynosOsLog.h`) |
| `0x9E080000 – 0x9E084FFF` | `20 KiB` | Uncached / Reserved | `MpParkDxe`: `0x9E080000` = `Park.S` stub (`4 KiB`), `0x9E081000..0x9E084FFF` = CPU0..CPU3 4 KiB mailboxes |
| `0x9F000000 – 0xBFFFFFFF` | `528 MiB` | **Excluded** | TZASC / modem / secure DRAM hole |

> **Important:** `MctRuntimeTimerLib` marks `0x101C0000` (`4 KiB`) as `EFI_MEMORY_UC | EFI_MEMORY_RUNTIME`, converts its pointer in `EVT_SIGNAL_VIRTUAL_ADDRESS_CHANGE`, and performs read-only `G_CNT` reads at OS runtime. All `DXE_RUNTIME_DRIVER` modules use `BaseDebugLibNull` + `BaseSerialPortLibNull` so nothing touches `0x40F00000` after `ExitBootServices`.

---

## 2. Verified Exynos 5420 MMIO & Interrupt Map (`SM-T805Y`)

| Peripheral | Physical Base | Size | GIC / Combiner IRQ | UEFI Driver / Component |
|---|---|---|---|---|
| **SYSRAM (Non-Secure)** | `0x02073000` | `4 KiB` | — | `MpParkDxe` (`+0x1C` secondary boot vector) |
| **CMU (Clock Mgmt)** | `0x10010000` | `192 KiB` | — | `CpuFreqDxe`, `DwMmcHcDxe`, `TouchDxe` |
| **PMU (Power Mgmt)** | `0x10040000` | `64 KiB` | — | `ExynosResetLib`, `MpParkDxe` (`INFORM2=0x808`, `INFORM3=0x80C`, `SWRESET=0x400`) |
| **TMU (Thermal)** | `0x10060000` | `64 KiB` | — | `extract_logs.py --tmu` (CPU0..3 + GPU `0x100A0000`) |
| **Interrupt Combiner** | `0x10440000` | `4 KiB` | — | EINT0..15 combiner groups 24–31 |
| **GIC-400 (GICD / GICC)** | `0x10481000` / `0x10482000` | `4 KiB` each | — | `ArmGicDxe`, `MpParkDxe` (`MADT`, `GICH=0x10484000`, `GICV=0x10486000`) |
| **Exynos MCT** | `0x101C0000` | `4 KiB` | GSI `100` | `MctTimerDxe`, `MctRuntimeTimerLib` |
| **Watchdog (WDT)** | `0x101D0000` | `4 KiB` | — | Disabled in `pack_bootimg.py` zImage sanitizer (`WTCON`) |
| **USB 3.0 DRD0 (DWC3)** | `0x12000000` | `64 KiB` | GSI `104` (SPI 72) | `UsbFnDxe` + `UsbLogDxe` (`PHY 0x12100000`) |
| **dw_mmc0 (eMMC)** | `0x12200000` | `8 KiB` | Polled IDMAC | `DwMmcHcDxe[0]` (includes eMMCP SMU `+0x1200`) |
| **dw_mmc2 (microSD)** | `0x12220000` | `8 KiB` | Polled IDMAC | `DwMmcHcDxe[2]` (`GPC2`, `GPY2_0`, `GPX2_4`) |
| **S3C I2C0 (Touch)** | `0x12C60000` | `4 KiB` | Polled | `TouchDxe` (`0x20` on `GPB3_0/1`) |
| **HSI2C3 (S2MPS11 PMIC)** | `0x12CD0000` | `4 KiB` | Polled | `CpuFreqDxe` (`BUCK2`), `DwMmcHcDxe` (`LDO13/19`), `TouchDxe` (`LDO24/32`), addr `0x66` |
| **GPIO RT + T** | `0x13400000` | `128 KiB` | GSIs `110,64,57,58,56,61,63` | `KeypadDxe`, `TouchDxe` |
| **GPIO LB** | `0x14000000` | `4 KiB` | — | Board GPIO (`GPG0`, `GPJ4`) |
| **GPIO B (GPB2/GPB3)** | `0x14010000` | `4 KiB` | — | `CpuFreqDxe`, `TouchDxe` (`GPB2` HSI2C3, `GPB3` I2C0) |
| **FIMD1 (Display)** | `0x14400000` | `256 KiB` | — | `SimpleFbDxe` / `chagalllteLib` (`TRIGCON +0x201A4`) |
