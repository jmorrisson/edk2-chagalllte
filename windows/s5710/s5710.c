/** @file
  Synaptics RMI4 / DSX (s5710) HID touchscreen lower filter for Samsung
  Galaxy Tab S 10.5 LTE (SM-T805Y / chagalllte / Exynos 5420), Windows 10 ARM32.

  Loaded as LowerFilters under mshidkmdf.sys (ACPI\EXYN5020):
    - I2cSerialBus 0x20 on \_SB.I2C0 (exynosi2c, S3C I2C0 @ 0x12C60000)
    - GpioInt Level ActiveLow Exclusive PullNone pin 86 (GPX1(6) = EINT14)
      on \_SB.GPIO (exynosgpio)
    - Coordinates: 0..2559 x 0..1599 (x_flip = TRUE, y_flip = TRUE), 10 fingers

  UEFI TouchDxe powers on S2MPS11 LDO24 (3.3V) & LDO32 (1.9V) and configures
  GPB3(0,1) + I2C0 and leaves them active for Windows.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <ntddk.h>
#include <wdf.h>
#include <hidport.h>
#include <spb.h>
#define RESHUB_USE_HELPER_ROUTINES
#include <reshub.h>
#include "oslog.h"

#define S5710_PAGE_SELECT     0xFF
#define S5710_PDT_START       0xE9
#define S5710_PDT_END         0x05

#define S5710_MAX_X           2559
#define S5710_MAX_Y           1599
#define MAX_CONTACTS          10

#define REPORTID_TOUCH        1
#define REPORTID_MAXCOUNT     2

enum {
  S5710_STEP_NO_CONNECTION = 1,
  S5710_STEP_OPEN_TARGET,
  S5710_STEP_PAGE_SELECT,
  S5710_STEP_PDT_SCAN,
  S5710_STEP_NO_F01_F12,
  S5710_STEP_INTERRUPT,
};

#include <pshpack1.h>
typedef struct {
  UCHAR   Tip;            // bit 0
  UCHAR   ContactId;
  USHORT  X;
  USHORT  Y;
} HID_CONTACT;

typedef struct {
  UCHAR        ReportId;
  HID_CONTACT  Contacts[MAX_CONTACTS];
  UCHAR        ContactCount;
} HID_TOUCH_REPORT;

typedef struct {
  UCHAR  ReportId;
  UCHAR  MaxCount;
} HID_MAXCOUNT_REPORT;
#include <poppack.h>

//
// 10.5" 16:10 Super AMOLED panel: 2560x1600 (0..2559 x 0..1599),
// physical size 227 x 142 mm (2270 x 1420 in 0.01 cm).
//
#define FINGER(n) \
    0x05, 0x0D,                    /*   Usage Page (Digitizer)          */ \
    0x09, 0x22,                    /*   Usage (Finger)                  */ \
    0xA1, 0x02,                    /*   Collection (Logical)            */ \
    0x15, 0x00,                    /*     Logical Minimum (0)           */ \
    0x25, 0x01,                    /*     Logical Maximum (1)           */ \
    0x75, 0x01,                    /*     Report Size (1)               */ \
    0x95, 0x01,                    /*     Report Count (1)              */ \
    0x09, 0x42,                    /*     Usage (Tip Switch)            */ \
    0x81, 0x02,                    /*     Input (Data,Var,Abs)          */ \
    0x95, 0x07,                    /*     Report Count (7)              */ \
    0x81, 0x03,                    /*     Input (Cnst,Var,Abs)          */ \
    0x75, 0x08,                    /*     Report Size (8)               */ \
    0x95, 0x01,                    /*     Report Count (1)              */ \
    0x25, MAX_CONTACTS - 1,        /*     Logical Maximum               */ \
    0x09, 0x51,                    /*     Usage (Contact Identifier)    */ \
    0x81, 0x02,                    /*     Input (Data,Var,Abs)          */ \
    0x05, 0x01,                    /*     Usage Page (Generic Desktop)  */ \
    0x75, 0x10,                    /*     Report Size (16)              */ \
    0x55, 0x0E,                    /*     Unit Exponent (-2)            */ \
    0x65, 0x11,                    /*     Unit (cm)                     */ \
    0x35, 0x00,                    /*     Physical Minimum (0)          */ \
    0x26, 0xFF, 0x09,              /*     Logical Maximum (2559)        */ \
    0x46, 0xDE, 0x08,              /*     Physical Maximum (2270)       */ \
    0x09, 0x30,                    /*     Usage (X)                     */ \
    0x81, 0x02,                    /*     Input (Data,Var,Abs)          */ \
    0x26, 0x3F, 0x06,              /*     Logical Maximum (1599)        */ \
    0x46, 0x8C, 0x05,              /*     Physical Maximum (1420)       */ \
    0x09, 0x31,                    /*     Usage (Y)                     */ \
    0x81, 0x02,                    /*     Input (Data,Var,Abs)          */ \
    0xC0                           /*   End Collection                  */

static UCHAR mReportDescriptor[] = {
  0x05, 0x0D,                      // Usage Page (Digitizer)
  0x09, 0x04,                      // Usage (Touch Screen)
  0xA1, 0x01,                      // Collection (Application)
  0x85, REPORTID_TOUCH,            //   Report ID
  FINGER (0), FINGER (1), FINGER (2), FINGER (3), FINGER (4),
  FINGER (5), FINGER (6), FINGER (7), FINGER (8), FINGER (9),
  0x05, 0x0D,                      //   Usage Page (Digitizer)
  0x09, 0x54,                      //   Usage (Contact Count)
  0x75, 0x08,                      //   Report Size (8)
  0x95, 0x01,                      //   Report Count (1)
  0x15, 0x00,                      //   Logical Minimum (0)
  0x25, MAX_CONTACTS,              //   Logical Maximum
  0x81, 0x02,                      //   Input (Data,Var,Abs)
  0x85, REPORTID_MAXCOUNT,         //   Report ID
  0x09, 0x55,                      //   Usage (Contact Count Maximum)
  0x25, MAX_CONTACTS,              //   Logical Maximum
  0xB1, 0x02,                      //   Feature (Data,Var,Abs)
  0xC0                             // End Collection
};

static HID_DESCRIPTOR mHidDescriptor = {
  sizeof (HID_DESCRIPTOR),
  0x21,                            // HID descriptor type
  0x0100,                          // HID 1.0
  0x00,                            // country
  1,
  { { 0x22, sizeof (mReportDescriptor) } }
};

typedef struct {
  BOOLEAN  Active;                 // reported down last frame
  BOOLEAN  Down;
  USHORT   X;
  USHORT   Y;
} FINGER_STATE;

typedef struct {
  WDFQUEUE       ReportQueue;
  WDFIOTARGET    Spb;
  WDFINTERRUPT   Interrupt;
  LARGE_INTEGER  Connection;

  UCHAR          F01QueryBase;
  UCHAR          F01CtrlBase;
  UCHAR          F01DataBase;
  UCHAR          F12QueryBase;
  UCHAR          F12DataBase;
  UCHAR          F12IntrMask;
  UCHAR          F12Data1Offset;

  USHORT         XRange;
  USHORT         YRange;

  FINGER_STATE   Fingers[MAX_CONTACTS];
  BOOLEAN        Reported;
  ULONG          Delivered;
  ULONG          Dropped;
  ULONG          Ioctls;
} DEVICE_CONTEXT, *PDEVICE_CONTEXT;

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME (DEVICE_CONTEXT, GetDeviceContext)

DRIVER_INITIALIZE                            DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD                    EvtDeviceAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE              EvtPrepareHardware;
EVT_WDF_IO_QUEUE_IO_INTERNAL_DEVICE_CONTROL  EvtInternalDeviceControl;
EVT_WDF_INTERRUPT_ISR                        EvtInterruptIsr;

static NTSTATUS
BringUpFailed (ULONG Step, NTSTATUS Status)
{
  OsLog ("s5710: bring-up step %lu failed: 0x%08lx", Step, Status);
  return Status;
}

static NTSTATUS
S5710Read (PDEVICE_CONTEXT Ctx, UCHAR Reg, PVOID Buffer, ULONG Length)
{
  SPB_TRANSFER_LIST_AND_ENTRIES (2)  Seq;
  WDF_MEMORY_DESCRIPTOR              Input;
  ULONG_PTR                          Bytes;

  SPB_TRANSFER_LIST_INIT (&Seq.List, 2);
  Seq.List.Transfers[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE (SpbTransferDirectionToDevice, 0, &Reg, 1);
  Seq.List.Transfers[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE (SpbTransferDirectionFromDevice, 0, Buffer, Length);

  WDF_MEMORY_DESCRIPTOR_INIT_BUFFER (&Input, &Seq, sizeof (Seq));
  return WdfIoTargetSendIoctlSynchronously (Ctx->Spb, NULL, IOCTL_SPB_EXECUTE_SEQUENCE,
                                            &Input, NULL, NULL, &Bytes);
}

static NTSTATUS
S5710WriteByte (PDEVICE_CONTEXT Ctx, UCHAR Reg, UCHAR Value)
{
  UCHAR                  Buf[2];
  WDF_MEMORY_DESCRIPTOR  Input;
  ULONG_PTR              Bytes;

  Buf[0] = Reg;
  Buf[1] = Value;
  WDF_MEMORY_DESCRIPTOR_INIT_BUFFER (&Input, Buf, sizeof (Buf));
  return WdfIoTargetSendWriteSynchronously (Ctx->Spb, NULL, &Input, NULL, NULL, &Bytes);
}

static NTSTATUS
S5710Probe (PDEVICE_CONTEXT Ctx)
{
  UCHAR     PdtAddr;
  UCHAR     Pdt[6];
  UCHAR     IntrBit;
  UCHAR     Q8[4];
  UCHAR     ClearBuf[2];
  CHAR      ProductId[11];
  NTSTATUS  Status;

  Status = S5710WriteByte (Ctx, S5710_PAGE_SELECT, 0x00);
  if (!NT_SUCCESS (Status)) {
    return BringUpFailed (S5710_STEP_PAGE_SELECT, Status);
  }

  Ctx->F01DataBase    = 0;
  Ctx->F01CtrlBase    = 0;
  Ctx->F01QueryBase   = 0;
  Ctx->F12DataBase    = 0;
  Ctx->F12QueryBase   = 0;
  Ctx->F12IntrMask    = 0;
  Ctx->F12Data1Offset = 0;

  IntrBit = 0;
  for (PdtAddr = S5710_PDT_START; PdtAddr >= S5710_PDT_END; PdtAddr -= 6) {
    Status = S5710Read (Ctx, PdtAddr, Pdt, sizeof (Pdt));
    if (!NT_SUCCESS (Status)) {
      return BringUpFailed (S5710_STEP_PDT_SCAN, Status);
    }
    if (Pdt[5] == 0) {
      break;
    }
    if (Pdt[5] == 0x01) {
      Ctx->F01QueryBase = Pdt[0];
      Ctx->F01CtrlBase  = Pdt[2];
      Ctx->F01DataBase  = Pdt[3];
    } else if (Pdt[5] == 0x12) {
      Ctx->F12QueryBase = Pdt[0];
      Ctx->F12DataBase  = Pdt[3];
      Ctx->F12IntrMask  = (UCHAR)(((1u << (Pdt[4] & 0x07u)) - 1u) << IntrBit);
    }
    IntrBit = (UCHAR)(IntrBit + (Pdt[4] & 0x07u));
  }

  if ((Ctx->F01DataBase == 0) || (Ctx->F12DataBase == 0)) {
    return BringUpFailed (S5710_STEP_NO_F01_F12, STATUS_NOT_FOUND);
  }

  RtlZeroMemory (ProductId, sizeof (ProductId));
  S5710Read (Ctx, (UCHAR)(Ctx->F01QueryBase + 11), ProductId, 10);

  RtlZeroMemory (Q8, sizeof (Q8));
  if (NT_SUCCESS (S5710Read (Ctx, (UCHAR)(Ctx->F12QueryBase + 8), Q8, sizeof (Q8)))) {
    Ctx->F12Data1Offset = Q8[1] & 0x01u;
  }

  // Configured=1, NormalOp=0, enable all F01/F12 interrupts, clear latched ATTN.
  S5710WriteByte (Ctx, Ctx->F01CtrlBase, 0x80);
  S5710WriteByte (Ctx, (UCHAR)(Ctx->F01CtrlBase + 1), 0xFF);
  S5710Read (Ctx, Ctx->F01DataBase, ClearBuf, sizeof (ClearBuf));

  Ctx->XRange = S5710_MAX_X;
  Ctx->YRange = S5710_MAX_Y;

  OsLog ("s5710: '%s' ready (F01=0x%02x/0x%02x F12=0x%02x mask=0x%02x off=%u, %ux%u)",
         ProductId, Ctx->F01DataBase, Ctx->F01CtrlBase,
         Ctx->F12DataBase, Ctx->F12IntrMask, Ctx->F12Data1Offset,
         Ctx->XRange + 1, Ctx->YRange + 1);
  return STATUS_SUCCESS;
}

static VOID
SendReport (PDEVICE_CONTEXT Ctx)
{
  HID_TOUCH_REPORT  Report;
  WDFREQUEST        Request;
  WDFMEMORY         Memory;
  ULONG             Index;
  UCHAR             Count;
  NTSTATUS          Status;

  RtlZeroMemory (&Report, sizeof (Report));
  Report.ReportId = REPORTID_TOUCH;
  Count           = 0;

  for (Index = 0; Index < MAX_CONTACTS; Index++) {
    FINGER_STATE  *Finger = &Ctx->Fingers[Index];

    if (!Finger->Down && !Finger->Active) {
      continue;
    }
    Report.Contacts[Count].Tip       = Finger->Down ? 1 : 0;
    Report.Contacts[Count].ContactId = (UCHAR)Index;
    Report.Contacts[Count].X         = Finger->X;
    Report.Contacts[Count].Y         = Finger->Y;
    Finger->Active = Finger->Down;
    Count++;
  }
  if (Count == 0) {
    return;
  }
  Report.ContactCount = Count;

  Status = WdfIoQueueRetrieveNextRequest (Ctx->ReportQueue, &Request);
  if (!NT_SUCCESS (Status)) {
    if ((Ctx->Dropped++ % 100) == 0) {
      OsLog ("s5710: no HID read pending, %lu reports dropped", Ctx->Dropped);
    }
    return;
  }

  if ((Ctx->Delivered++ % 100) == 0) {
    OsLog ("s5710: %lu reports delivered (contacts %u, first at %u,%u)",
           Ctx->Delivered, Count, Report.Contacts[0].X, Report.Contacts[0].Y);
  }
  if (NT_SUCCESS (WdfRequestRetrieveOutputMemory (Request, &Memory)) &&
      NT_SUCCESS (WdfMemoryCopyFromBuffer (Memory, 0, &Report, sizeof (Report)))) {
    WdfRequestCompleteWithInformation (Request, STATUS_SUCCESS, sizeof (Report));
  } else {
    WdfRequestComplete (Request, STATUS_BUFFER_TOO_SMALL);
  }
}

BOOLEAN
EvtInterruptIsr (WDFINTERRUPT Interrupt, ULONG MessageId)
{
  PDEVICE_CONTEXT  Ctx;
  UCHAR            F01Data[2];
  UCHAR            FingerBuf[MAX_CONTACTS * 8];
  ULONG            Index;

  UNREFERENCED_PARAMETER (MessageId);

  Ctx = GetDeviceContext (WdfInterruptGetDevice (Interrupt));

  if (!NT_SUCCESS (S5710Read (Ctx, Ctx->F01DataBase, F01Data, sizeof (F01Data)))) {
    return TRUE;
  }

  // Re-configure if the controller reset spontaneously.
  if ((F01Data[0] & 0x80) != 0) {
    S5710WriteByte (Ctx, Ctx->F01CtrlBase, 0x80);
    S5710WriteByte (Ctx, (UCHAR)(Ctx->F01CtrlBase + 1), 0xFF);
  }

  if ((F01Data[1] & Ctx->F12IntrMask) == 0) {
    return TRUE;
  }

  if (!NT_SUCCESS (S5710Read (Ctx, (UCHAR)(Ctx->F12DataBase + Ctx->F12Data1Offset),
                              FingerBuf, sizeof (FingerBuf)))) {
    return TRUE;
  }

  for (Index = 0; Index < MAX_CONTACTS; Index++) {
    PUCHAR  Rec  = &FingerBuf[Index * 8];
    UCHAR   Type = Rec[0] & 0x07u;
    USHORT  RawX = (USHORT)(Rec[1] | ((USHORT)Rec[2] << 8));
    USHORT  RawY = (USHORT)(Rec[3] | ((USHORT)Rec[4] << 8));

    if ((Type != 0) && !((RawX == 0xFFFF) && (RawY == 0xFFFF))) {
      // SM-T805Y (chagalllte): x_flip = TRUE, y_flip = TRUE.
      Ctx->Fingers[Index].Down = TRUE;
      Ctx->Fingers[Index].X    = (RawX <= Ctx->XRange) ? (USHORT)(Ctx->XRange - RawX) : 0;
      Ctx->Fingers[Index].Y    = (RawY <= Ctx->YRange) ? (USHORT)(Ctx->YRange - RawY) : 0;
    } else {
      Ctx->Fingers[Index].Down = FALSE;
    }
  }

  if (!Ctx->Reported) {
    Ctx->Reported = TRUE;
    OsLog ("s5710: first touch report");
  }
  SendReport (Ctx);
  return TRUE;
}

static NTSTATUS
CopyToOutput (WDFREQUEST Request, PVOID Data, size_t Length)
{
  WDFMEMORY  Memory;
  size_t     Size;
  NTSTATUS   Status;

  Status = WdfRequestRetrieveOutputMemory (Request, &Memory);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }
  WdfMemoryGetBuffer (Memory, &Size);
  if (Size < Length) {
    return STATUS_BUFFER_TOO_SMALL;
  }
  Status = WdfMemoryCopyFromBuffer (Memory, 0, Data, Length);
  if (NT_SUCCESS (Status)) {
    WdfRequestSetInformation (Request, Length);
  }
  return Status;
}

static NTSTATUS
GetFeature (PDEVICE_CONTEXT Ctx, WDFREQUEST Request)
{
  WDFMEMORY            Memory;
  PUCHAR               Buffer;
  size_t               Size;
  UCHAR                ReportId;
  HID_MAXCOUNT_REPORT  Report;

  ReportId = 0;
  if (NT_SUCCESS (WdfRequestRetrieveInputMemory (Request, &Memory))) {
    Buffer = WdfMemoryGetBuffer (Memory, &Size);
    if (Size >= 1) {
      ReportId = Buffer[0];
    }
  } else if (NT_SUCCESS (WdfRequestRetrieveOutputMemory (Request, &Memory))) {
    Buffer = WdfMemoryGetBuffer (Memory, &Size);
    if (Size >= 1) {
      ReportId = Buffer[0];
    }
  }

  if ((ReportId != REPORTID_MAXCOUNT) && (ReportId != 0)) {
    OsLog ("s5710: GET_FEATURE for unknown report %u", ReportId);
    return STATUS_INVALID_PARAMETER;
  }
  if (Ctx->Ioctls < 40) {
    OsLog ("s5710: GET_FEATURE report %u -> max contacts %u", ReportId, MAX_CONTACTS);
  }

  Report.ReportId = REPORTID_MAXCOUNT;
  Report.MaxCount = MAX_CONTACTS;
  return CopyToOutput (Request, &Report, sizeof (Report));
}

VOID
EvtInternalDeviceControl (WDFQUEUE Queue, WDFREQUEST Request, size_t OutputBufferLength,
                          size_t InputBufferLength, ULONG IoControlCode)
{
  PDEVICE_CONTEXT        Ctx;
  HID_DEVICE_ATTRIBUTES  Attributes;
  NTSTATUS               Status;

  UNREFERENCED_PARAMETER (OutputBufferLength);
  UNREFERENCED_PARAMETER (InputBufferLength);

  Ctx = GetDeviceContext (WdfIoQueueGetDevice (Queue));
  if ((Ctx->Ioctls < 40) && ((IoControlCode != IOCTL_HID_READ_REPORT) || (Ctx->Ioctls < 4))) {
    Ctx->Ioctls++;
    OsLog ("s5710: HID ioctl 0x%08lx (in %Iu, out %Iu)", IoControlCode, InputBufferLength, OutputBufferLength);
  }

  switch (IoControlCode) {
    case IOCTL_HID_GET_DEVICE_DESCRIPTOR:
      Status = CopyToOutput (Request, &mHidDescriptor, sizeof (mHidDescriptor));
      break;

    case IOCTL_HID_GET_REPORT_DESCRIPTOR:
      Status = CopyToOutput (Request, mReportDescriptor, sizeof (mReportDescriptor));
      break;

    case IOCTL_HID_GET_DEVICE_ATTRIBUTES:
      RtlZeroMemory (&Attributes, sizeof (Attributes));
      Attributes.Size          = sizeof (Attributes);
      Attributes.VendorID      = 0x06CB;     // Synaptics
      Attributes.ProductID     = 0x5710;     // s5710
      Attributes.VersionNumber = 0x0100;
      Status = CopyToOutput (Request, &Attributes, sizeof (Attributes));
      break;

    case IOCTL_HID_READ_REPORT:
      Status = WdfRequestForwardToIoQueue (Request, Ctx->ReportQueue);
      if (NT_SUCCESS (Status)) {
        return;
      }
      break;

    case IOCTL_HID_GET_FEATURE:
      Status = GetFeature (Ctx, Request);
      break;

    case IOCTL_HID_SET_FEATURE:
    case IOCTL_HID_ACTIVATE_DEVICE:
    case IOCTL_HID_DEACTIVATE_DEVICE:
      Status = STATUS_SUCCESS;
      break;

    default:
      Status = STATUS_NOT_SUPPORTED;
      break;
  }

  WdfRequestComplete (Request, Status);
}

NTSTATUS
EvtPrepareHardware (WDFDEVICE Device, WDFCMRESLIST ResourcesRaw, WDFCMRESLIST ResourcesTranslated)
{
  PDEVICE_CONTEXT                  Ctx;
  PCM_PARTIAL_RESOURCE_DESCRIPTOR  Desc;
  ULONG                            Index;
  ULONG                            Count;
  ULONG_PTR                        Gsi;
  BOOLEAN                          Found;
  WDF_IO_TARGET_OPEN_PARAMS        Open;
  NTSTATUS                         Status;

  DECLARE_UNICODE_STRING_SIZE (Path, RESOURCE_HUB_PATH_SIZE);

  Ctx   = GetDeviceContext (Device);
  Gsi   = 0;
  Found = FALSE;
  Count = WdfCmResourceListGetCount (ResourcesTranslated);
  for (Index = 0; Index < Count; Index++) {
    Desc = WdfCmResourceListGetDescriptor (ResourcesTranslated, Index);
    if ((Desc->Type == CmResourceTypeConnection) &&
        (Desc->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL) &&
        (Desc->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) && !Found) {
      Ctx->Connection.LowPart  = Desc->u.Connection.IdLowPart;
      Ctx->Connection.HighPart = Desc->u.Connection.IdHighPart;
      Found = TRUE;
    } else if (Desc->Type == CmResourceTypeInterrupt) {
      Gsi = WdfCmResourceListGetDescriptor (ResourcesRaw, Index)->u.Interrupt.Vector;
    }
  }

  OsLog ("s5710: I2C connection 0x%08lx, interrupt %Iu, %lu resources",
         Ctx->Connection.LowPart, Gsi, Count);

  if (!Found) {
    return BringUpFailed (S5710_STEP_NO_CONNECTION, STATUS_NOT_FOUND);
  }

  Status = RESOURCE_HUB_CREATE_PATH_FROM_ID (&Path, Ctx->Connection.LowPart, Ctx->Connection.HighPart);
  if (NT_SUCCESS (Status) && (Ctx->Spb == NULL)) {
    Status = WdfIoTargetCreate (Device, WDF_NO_OBJECT_ATTRIBUTES, &Ctx->Spb);
  }
  if (NT_SUCCESS (Status)) {
    WDF_IO_TARGET_OPEN_PARAMS_INIT_OPEN_BY_NAME (&Open, &Path, GENERIC_READ | GENERIC_WRITE);
    Status = WdfIoTargetOpen (Ctx->Spb, &Open);
    OsLog ("s5710: target open 0x%08lx", Status);
  }
  if (!NT_SUCCESS (Status)) {
    return BringUpFailed (S5710_STEP_OPEN_TARGET, Status);
  }

  return S5710Probe (Ctx);
}

NTSTATUS
EvtDeviceAdd (WDFDRIVER Driver, PWDFDEVICE_INIT DeviceInit)
{
  WDF_PNPPOWER_EVENT_CALLBACKS  PnpPower;
  WDF_OBJECT_ATTRIBUTES         Attributes;
  WDF_IO_QUEUE_CONFIG           QueueConfig;
  WDF_INTERRUPT_CONFIG          InterruptConfig;
  PDEVICE_CONTEXT               Ctx;
  WDFDEVICE                     Device;
  WDFQUEUE                      Queue;
  NTSTATUS                      Status;

  UNREFERENCED_PARAMETER (Driver);

  WdfFdoInitSetFilter (DeviceInit);

  WDF_PNPPOWER_EVENT_CALLBACKS_INIT (&PnpPower);
  PnpPower.EvtDevicePrepareHardware = EvtPrepareHardware;
  WdfDeviceInitSetPnpPowerEventCallbacks (DeviceInit, &PnpPower);

  WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE (&Attributes, DEVICE_CONTEXT);
  Status = WdfDeviceCreate (&DeviceInit, &Attributes, &Device);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }
  Ctx = GetDeviceContext (Device);

  WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE (&QueueConfig, WdfIoQueueDispatchParallel);
  QueueConfig.EvtIoInternalDeviceControl = EvtInternalDeviceControl;
  Status = WdfIoQueueCreate (Device, &QueueConfig, WDF_NO_OBJECT_ATTRIBUTES, &Queue);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WDF_IO_QUEUE_CONFIG_INIT (&QueueConfig, WdfIoQueueDispatchManual);
  Status = WdfIoQueueCreate (Device, &QueueConfig, WDF_NO_OBJECT_ATTRIBUTES, &Ctx->ReportQueue);
  if (!NT_SUCCESS (Status)) {
    return Status;
  }

  WDF_INTERRUPT_CONFIG_INIT (&InterruptConfig, EvtInterruptIsr, NULL);
  InterruptConfig.PassiveHandling = TRUE;
  Status = WdfInterruptCreate (Device, &InterruptConfig, WDF_NO_OBJECT_ATTRIBUTES, &Ctx->Interrupt);
  if (!NT_SUCCESS (Status)) {
    return BringUpFailed (S5710_STEP_INTERRUPT, Status);
  }
  return STATUS_SUCCESS;
}

NTSTATUS
DriverEntry (PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
  WDF_DRIVER_CONFIG  Config;

  OsLogInit ();
  OsLog ("s5710: DriverEntry (built " __DATE__ " " __TIME__ ")");
  WDF_DRIVER_CONFIG_INIT (&Config, EvtDeviceAdd);
  return WdfDriverCreate (DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &Config, WDF_NO_HANDLE);
}
