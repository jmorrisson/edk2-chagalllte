# Task Checklist & Remaining TODOs — SM-T805Y (`chagalllte`)

## Completed Milestones
- [x] **Standalone ARM32 EDK2 UEFI (`Exynos5420Pkg`):** `45/45` DSC/FDF parity, `0` external Exynos repo deps, boots directly from S-Boot (`mmcblk0p9`).
- [x] **4-Core Cortex-A15 SMP (`MpParkDxe` + `halextmct.c` equality-comparator fix):** `CPUs online: 4  Arch: ARM` in Windows 10 ARM32 Build 16299.
- [x] **Build 27 Expanded `Dsdt.asl`:** `CPU0..3`, `UFN0`, `EMMC`, `SDC0`, `I2C0`, `GPIO`, `BTNS` (`ACPI0011`), `TSC0` (`EXYN5020`), `acpiview -s DSDT`: `0 Errors / 0 Warnings`.
- [x] **Win10 16299 ARM32 Cross-Build & CATv2 Signing Pipeline:** Fixed `/SECTION:INIT,erd`, `/BASE:0x10000`, `/ALIGN:0x1000`, `/FILEALIGN:0x1000`, `LOADCFG=0xA0`, `-falign-functions=16`, backdated cert (`2020–2036`), and CATv2 SHA-256 catalogs.
- [x] **Live-Verified Windows Drivers (9/9):**
  - [x] `exynosdwc3.sys` — Live Windows USB log & debug (`1209:0001`, `SM-T805Y`) + PMU recovery reboot.
  - [x] `exynosgpio.sys` — GpioClx + Combiner.
  - [x] `exynosi2c.sys` — SpbCx `I2C0` @ `100 kHz`.
  - [x] `s5710.sys` — Synaptics RMI4 `s5710` 10-finger touch (live cursor & drag verified).
  - [x] `exynosbtn.sys` — Hardware buttons (`PNP0C40`): Power, Home/Win, Vol+, Vol− all live-verified (`down`/`up`).
  - [x] `exynosbatt.sys` — Battery (`EXYN5008`): `MAX17050` fuel gauge + `MAX77888` charger/MUIC registered with `battc.sys`.
  - [x] `exynoswlan.sys` — Wi-Fi (`EXYN5009`): Broadcom `BCM4354` (`0x4354 rev 1`) FullMAC SDIO adapter ready (`wl0`, card IRQ on).
  - [x] `exynossd.sys` — microSD Storport (`59.5 GiB`, 4-bit @ 50 MHz).
  - [x] `exynosemmc.sys` — Internal eMMC Storport (`14.7 GiB`, 8-bit).
- [x] **Public GitHub Repository:** Published & compile-verified at `https://github.com/jmorrisson/edk2-chagalllte`.

## Remaining TODOs
- [ ] *(Optional future)* Display KMDOD (`exynosdisp2`) / Battery (`exynosbatt`) / Wi-Fi (`exynoswlan`) bring-up.
