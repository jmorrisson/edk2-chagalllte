/** @file
  Differentiated System Description Table (DSDT) for Samsung Galaxy Tab S 10.5 LTE
  (SM-T805Y / chagalllte / Exynos 5420, ARM32).

  Devices declared for Windows 10 ARM32 (Build 26):
    - CPU0..CPU3 : 4-core Cortex-A15 (matching MpParkDxe dynamic MADT UIDs 0..3)
    - UFN0       : Exynos 5420 USB 3.0 DRD0 / DWC3 live log & debug (EXYN5001)
    - EMMC       : Internal eMMC on dw_mmc0 (EXYN5007)
    - SDC0       : External microSD on dw_mmc2 (EXYN5017)
    - I2C0       : S3C I2C0 touch bus (EXYN5002, UID 0)
    - GPIO       : Exynos 5420 GPIO + Interrupt Combiner (EXYN5003)
    - BTNS       : Windows inbox Button Array (PNP0C40: Power/Home/VolUp/VolDown)
    - TSC0       : Synaptics RMI4 s5710 touchscreen (EXYN5020, I2C0 0x20 + GPX1_6)

  Copyright (c) 2026, Exynos5420Pkg Contributors. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

DefinitionBlock ("Dsdt.aml", "DSDT", 2, "SAMSNG", "CHAGALL ", 0x20261226)
{
  Scope (\_SB)
  {
    //
    // Four Cortex-A15 cores of cluster 0 (matching MpParkDxe MADT UIDs 0..3).
    //
    Device (CPU0)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
    }

    Device (CPU1)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 1)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
    }

    Device (CPU2)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 2)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
    }

    Device (CPU3)
    {
      Name (_HID, "ACPI0007")
      Name (_UID, 3)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
    }

    //
    // USB3.0 DRD0 (Synopsys DWC3) peripheral mode: live Windows USB log & debug
    // channel (exynosdwc3.sys, 1209:0001). UEFI UsbFnDxe leaves clocks & PHY on;
    // SPI 72 = GSI 104.
    //
    Device (UFN0)
    {
      Name (_HID, "EXYN5001")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x12000000, 0x00010000)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 104 }
      })
    }

    //
    // Internal eMMC on dw_mmc channel 0 (exynosemmc.sys, Storport, polled IDMAC).
    // Window includes eMMCP SMU at +0x1000. UEFI DwMmcHcDxe leaves clocks/pins on.
    //
    Device (EMMC)
    {
      Name (_HID, "EXYN5007")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x12200000, 0x00002000)
      })
    }

    //
    // External microSD slot on dw_mmc channel 2 (exynossd.sys, Storport, polled IDMAC).
    // UEFI DwMmcHcDxe enables S2MPS11 LDO13/LDO19 (2.8V) and leaves them on;
    // exynossd manages GPC2 pins, GPY2(0) TF_EN, GPX2(4) CD, and sclk_dwmci2.
    //
    Device (SDC0)
    {
      Name (_HID, "EXYN5017")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x12220000, 0x00002000)
      })
    }

    //
    // S3C I2C0 (exynosi2c.sys, SpbCx polled): Synaptics s5710 touchscreen bus.
    // UEFI TouchDxe leaves GPB3(0,1) SFN2 and I2C0 clock gate active.
    //
    Device (I2C0)
    {
      Name (_HID, "EXYN5002")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x12C60000, 0x00000100)
      })
    }

    //
    // Exynos 5420 GPIO controller & Interrupt Combiner (exynosgpio.sys, GpioClx):
    //   bank 0  (0..7)  : GPD1              GSI 110
    //   bank 1  (8..15) : GPX3 (EINT16-31)  GSI 64
    //   bank 2  (16..23): GPX2 (EINT16-31)  GSI 64  (Power = GPX2_2 = pin 18)
    //   bank 3  (24..31): GPX0/comb25       GSI 57  (VolUp = 26, VolDown = 27)
    //   bank 4  (32..39): GPX0/comb26       GSI 58  (Home  = GPX0_5 = pin 37)
    //   bank 5  (40..47): GPG0 (LB)         GSI 110 (I/O only)
    //   bank 6  (48..55): GPJ4 (LB)         GSI 110 (I/O only)
    //   bank 7  (56..63): GPY7              GSI 110 (I/O only)
    //   bank 8  (64..71): GPX0/comb24       GSI 56  (EINT1)
    //   bank 9  (72..79): GPX1/comb29       GSI 61  (EINT10-11)
    //   bank 10 (80..87): GPX1/comb31       GSI 63  (Touch ATTN = GPX1_6 = pin 86)
    //
    Device (GPIO)
    {
      Name (_HID, "EXYN5003")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x13400000, 0x00020000)
        Memory32Fixed (ReadWrite, 0x10440000, 0x00001000)
        Memory32Fixed (ReadWrite, 0x14000000, 0x00001000)
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 110 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 64 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 64 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 57 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 58 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 110 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 110 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 110 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 56 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 61 }
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared) { 63 }
      })
    }

    //
    // Hardware buttons as a Windows GPIO button device. WinPE/Win10 ARM inbox
    // hidinterrupt.sys (hidinterrupt.inf) binds ACPI\ACPI0011 (NOT PNP0C40) and
    // reads GpioInt resources in the order: Power, Windows (home), Vol Up, Vol Down.
    // Power GPX2_2=18, Home GPX0_5=37, VolUp GPX0_2=26, VolDown GPX0_3=27.
    //
    Device (BTNS)
    {
      Name (_HID, "ACPI0011")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        GpioInt (Edge, ActiveBoth, ExclusiveAndWake, PullUp, 0, "\\_SB.GPIO") { 18 }
        GpioInt (Edge, ActiveBoth, Exclusive, PullUp, 0, "\\_SB.GPIO") { 37 }
        GpioInt (Edge, ActiveBoth, Exclusive, PullUp, 0, "\\_SB.GPIO") { 26 }
        GpioInt (Edge, ActiveBoth, Exclusive, PullUp, 0, "\\_SB.GPIO") { 27 }
      })
    }

    //
    // Synaptics RMI4 s5710 touchscreen (s5710.sys under mshidkmdf.sys):
    // I2C0 7-bit address 0x20 + active-low ATTN on GPX1(6) (EINT14, pin 86).
    // UEFI TouchDxe powers S2MPS11 LDO24 (3.3V) & LDO32 (1.9V) and leaves them on.
    //
    Device (TSC0)
    {
      Name (_HID, "EXYN5020")
      Name (_UID, 0)
      Method (_STA, 0, NotSerialized) { Return (0x0F) }
      Name (_CRS, ResourceTemplate () {
        I2cSerialBus (0x20, ControllerInitiated, 100000, AddressingMode7Bit, "\\_SB.I2C0", 0, ResourceConsumer)
        GpioInt (Level, ActiveLow, Exclusive, PullNone, 0, "\\_SB.GPIO") { 86 }
      })
    }
  }
}
