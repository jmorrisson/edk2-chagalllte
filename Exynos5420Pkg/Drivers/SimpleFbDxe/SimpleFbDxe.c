/** @file
  Standalone Graphics Output Protocol (GOP) Driver for Samsung Galaxy Tab S 10.5 LTE
  (SM-T805Y / chagalllte / Exynos 5420).

  Reuses S-Boot's pre-initialized FIMD1 / MIPI-DSI1 framebuffer:
    BaseAddress : 0x67000000 (s3cfb.bootloaderfb=0x67000000)
    Resolution  : 2560 x 1600, 32 bpp (BGRA8888), Stride = 2560 pixels (10240 bytes)
    Active Size : 0x00FA0000 bytes (16,384,000 bytes)

  Troubleshooting Color Inversion:
    If blue UI highlights render as orange/red on the Super AMOLED panel, set
    SIMPLEFB_SWAP_RB to 1 below to switch PixelBlueGreenRedReserved8BitPerColor
    to PixelRedGreenBlueReserved8BitPerColor and swap R/B channels in Blt().

  Copyright (c) 2026, Exynos5420Pkg Contributors. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiDxe.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/GraphicsOutput.h>
#include <ExynosLogRing.h>

// Set to 1 if red and blue channels appear swapped on the AMOLED panel.
#define SIMPLEFB_SWAP_RB  0

// FIMD1 hardware TE trigger (SM-T805Y S6TNMR7 AMOLED, CONFIG_FB_HW_TRIGGER=y)
#define EXYNOS5420_FIMD1_BASE           0x14400000U
#define FIMD1_VIDCON0_OFFSET            0x0000U
#define FIMD1_TRIGCON_OFFSET            0x201A4U
#define FIMD1_TRIGCON_HWTRIGEN_PER_RGB  BIT31
#define FIMD1_TRIGCON_HWTRGMASK         BIT4
#define FIMD1_TRIGCON_HWTRGEN           BIT3
#define FIMD1_TRIGCON_SW_MASK           (BIT1 | BIT0)

STATIC
VOID
SimpleFbTriggerRefresh (
  VOID
  )
{
  UINT32  Trig;

  Trig  = MmioRead32 (EXYNOS5420_FIMD1_BASE + FIMD1_TRIGCON_OFFSET);
  Trig &= ~FIMD1_TRIGCON_SW_MASK;
  Trig |= FIMD1_TRIGCON_HWTRIGEN_PER_RGB | FIMD1_TRIGCON_HWTRGMASK | FIMD1_TRIGCON_HWTRGEN;
  MmioWrite32 (EXYNOS5420_FIMD1_BASE + FIMD1_TRIGCON_OFFSET, Trig);
}

#pragma pack(1)
typedef struct {
  VENDOR_DEVICE_PATH          DisplayDeviceNode;
  EFI_DEVICE_PATH_PROTOCOL    End;
} SIMPLEFB_DEVICE_PATH;
#pragma pack()

STATIC SIMPLEFB_DEVICE_PATH  mSimpleFbDevicePath = {
  {
    {
      HARDWARE_DEVICE_PATH,
      HW_VENDOR_DP,
      {
        (UINT8)(sizeof (VENDOR_DEVICE_PATH)),
        (UINT8)((sizeof (VENDOR_DEVICE_PATH)) >> 8)
      }
    },
    // Unique vendor GUID for Exynos 5420 SimpleFb GOP
    { 0x5420fb01, 0x805a, 0x4c68, { 0x9b, 0x10, 0x67, 0x00, 0x00, 0x00, 0x25, 0x60 } }
  },
  {
    END_DEVICE_PATH_TYPE,
    END_ENTIRE_DEVICE_PATH_SUBTYPE,
    {
      (UINT8)(sizeof (EFI_DEVICE_PATH_PROTOCOL)),
      (UINT8)((sizeof (EFI_DEVICE_PATH_PROTOCOL)) >> 8)
    }
  }
};

STATIC EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  mSimpleFbModeInfo;
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE     mSimpleFbMode;

static inline
UINT32
BltPixelToFbPixel (
  IN EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Pixel
  )
{
#if SIMPLEFB_SWAP_RB
  return ((UINT32)Pixel.Red) |
         (((UINT32)Pixel.Green) << 8) |
         (((UINT32)Pixel.Blue) << 16) |
         (0xFFU << 24);
#else
  return ((UINT32)Pixel.Blue) |
         (((UINT32)Pixel.Green) << 8) |
         (((UINT32)Pixel.Red) << 16) |
         (0xFFU << 24);
#endif
}

static inline
EFI_GRAPHICS_OUTPUT_BLT_PIXEL
FbPixelToBltPixel (
  IN UINT32  RawPixel
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL  Pixel;

#if SIMPLEFB_SWAP_RB
  Pixel.Red      = (UINT8)(RawPixel & 0xFF);
  Pixel.Green    = (UINT8)((RawPixel >> 8) & 0xFF);
  Pixel.Blue     = (UINT8)((RawPixel >> 16) & 0xFF);
  Pixel.Reserved = 0;
#else
  Pixel.Blue     = (UINT8)(RawPixel & 0xFF);
  Pixel.Green    = (UINT8)((RawPixel >> 8) & 0xFF);
  Pixel.Red      = (UINT8)((RawPixel >> 16) & 0xFF);
  Pixel.Reserved = 0;
#endif
  return Pixel;
}

/**
  Returns information for an available graphics mode.
**/
EFI_STATUS
EFIAPI
SimpleFbQueryMode (
  IN  EFI_GRAPHICS_OUTPUT_PROTOCOL          *This,
  IN  UINT32                                ModeNumber,
  OUT UINTN                                 *SizeOfInfo,
  OUT EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  **Info
  )
{
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION  *ModeInfo;

  if ((This == NULL) || (SizeOfInfo == NULL) || (Info == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (ModeNumber >= This->Mode->MaxMode) {
    return EFI_INVALID_PARAMETER;
  }

  ModeInfo = AllocateCopyPool (
               sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION),
               &mSimpleFbModeInfo
               );
  if (ModeInfo == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *SizeOfInfo = sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION);
  *Info       = ModeInfo;
  return EFI_SUCCESS;
}

STATIC BOOLEAN  mFbHandedOff = FALSE;

STATIC
VOID
SimpleFbEnsureHandoff (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL  *This
  )
{
  if (!mFbHandedOff) {
    mFbHandedOff = TRUE;
    LogRingHandoffFramebuffer ();
    SetMem32 (
      (VOID *)(UINTN)This->Mode->FrameBufferBase,
      This->Mode->FrameBufferSize,
      0xFF000000
      );
    WriteBackDataCacheRange (
      (VOID *)(UINTN)This->Mode->FrameBufferBase,
      This->Mode->FrameBufferSize
      );
    SimpleFbTriggerRefresh ();
  }
}

/**
  Set the video device into the specified mode and clear the framebuffer.
**/
EFI_STATUS
EFIAPI
SimpleFbSetMode (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL  *This,
  IN UINT32                        ModeNumber
  )
{
  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (ModeNumber >= This->Mode->MaxMode) {
    return EFI_UNSUPPORTED;
  }

  // Hand off the framebuffer from the early boot-log console to UEFI GOP cleanly
  mFbHandedOff = TRUE;
  LogRingHandoffFramebuffer ();

  // Clear framebuffer to black on mode set and clean cache so FIMD1 DMA sees it
  SetMem32 (
    (VOID *)(UINTN)This->Mode->FrameBufferBase,
    This->Mode->FrameBufferSize,
    0xFF000000
    );
  WriteBackDataCacheRange (
    (VOID *)(UINTN)This->Mode->FrameBufferBase,
    This->Mode->FrameBufferSize
    );
  SimpleFbTriggerRefresh ();

  return EFI_SUCCESS;
}

/**
  Blt a rectangle of pixels on the graphics screen.
**/
EFI_STATUS
EFIAPI
SimpleFbBlt (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL       *This,
  IN OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *BltBuffer OPTIONAL,
  IN EFI_GRAPHICS_OUTPUT_BLT_OPERATION  BltOperation,
  IN UINTN                              SourceX,
  IN UINTN                              SourceY,
  IN UINTN                              DestinationX,
  IN UINTN                              DestinationY,
  IN UINTN                              Width,
  IN UINTN                              Height,
  IN UINTN                              Delta OPTIONAL
  )
{
  UINT32      *FbBase;
  UINTN       ScreenWidth;
  UINTN       ScreenHeight;
  UINTN       PixelsPerScanLine;
  UINTN       BltRowPixels;
  UINTN       Row;
  UINTN       Col;
  EFI_TPL     OldTpl;
  EFI_STATUS  Status;
  BOOLEAN     DirtyFb;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  SimpleFbEnsureHandoff (This);

  if ((UINT32)BltOperation >= EfiGraphicsOutputBltOperationMax) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Width == 0) || (Height == 0)) {
    return EFI_SUCCESS;
  }

  FbBase            = (UINT32 *)(UINTN)This->Mode->FrameBufferBase;
  ScreenWidth       = This->Mode->Info->HorizontalResolution;
  ScreenHeight      = This->Mode->Info->VerticalResolution;
  PixelsPerScanLine = This->Mode->Info->PixelsPerScanLine;
  Status            = EFI_SUCCESS;
  DirtyFb           = FALSE;

  if (Delta == 0) {
    BltRowPixels = Width;
  } else {
    BltRowPixels = Delta / sizeof (EFI_GRAPHICS_OUTPUT_BLT_PIXEL);
  }

  // Raise to TPL_NOTIFY so periodic timer callbacks cannot interleave framebuffer writes
  OldTpl = gBS->RaiseTPL (TPL_NOTIFY);

  switch (BltOperation) {
    case EfiBltVideoFill:
      if ((BltBuffer == NULL) ||
          (DestinationX + Width > ScreenWidth) ||
          (DestinationY + Height > ScreenHeight))
      {
        Status = EFI_INVALID_PARAMETER;
        break;
      }

      {
        UINT32  FillColor = BltPixelToFbPixel (*BltBuffer);
        for (Row = 0; Row < Height; Row++) {
          UINT32  *Dst = FbBase + ((DestinationY + Row) * PixelsPerScanLine) + DestinationX;
          SetMem32 (Dst, Width * sizeof (UINT32), FillColor);
        }
      }
      DirtyFb = TRUE;
      break;

    case EfiBltVideoToBltBuffer:
      if ((BltBuffer == NULL) ||
          (SourceX + Width > ScreenWidth) ||
          (SourceY + Height > ScreenHeight))
      {
        Status = EFI_INVALID_PARAMETER;
        break;
      }

      for (Row = 0; Row < Height; Row++) {
        UINT32                         *Src = FbBase + ((SourceY + Row) * PixelsPerScanLine) + SourceX;
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *Dst = BltBuffer + ((DestinationY + Row) * BltRowPixels) + DestinationX;
        for (Col = 0; Col < Width; Col++) {
          Dst[Col] = FbPixelToBltPixel (Src[Col]);
        }
      }
      break;

    case EfiBltBufferToVideo:
      if ((BltBuffer == NULL) ||
          (DestinationX + Width > ScreenWidth) ||
          (DestinationY + Height > ScreenHeight))
      {
        Status = EFI_INVALID_PARAMETER;
        break;
      }

      for (Row = 0; Row < Height; Row++) {
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL  *Src = BltBuffer + ((SourceY + Row) * BltRowPixels) + SourceX;
        UINT32                         *Dst = FbBase + ((DestinationY + Row) * PixelsPerScanLine) + DestinationX;
#if SIMPLEFB_SWAP_RB
        for (Col = 0; Col < Width; Col++) {
          Dst[Col] = BltPixelToFbPixel (Src[Col]);
        }
#else
        CopyMem (Dst, Src, Width * sizeof (UINT32));
#endif
      }
      DirtyFb = TRUE;
      break;

    case EfiBltVideoToVideo:
      if ((SourceX + Width > ScreenWidth) || (SourceY + Height > ScreenHeight) ||
          (DestinationX + Width > ScreenWidth) || (DestinationY + Height > ScreenHeight))
      {
        Status = EFI_INVALID_PARAMETER;
        break;
      }

      if (DestinationY > SourceY) {
        // Copy bottom-to-top to handle overlapping regions safely
        for (Row = Height; Row > 0; Row--) {
          UINT32  *Src = FbBase + ((SourceY + Row - 1) * PixelsPerScanLine) + SourceX;
          UINT32  *Dst = FbBase + ((DestinationY + Row - 1) * PixelsPerScanLine) + DestinationX;
          CopyMem (Dst, Src, Width * sizeof (UINT32));
        }
      } else {
        for (Row = 0; Row < Height; Row++) {
          UINT32  *Src = FbBase + ((SourceY + Row) * PixelsPerScanLine) + SourceX;
          UINT32  *Dst = FbBase + ((DestinationY + Row) * PixelsPerScanLine) + DestinationX;
          CopyMem (Dst, Src, Width * sizeof (UINT32));
        }
      }
      DirtyFb = TRUE;
      break;

    default:
      Status = EFI_INVALID_PARAMETER;
      break;
  }

  if (DirtyFb) {
    // Clean only the modified scanlines so FIMD1 DMA reads coherent pixels without flushing all 16 MB
    WriteBackDataCacheRange (
      FbBase + (DestinationY * PixelsPerScanLine),
      Height * PixelsPerScanLine * sizeof (UINT32)
      );
  }

  gBS->RestoreTPL (OldTpl);
  return Status;
}

STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  mSimpleFbGop = {
  SimpleFbQueryMode,
  SimpleFbSetMode,
  SimpleFbBlt,
  &mSimpleFbMode
};

/**
  Driver Entry Point: Install DevicePath and GOP over the S-Boot framebuffer.
**/
EFI_STATUS
EFIAPI
SimpleFbDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;
  UINT32      Width;
  UINT32      Height;
  UINT32      Stride;
  UINT32      Bpp;
  UINT32      FbBase;
  UINTN       FbSize;

  FbBase = FixedPcdGet32 (PcdFbBaseAddress);
  Width  = FixedPcdGet32 (PcdFbWidth);
  Height = FixedPcdGet32 (PcdFbHeight);
  Stride = FixedPcdGet32 (PcdFbStride);
  Bpp    = FixedPcdGet32 (PcdFbBpp);
  FbSize = (UINTN)Stride * (UINTN)Height * ((UINTN)Bpp / 8);

  ZeroMem (&mSimpleFbModeInfo, sizeof (mSimpleFbModeInfo));
  mSimpleFbModeInfo.Version              = 0;
  mSimpleFbModeInfo.HorizontalResolution = Width;
  mSimpleFbModeInfo.VerticalResolution   = Height;
#if SIMPLEFB_SWAP_RB
  mSimpleFbModeInfo.PixelFormat          = PixelRedGreenBlueReserved8BitPerColor;
#else
  mSimpleFbModeInfo.PixelFormat          = PixelBlueGreenRedReserved8BitPerColor;
#endif
  mSimpleFbModeInfo.PixelsPerScanLine    = Stride;

  mSimpleFbMode.MaxMode         = 1;
  mSimpleFbMode.Mode            = 0;
  mSimpleFbMode.Info            = &mSimpleFbModeInfo;
  mSimpleFbMode.SizeOfInfo      = sizeof (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION);
  mSimpleFbMode.FrameBufferBase = (EFI_PHYSICAL_ADDRESS)FbBase;
  mSimpleFbMode.FrameBufferSize = FbSize;

  // Leave early PrePi/DXE framebuffer boot log visible until GraphicsConsoleDxe calls SetMode/Blt.
  WriteBackDataCacheRange ((VOID *)(UINTN)FbBase, FbSize);
  SimpleFbTriggerRefresh ();

  Handle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiDevicePathProtocolGuid,
                  &mSimpleFbDevicePath,
                  &gEfiGraphicsOutputProtocolGuid,
                  &mSimpleFbGop,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "SimpleFbDxe: Failed to install GOP: %r\n", Status));
    return Status;
  }

  DEBUG ((
    DEBUG_INFO,
    "SimpleFbDxe: Installed %ux%u@%ubpp GOP at 0x%08x (size 0x%x)\n",
    Width,
    Height,
    Bpp,
    FbBase,
    (UINT32)FbSize
    ));

  return EFI_SUCCESS;
}
