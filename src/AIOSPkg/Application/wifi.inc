//
// =====================================================================
//  HyNIX Wi-Fi: Intel Wireless-AC 9462 (PCIe and CNVi forms)
//
//  Stage A (this file): find the card on the PCI bus, enable memory
//  space and bus mastering, reset it, power it on and report its
//  registers, hardware revision, MAC address and RF-kill state.
//
//  PCI config access uses the UEFI PCI Root Bridge I/O protocol, so it
//  walks every root bridge, bus, device and function.  Legacy config
//  ports 0xCF8/0xCFC are the fallback when the protocol is missing.
//
//  9462 device IDs seen in the wild (vendor 8086):
//    9DF0 A370 02F0 00A0 00A4 02A0 02A4 40A4 42A4 31DC
//  The card may sit on a PCIe root port (for example 02:00.0) or as a
//  CNVi function on the chipset (for example 00:14.3).
//
//  Stage B (part 1, this file): load the firmware file from the HyNIX
//  file system, search common paths, and check its TLV header and
//  sections.  Loading the image into the card's memory and starting
//  the CPU (FH DMA, ALIVE command) comes next; see WIFI.md.
//
//  Commands:
//    WIFI                  show the state of the card
//    WIFI SCAN             list every PCI device, with network controllers marked
//    WIFI PROBE            find, reset and power on the card
//    WIFI FIRMWARE [file]  check a firmware file (default IWLWIFI.9462.UCODE)
//
//  The register sequence follows the public iwlwifi driver for the
//  9000 family (Intel Wireless-AC 9462/9560, Linux source).
// =====================================================================
//

#include <Protocol/PciRootBridgeIo.h>

#define WIFI_VENDOR_ID       0x8086

#define WF_CSR_HW_IF_CONFIG  0x000
#define WF_CSR_INT           0x008
#define WF_CSR_INT_MASK      0x00C
#define WF_CSR_RESET         0x020
#define WF_CSR_GP_CNTRL      0x024
#define WF_CSR_HW_REV        0x028
#define WF_CSR_GIO_REG       0x03C
#define WF_CSR_GP1           0x054
#define WF_CSR_GP1_CLR       0x05C
#define WF_CSR_MBOX_SET      0x088
#define WF_CSR_MAC_SHADOW    0x0A8
#define WF_CSR_GIO_CHICKEN   0x100
#define WF_CSR_ANA_PLL       0x20C
#define WF_CSR_DBG_HPET      0x240
#define WF_CSR_LINK_PWR      0x250
#define WF_CSR_MAC_ADDR0     0x380
#define WF_CSR_MAC_ADDR1     0x384

#define WF_GP_CNTRL_CLOCK_READY  0x00000001
#define WF_GP_CNTRL_INIT_DONE    0x00000004
#define WF_GP_CNTRL_ACCESS_REQ   0x00000008
#define WF_GP_CNTRL_RF_KILL      0x08000000

#define WF_HW_IF_HAP_WAKE        0x00080000
#define WF_HW_IF_PCI_OWN         0x00400000
#define WF_HW_IF_WAKE_ME         0x08000000

#define WF_MBOX_OS_ALIVE         0x00000020

#define WF_GIO_L0S_DISABLED      0x00000002
#define WF_GIO_CHICKEN_L1A       0x00800000
#define WF_ANA_PLL_VAL           0x00880300
#define WF_DBG_HPET_VAL          0xFFFF0000

STATIC CONST UINT16  gWifi9462Ids[] = {
  0x9DF0, 0xA370, 0x02F0, 0x00A0, 0x00A4,
  0x02A0, 0x02A4, 0x40A4, 0x42A4, 0x31DC
};

#define WIFI_9462_ID_COUNT  (sizeof(gWifi9462Ids) / sizeof(gWifi9462Ids[0]))

typedef struct {
  BOOLEAN         Present;
  UINT8           Bus;
  UINT8           Dev;
  UINT8           Fn;
  UINT16          DeviceId;
  UINT16          Subsys;
  UINT8           Revision;
  UINT32          Bar0;
  volatile UINT8  *Regs;
  UINT32          HwRev;
  UINT32          Mac0;
  UINT32          Mac1;
  BOOLEAN         Powered;      // reset and power-on sequence ran
  BOOLEAN         HwReady;      // card took PCI ownership
  UINT32          FwFileSize;   // last firmware file checked
  UINT32          FwSections;
  UINT16          LastClass;    // class/subclass of the last found device
} WIFI_STATE;

STATIC WIFI_STATE  gWifi;

//
// ---- PCI config access ----
//
STATIC EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL  *gWifiPciRoots[8];
STATIC UINTN                            gWifiPciRootCount = 0;
STATIC BOOLEAN                          gWifiPciReady = FALSE;
STATIC EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL  *gWifiPciCur = NULL;   // NULL = use ports

STATIC
VOID
WifiPciInit(VOID)
{
  EFI_HANDLE  *Handles = NULL;
  UINTN       Count = 0;
  UINTN       I;

  if (gWifiPciReady) {
    return;
  }
  gWifiPciReady = TRUE;
  gWifiPciRootCount = 0;
  gWifiPciRoots[0] = NULL;

  if (!EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiPciRootBridgeIoProtocolGuid, NULL, &Count, &Handles))) {
    for (I = 0; I < Count && gWifiPciRootCount < 8; I++) {
      EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL  *R = NULL;

      if (!EFI_ERROR(gBS->HandleProtocol(Handles[I], &gEfiPciRootBridgeIoProtocolGuid, (VOID **)&R)) && R != NULL) {
        gWifiPciRoots[gWifiPciRootCount++] = R;
      }
    }
    gBS->FreePool(Handles);
  }

  if (gWifiPciRootCount == 0) {
    // No root bridge protocol: fall back to the legacy config ports.
    if (gCpuIo == NULL) {
      gBS->LocateProtocol(&gEfiCpuIo2ProtocolGuid, NULL, (VOID **)&gCpuIo);
    }
  }
}

STATIC
BOOLEAN
WifiPciCanRead(VOID)
{
  return (BOOLEAN)(gWifiPciRootCount > 0 || gCpuIo != NULL);
}

STATIC
UINT32
WifiPciPortRead32(
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Fn,
  UINT16  Off
  )
{
  UINT32  Addr = 0x80000000U | ((UINT32)Bus << 16) | ((UINT32)Dev << 11) |
                 ((UINT32)Fn << 8) | (Off & 0xFCU);
  UINT32  V;

  KbcOut(0xCF8, (UINT8)(Addr));
  KbcOut(0xCF9, (UINT8)(Addr >> 8));
  KbcOut(0xCFA, (UINT8)(Addr >> 16));
  KbcOut(0xCFB, (UINT8)(Addr >> 24));
  V = (UINT32)KbcIn(0xCFC) | ((UINT32)KbcIn(0xCFD) << 8) |
      ((UINT32)KbcIn(0xCFE) << 16) | ((UINT32)KbcIn(0xCFF) << 24);
  return V;
}

STATIC
VOID
WifiPciPortWrite32(
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Fn,
  UINT16  Off,
  UINT32  V
  )
{
  UINT32  Addr = 0x80000000U | ((UINT32)Bus << 16) | ((UINT32)Dev << 11) |
                 ((UINT32)Fn << 8) | (Off & 0xFCU);

  KbcOut(0xCF8, (UINT8)(Addr));
  KbcOut(0xCF9, (UINT8)(Addr >> 8));
  KbcOut(0xCFA, (UINT8)(Addr >> 16));
  KbcOut(0xCFB, (UINT8)(Addr >> 24));
  KbcOut(0xCFC, (UINT8)(V));
  KbcOut(0xCFD, (UINT8)(V >> 8));
  KbcOut(0xCFE, (UINT8)(V >> 16));
  KbcOut(0xCFF, (UINT8)(V >> 24));
}

STATIC
UINT32
WifiPciRead32(
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Fn,
  UINT16  Off
  )
{
  if (gWifiPciCur != NULL) {
    UINT64  Addr = ((UINT64)Bus << 16) | ((UINT64)Dev << 11) |
                   ((UINT64)Fn << 8) | (UINT64)(Off & 0xFCU);
    UINT32  V = 0xFFFFFFFFU;

    if (EFI_ERROR(gWifiPciCur->Pci.Read(gWifiPciCur, EfiPciWidthUint32, Addr, 1, &V))) {
      return 0xFFFFFFFFU;
    }
    return V;
  }
  return WifiPciPortRead32(Bus, Dev, Fn, Off);
}

STATIC
VOID
WifiPciWrite32(
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Fn,
  UINT16  Off,
  UINT32  V
  )
{
  if (gWifiPciCur != NULL) {
    UINT64  Addr = ((UINT64)Bus << 16) | ((UINT64)Dev << 11) |
                   ((UINT64)Fn << 8) | (UINT64)(Off & 0xFCU);

    gWifiPciCur->Pci.Write(gWifiPciCur, EfiPciWidthUint32, Addr, 1, &V);
    return;
  }
  WifiPciPortWrite32(Bus, Dev, Fn, Off, V);
}

STATIC
BOOLEAN
WifiIs9462Id(
  UINT16  Vendor,
  UINT16  Device
  )
{
  UINTN  I;

  if (Vendor != WIFI_VENDOR_ID) {
    return FALSE;
  }
  for (I = 0; I < WIFI_9462_ID_COUNT; I++) {
    if (Device == gWifi9462Ids[I]) {
      return TRUE;
    }
  }
  return FALSE;
}

//
// Walk all PCI devices on one root bridge (or on the legacy ports when
// Root is NULL).  When Verbose is TRUE, print every device.  The first
// 9462 match is stored in gWifi.  Returns TRUE if a 9462 was found.
//
STATIC
BOOLEAN
WifiPciWalk(
  EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL  *Root,
  BOOLEAN                          Verbose
  )
{
  UINTN   Bus;
  UINTN   Dev;
  UINTN   Fn;
  UINTN   FnMax;
  UINT32  Id;
  UINT32  ClassRev;
  UINT32  Subsys;
  UINTN   Devices = 0;
  BOOLEAN Found = FALSE;
  UINT16  HintVendor = 0;
  UINT16  HintDevice = 0;
  UINT8   HintBus = 0;
  UINT8   HintDev = 0;
  UINT8   HintFn = 0;

  gWifiPciCur = Root;

  for (Bus = 0; Bus < 256 && !Found; Bus++) {
    for (Dev = 0; Dev < 32 && !Found; Dev++) {
      // Function 0 tells us if the device exists and if it has more functions.
      Id = WifiPciRead32((UINT8)Bus, (UINT8)Dev, 0, 0x00);
      if ((Id & 0xFFFFU) == 0xFFFFU || Id == 0xFFFFFFFFU) {
        continue;
      }
      FnMax = 1;
      if ((WifiPciRead32((UINT8)Bus, (UINT8)Dev, 0, 0x0C) & 0x00800000U) != 0) {
        FnMax = 8;                                 // multi-function device
      }

      for (Fn = 0; Fn < FnMax; Fn++) {
        if (Fn > 0) {
          Id = WifiPciRead32((UINT8)Bus, (UINT8)Dev, (UINT8)Fn, 0x00);
          if ((Id & 0xFFFFU) == 0xFFFFU || Id == 0xFFFFFFFFU) {
            continue;
          }
        }
        Devices++;
        ClassRev = WifiPciRead32((UINT8)Bus, (UINT8)Dev, (UINT8)Fn, 0x08);
        Subsys = WifiPciRead32((UINT8)Bus, (UINT8)Dev, (UINT8)Fn, 0x2C);
        {
          UINT16  Vendor = (UINT16)(Id & 0xFFFFU);
          UINT16  Device = (UINT16)(Id >> 16);
          UINT16  Class = (UINT16)((ClassRev >> 16) & 0xFFFFU);
          UINT8   Rev = (UINT8)(ClassRev & 0xFFU);
          BOOLEAN Is9462 = WifiIs9462Id(Vendor, Device);
          BOOLEAN IsNet = (BOOLEAN)((Class >> 8) == 0x02);

          if (Verbose) {
            Print(L"WIFI: %02u:%02u.%u %04x:%04x sub %08x rev %02x cls %04x%s%s\r\n",
                  (UINT32)Bus, (UINT32)Dev, (UINT32)Fn, (UINT32)Vendor, (UINT32)Device,
                  Subsys, (UINT32)Rev, (UINT32)Class,
                  IsNet ? L" NETWORK" : L"",
                  Is9462 ? L" [9462 ID]" : L"");
          }

          if (Is9462 && !gWifi.Present) {
            gWifi.Present = TRUE;
            gWifi.Bus = (UINT8)Bus;
            gWifi.Dev = (UINT8)Dev;
            gWifi.Fn = (UINT8)Fn;
            gWifi.DeviceId = Device;
            gWifi.Subsys = (UINT16)(Subsys >> 16);
            gWifi.Revision = Rev;
            gWifi.LastClass = Class;
            Found = TRUE;
          } else if (IsNet && Vendor == WIFI_VENDOR_ID && HintVendor == 0) {
            HintVendor = Vendor;
            HintDevice = Device;
            HintBus = (UINT8)Bus;
            HintDev = (UINT8)Dev;
            HintFn = (UINT8)Fn;
          }
        }
      }
    }
  }

  if (Verbose) {
    Print(L"WIFI: scan done on this PCI root: %u device(s).\r\n", (UINT32)Devices);
  }
  if (!Found && HintVendor != 0 && Verbose) {
    Print(L"WIFI: note: Intel network device %04x:%04x at %02u:%02u.%u is not in the 9462 ID list.\r\n",
          (UINT32)HintVendor, (UINT32)HintDevice,
          (UINT32)HintBus, (UINT32)HintDev, (UINT32)HintFn);
  }
  return Found;
}

STATIC
VOID
WifiPciAllRoots(
  BOOLEAN  Verbose
  )
{
  UINTN  I;

  WifiPciInit();
  if (!WifiPciCanRead()) {
    Print(L"WIFI: no PCI access: the PCI root bridge protocol and port I/O are both missing.\r\n");
    return;
  }

  gWifi.Present = FALSE;
  if (gWifiPciRootCount > 0) {
    for (I = 0; I < gWifiPciRootCount; I++) {
      WifiPciWalk(gWifiPciRoots[I], Verbose);
      if (gWifi.Present) {
        break;                                     // keep gWifiPciCur on that root
      }
    }
  } else {
    WifiPciWalk(NULL, Verbose);
  }
}

//
// Find the Intel Wireless-AC 9462 anywhere on the PCI bus.
//
STATIC
BOOLEAN
WifiFind(VOID)
{
  ZeroMem(&gWifi, sizeof(gWifi));
  WifiPciAllRoots(FALSE);
  if (gWifi.Present) {
    Print(L"WIFI: Intel Wireless-AC 9462 found at PCI %02u:%02u.%u (8086:%04x subsys %04x rev %02x class %04x)\r\n",
          (UINT32)gWifi.Bus, (UINT32)gWifi.Dev, (UINT32)gWifi.Fn,
          (UINT32)gWifi.DeviceId, (UINT32)gWifi.Subsys, (UINT32)gWifi.Revision,
          (UINT32)gWifi.LastClass);
    return TRUE;
  }
  Print(L"WIFI: no Intel Wireless-AC 9462 ID found on the PCI bus.\r\n");
  Print(L"WIFI: IDs checked: 9DF0 A370 02F0 00A0 00A4 02A0 02A4 40A4 42A4 31DC\r\n");
  Print(L"WIFI: run WIFI SCAN to list every PCI device, then send the list.\r\n");
  return FALSE;
}

STATIC
VOID
WifiScan(VOID)
{
  UINTN  Roots;
  UINTN  I;

  WifiPciInit();
  if (!WifiPciCanRead()) {
    Print(L"WIFI: no PCI access: the PCI root bridge protocol and port I/O are both missing.\r\n");
    return;
  }
  Roots = (gWifiPciRootCount > 0) ? gWifiPciRootCount : 1;
  Print(L"WIFI SCAN: PCI devices (bus:dev.fn vendor:device sub class):\r\n");
  for (I = 0; I < Roots; I++) {
    if (gWifiPciRootCount > 1) {
      Print(L"WIFI: root bridge %u of %u\r\n", (UINT32)(I + 1), (UINT32)Roots);
    }
    ZeroMem(&gWifi, sizeof(gWifi));
    WifiPciWalk((gWifiPciRootCount > 0) ? gWifiPciRoots[I] : NULL, TRUE);
  }
  Print(L"WIFI: SCAN end. \"NETWORK\" marks class 0x02 (network controller).\r\n");
  Print(L"WIFI: \"[9462 ID]\" marks a device that WIFI PROBE will use.\r\n");
}

STATIC
UINT32
WifiRegRead(
  UINT32  Off
  )
{
  if (gWifi.Regs == NULL) {
    return 0xFFFFFFFFU;
  }
  return *(volatile UINT32 *)(gWifi.Regs + Off);
}

STATIC
VOID
WifiRegWrite(
  UINT32  Off,
  UINT32  V
  )
{
  if (gWifi.Regs != NULL) {
    *(volatile UINT32 *)(gWifi.Regs + Off) = V;
  }
}

STATIC
VOID
WifiRegSet(
  UINT32  Off,
  UINT32  Bits
  )
{
  WifiRegWrite(Off, WifiRegRead(Off) | Bits);
}

STATIC
BOOLEAN
WifiPoll(
  UINT32  Off,
  UINT32  Mask,
  UINT32  Want,
  UINTN   TimeoutUs
  )
{
  UINTN  Waited = 0;

  for (;;) {
    if ((WifiRegRead(Off) & Mask) == Want) {
      return TRUE;
    }
    if (Waited >= TimeoutUs) {
      return FALSE;
    }
    gBS->Stall(Waited < 2000 ? 50 : 1000);
    Waited += (Waited < 2000 ? 50 : 1000);
  }
}

STATIC
VOID
WifiPrintStatus(VOID)
{
  UINTN  I;

  if (!gWifi.Present) {
    Print(L"WIFI: no card. Run WIFI PROBE (or WIFI SCAN).\r\n");
    return;
  }
  Print(L"WIFI: card 8086:%04x at PCI %02u:%02u.%u, BAR0 0x%08x\r\n",
        (UINT32)gWifi.DeviceId, (UINT32)gWifi.Bus, (UINT32)gWifi.Dev,
        (UINT32)gWifi.Fn, gWifi.Bar0);
  if (gWifi.Regs != NULL) {
    Print(L"WIFI: CSR HW_IF_CONFIG 0x%08x  GP_CNTRL 0x%08x  HW_REV 0x%08x\r\n",
          WifiRegRead(WF_CSR_HW_IF_CONFIG), WifiRegRead(WF_CSR_GP_CNTRL),
          WifiRegRead(WF_CSR_HW_REV));
    Print(L"WIFI: MAC ");
    for (I = 0; I < 6; I++) {
      Print(L"%02x%s", I == 0 ? (UINT32)(gWifi.Mac0 & 0xFF) :
                          I == 1 ? (UINT32)((gWifi.Mac0 >> 8) & 0xFF) :
                          I == 2 ? (UINT32)((gWifi.Mac0 >> 16) & 0xFF) :
                          I == 3 ? (UINT32)((gWifi.Mac0 >> 24) & 0xFF) :
                          I == 4 ? (UINT32)(gWifi.Mac1 & 0xFF) :
                                   (UINT32)((gWifi.Mac1 >> 8) & 0xFF),
            I == 5 ? L"" : L":");
    }
    Print(L"  HW RF kill: %s  powered: %s  hw ready: %s\r\n",
          (WifiRegRead(WF_CSR_GP_CNTRL) & WF_GP_CNTRL_RF_KILL) ? L"ON" : L"off",
          gWifi.Powered ? L"yes" : L"no",
          gWifi.HwReady ? L"yes" : L"no");
  }
  if (gWifi.FwFileSize != 0) {
    Print(L"WIFI: firmware file %u bytes, %u TLV sections\r\n",
          gWifi.FwFileSize, gWifi.FwSections);
  }
  Print(L"WIFI: Stage A (PCI, reset, power on) and firmware file check are ready.\r\n");
  Print(L"WIFI: Firmware load into the card (Stage B) is not complete yet. See WIFI.md.\r\n");
}

//
// Reset, power on and get PCI ownership of the card.
// This is the sequence of iwl_pcie_apm_init, iwl_pcie_activate_nic and
// iwl_pcie_prepare_card_hw for the 9000 family.
//
STATIC
BOOLEAN
WifiPowerOn(VOID)
{
  UINTN    Iter;
  UINT32   Gp;
  UINT32   Rev;
  UINT32   Mac0;
  UINT32   Mac1;
  BOOLEAN  Owned = FALSE;

  if (!gWifi.Present || gWifi.Regs == NULL) {
    return FALSE;
  }

  // Stop interrupts and clear old ones.
  WifiRegWrite(WF_CSR_INT_MASK, 0);
  WifiRegWrite(WF_CSR_INT, 0xFFFFFFFFU);

  // Clear the rfkill handshake bits.
  WifiRegWrite(WF_CSR_GP1_CLR, 0x00000002);
  WifiRegWrite(WF_CSR_GP1_CLR, 0x00000004);

  // Basic MAC setup (iwl_pcie_apm_init / apm_config).
  WifiRegSet(WF_CSR_GIO_CHICKEN, WF_GIO_CHICKEN_L1A);
  WifiRegSet(WF_CSR_DBG_HPET, WF_DBG_HPET_VAL);
  WifiRegSet(WF_CSR_HW_IF_CONFIG, WF_HW_IF_HAP_WAKE);
  WifiRegSet(WF_CSR_GIO_REG, WF_GIO_L0S_DISABLED);
  WifiRegSet(WF_CSR_ANA_PLL, WF_ANA_PLL_VAL);

  // Power up: set INIT_DONE and wait for the MAC clock.
  WifiRegSet(WF_CSR_GP_CNTRL, WF_GP_CNTRL_INIT_DONE);
  gBS->Stall(10);
  if (!WifiPoll(WF_CSR_GP_CNTRL, WF_GP_CNTRL_CLOCK_READY, WF_GP_CNTRL_CLOCK_READY, 25000)) {
    Print(L"WIFI: MAC clock did not start (GP_CNTRL 0x%08x)\r\n", WifiRegRead(WF_CSR_GP_CNTRL));
  } else {
    gWifi.Powered = TRUE;
  }

  // Ask for PCI ownership.  Try a few times with WAKE_ME, as Linux does.
  for (Iter = 0; Iter < 10 && !Owned; Iter++) {
    WifiRegSet(WF_CSR_HW_IF_CONFIG, WF_HW_IF_PCI_OWN);
    Owned = WifiPoll(WF_CSR_HW_IF_CONFIG, WF_HW_IF_PCI_OWN, WF_HW_IF_PCI_OWN, 50000);
    if (!Owned) {
      WifiRegSet(WF_CSR_HW_IF_CONFIG, WF_HW_IF_WAKE_ME);
      gBS->Stall(25000);
    }
  }
  gWifi.HwReady = Owned;
  if (Owned) {
    WifiRegSet(WF_CSR_MBOX_SET, WF_MBOX_OS_ALIVE);
  }

  // Read the hardware revision and MAC address.
  Rev = WifiRegRead(WF_CSR_HW_REV);
  Mac0 = WifiRegRead(WF_CSR_MAC_ADDR0);
  Mac1 = WifiRegRead(WF_CSR_MAC_ADDR1);
  gWifi.HwRev = Rev;
  gWifi.Mac0 = Mac0;
  gWifi.Mac1 = Mac1;
  Gp = WifiRegRead(WF_CSR_GP_CNTRL);

  Print(L"WIFI: reset done. HW_REV 0x%08x (type 0x%x step 0x%x)\r\n",
        Rev, (UINT32)((Rev >> 4) & 0xFFF), (UINT32)(Rev & 0xF));
  Print(L"WIFI: GP_CNTRL 0x%08x, HW_IF_CONFIG 0x%08x, MBOX_SET 0x%08x\r\n",
        Gp, WifiRegRead(WF_CSR_HW_IF_CONFIG), WifiRegRead(WF_CSR_MBOX_SET));
  Print(L"WIFI: MAC registers 0x%08x 0x%08x, HW RF kill: %s\r\n",
        Mac0, Mac1, (Gp & WF_GP_CNTRL_RF_KILL) ? L"ON" : L"off");
  if (Owned) {
    Print(L"WIFI: power on is complete. The card is ready for firmware.\r\n");
  } else {
    Print(L"WIFI: power on ran, but the card did not give PCI ownership.\r\n");
    Print(L"WIFI: check the hardware Wi-Fi switch or the BIOS setting.\r\n");
  }
  return Owned;
}

STATIC
VOID
WifiProbe(VOID)
{
  UINT32  Cmd;
  UINT32  Bar;
  UINT32  Id;

  if (!WifiFind()) {
    return;
  }

  Cmd = WifiPciRead32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x04);
  Print(L"WIFI: PCI command 0x%04x (memory %s, bus master %s)\r\n",
        Cmd & 0xFFFFU,
        (Cmd & 0x2) ? L"on" : L"off", (Cmd & 0x4) ? L"on" : L"off");

  // Enable memory space and bus mastering.
  WifiPciWrite32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x04, (Cmd | 0x6));
  Cmd = WifiPciRead32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x04);
  Print(L"WIFI: PCI command now 0x%04x\r\n", Cmd & 0xFFFFU);

  Bar = WifiPciRead32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x10) & ~0xFU;
  gWifi.Bar0 = Bar;
  if (Bar == 0 || Bar == 0xFFFFFFF0U) {
    Print(L"WIFI: BAR0 is not set (0x%08x). The firmware did not assign memory.\r\n", Bar);
    return;
  }
  Print(L"WIFI: BAR0 0x%08x (size is checked by the hardware; registers mapped 1:1)\r\n", Bar);

  Id = WifiPciRead32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x00);
  Print(L"WIFI: PCI ID 0x%08x, status 0x%04x\r\n", Id,
        (WifiPciRead32(gWifi.Bus, gWifi.Dev, gWifi.Fn, 0x04) >> 16) & 0xFFFFU);

  gWifi.Regs = (volatile UINT8 *)(UINTN)Bar;

  // A quick sanity read: an unclaimed BAR usually reads all ones.
  Print(L"WIFI: read test: HW_IF_CONFIG 0x%08x, HW_REV 0x%08x\r\n",
        WifiRegRead(WF_CSR_HW_IF_CONFIG), WifiRegRead(WF_CSR_HW_REV));

  WifiPowerOn();
  Print(L"\r\n");
  WifiPrintStatus();
}

//
// Stage B pre-check: read a firmware file and show its TLV header.
// The Intel ucode file has an 88-byte header: "IWL" (0x0A4C5749) at
// offset 4, a release string at offset 8, and the API version at
// offset 0x48.  TLV records (type, length, data) start at offset 88.
//
STATIC
BOOLEAN
WifiParseFirmware(
  CONST CHAR16       *Name,
  EFI_FILE_PROTOCOL  *F
  )
{
  EFI_FILE_INFO  *Info = NULL;
  UINT8          *Buf = NULL;
  UINTN          FileSize;
  UINTN          Total;
  UINTN          Chunk;
  UINT32         Magic;
  UINTN          Pos;
  UINTN          Count = 0;
  UINTN          Shown = 0;
  CHAR8          Rel[33];
  UINTN          I;
  BOOLEAN        Ok = TRUE;

  gWifi.FwFileSize = 0;
  gWifi.FwSections = 0;

  Info = GetFileInfo(F);
  if (Info == NULL || (Info->Attribute & EFI_FILE_DIRECTORY) != 0) {
    if (Info != NULL) {
      gBS->FreePool(Info);
    }
    Print(L"WIFI: %s is not a file.\r\n", Name);
    return FALSE;
  }
  FileSize = (UINTN)Info->FileSize;
  gBS->FreePool(Info);

  if (FileSize < 128 || FileSize > 16U * 1024U * 1024U) {
    Print(L"WIFI: %s has a bad size (%u bytes).\r\n", Name, (UINT32)FileSize);
    return FALSE;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, FileSize, (VOID **)&Buf))) {
    Print(L"WIFI: not enough memory for the firmware file.\r\n");
    return FALSE;
  }
  Total = 0;
  while (Total < FileSize) {
    Chunk = FileSize - Total;
    if (EFI_ERROR(F->Read(F, &Chunk, Buf + Total)) || Chunk == 0) {
      break;
    }
    Total += Chunk;
  }
  if (Total < FileSize) {
    gBS->FreePool(Buf);
    Print(L"WIFI: could not read all of %s (%u of %u bytes).\r\n",
          Name, (UINT32)Total, (UINT32)FileSize);
    return FALSE;
  }

  Magic = *(UINT32 *)(Buf + 4);
  if (Magic != 0x0A4C5749U) {
    gBS->FreePool(Buf);
    Print(L"WIFI: %s is not an Intel ucode file (magic 0x%08x).\r\n", Name, Magic);
    return FALSE;
  }

  for (I = 0; I < 32 && Buf[8 + I] != 0; I++) {
    Rel[I] = (CHAR8)Buf[8 + I];
  }
  Rel[I] = 0;
  Print(L"WIFI: firmware %s, %u bytes, release \"%a\", API %u\r\n",
        Name, (UINT32)FileSize, Rel, *(UINT32 *)(Buf + 0x48));

  Pos = 88;
  while (Pos + 8 <= FileSize && Count < 128) {
    UINT32  Type = *(UINT32 *)(Buf + Pos);
    UINT32  Len = *(UINT32 *)(Buf + Pos + 4);
    UINTN   Next;

    if (Type == 0) {
      break;
    }
    if (Len > FileSize - Pos - 8) {
      Print(L"WIFI: bad TLV at offset %u (type 0x%x len %u).\r\n",
            (UINT32)Pos, Type, Len);
      Ok = FALSE;
      break;
    }
    if (Shown < 8) {
      Print(L"WIFI:   TLV type 0x%02x, %u bytes\r\n", Type, Len);
      Shown++;
    }
    Count++;
    Next = Pos + 8 + Len;
    Next = (Next + 3) & ~((UINTN)3);
    Pos = Next;
  }

  gBS->FreePool(Buf);
  if (!Ok) {
    return FALSE;
  }
  gWifi.FwFileSize = (UINT32)FileSize;
  gWifi.FwSections = (UINT32)Count;
  Print(L"WIFI: firmware file is valid: %u TLV sections.\r\n", (UINT32)Count);
  Print(L"WIFI: next stage is the DMA load (FH) and the ALIVE handshake.\r\n");
  return TRUE;
}

//
// Try to open a firmware file.  First the name the user gave (if any),
// then the default names in the USB root and in a few common folders on
// every HyNIX drive.  Every path tried is printed.
//
STATIC
BOOLEAN
WifiCheckFirmware(
  CONST CHAR16  *Explicit
  )
{
  EFI_FILE_PROTOCOL  *F = NULL;
  CHAR16             Path[MAX_PATH];
  CHAR16             Found[MAX_PATH];
  CHAR16             Drive[4];
  UINTN              Vol;
  UINTN              I;
  UINTN              Tries = 0;
  BOOLEAN            TriedExplicit = FALSE;
  BOOLEAN            HaveFile = FALSE;
  CONST CHAR16       *Names[] = {
    L"IWLWIFI.9462.UCODE",
    L"iwlwifi-Qu-b0-jf-b0-77.ucode",
    L"iwlwifi-Qu-c0-jf-b0-77.ucode",
    L"iwlwifi-QuZ-a0-jf-b0-77.ucode",
    L"iwlwifi-9000-pu-b0-jf-b0-46.ucode",
    L"IWLWIFI.9462.ucode"
  };
  CONST CHAR16       *Dirs[] = {
    L"",
    L"EFI\\HyNIX\\",
    L"EFI\\BOOT\\"
  };

  gWifi.FwFileSize = 0;
  gWifi.FwSections = 0;
  Path[0] = L'\0';
  Found[0] = L'\0';

  if (gVolCount == 0) {
    Print(L"WIFI: no drive found. Plug in the USB stick and boot again.\r\n");
    return FALSE;
  }

  Print(L"WIFI: looking for firmware file IWLWIFI.9462.UCODE ...\r\n");

  // 1. The file the user named, exactly as typed.
  if (Explicit != NULL && Explicit[0] != L'\0') {
    TriedExplicit = TRUE;
    Tries++;
    Print(L"WIFI:   try %s ... ", Explicit);
    if (!EFI_ERROR(OpenPath(Explicit, EFI_FILE_MODE_READ, 0, &F))) {
      Print(L"found\r\n");
      HaveFile = TRUE;
      StrCpyS(Found, MAX_PATH, Explicit);
    } else {
      Print(L"not found\r\n");
    }
  }

  // 2. Default names in the root and common folders of every drive.
  for (Vol = 0; Vol < gVolCount && !HaveFile; Vol++) {
    Drive[0] = (CHAR16)(L'C' + Vol);
    Drive[1] = L':';
    Drive[2] = L'\\';
    Drive[3] = L'\0';
    for (I = 0; I < sizeof(Names) / sizeof(Names[0]) && !HaveFile; I++) {
      UINTN  D;

      for (D = 0; D < sizeof(Dirs) / sizeof(Dirs[0]) && !HaveFile; D++) {
        // Skip the name variants in subfolders to keep the list short.
        if (D > 0 && I == sizeof(Names) / sizeof(Names[0]) - 1) {
          continue;
        }
        StrCpyS(Path, MAX_PATH, Drive);
        StrCatS(Path, MAX_PATH, Dirs[D]);
        StrCatS(Path, MAX_PATH, Names[I]);
        Tries++;
        Print(L"WIFI:   try %s ... ", Path);
        if (!EFI_ERROR(OpenPath(Path, EFI_FILE_MODE_READ, 0, &F))) {
          Print(L"found\r\n");
          HaveFile = TRUE;
          StrCpyS(Found, MAX_PATH, Path);
          break;
        }
        Print(L"not found\r\n");
      }
    }
  }

  if (!HaveFile || F == NULL) {
    Print(L"WIFI: firmware file not found. Tried %u path(s).\r\n", (UINT32)Tries);
    if (TriedExplicit) {
      Print(L"WIFI: the name you gave, and the default names, were not found.\r\n");
    }
    Print(L"WIFI: Copy the Intel wireless firmware to the USB root (the folder\r\n");
    Print(L"WIFI: that holds the EFI folder) and name it exactly:\r\n");
    Print(L"WIFI:   IWLWIFI.9462.UCODE\r\n");
    Print(L"WIFI: The file is iwlwifi-Qu-b0-jf-b0-77.ucode from linux-firmware.\r\n");
    return FALSE;
  }

  {
    BOOLEAN  Ok = WifiParseFirmware(Found, F);

    F->Close(F);
    return Ok;
  }
}

STATIC
BOOLEAN
WifiSame(
  CONST CHAR16  *A,
  CONST CHAR16  *B
  )
{
  while (*A != L'\0' && *B != L'\0') {
    CHAR16  Ca = (*A >= L'a' && *A <= L'z') ? (CHAR16)(*A - L'a' + L'A') : *A;
    CHAR16  Cb = (*B >= L'a' && *B <= L'z') ? (CHAR16)(*B - L'a' + L'A') : *B;

    if (Ca != Cb) {
      return FALSE;
    }
    A++;
    B++;
  }
  return (BOOLEAN)(*A == L'\0' && *B == L'\0');
}

STATIC
VOID
CmdWifi(
  CHAR16  *Args
  )
{
  CHAR16  *C = Args;
  CHAR16  Sub[24];
  CHAR16  File[MAX_PATH];

  if (!NextToken(&C, Sub, 24)) {
    WifiPrintStatus();
    return;
  }

  if (WifiSame(Sub, L"SCAN")) {
    WifiScan();
    return;
  }
  if (WifiSame(Sub, L"PROBE") || WifiSame(Sub, L"INIT")) {
    WifiProbe();
    return;
  }
  if (WifiSame(Sub, L"STATUS")) {
    WifiPrintStatus();
    return;
  }
  if (WifiSame(Sub, L"FIRMWARE") || WifiSame(Sub, L"FW")) {
    if (!NeedVolume()) {
      return;
    }
    if (!NextToken(&C, File, MAX_PATH)) {
      File[0] = L'\0';
    }
    WifiCheckFirmware(File);
    return;
  }

  Print(L"Usage: WIFI [SCAN | PROBE | STATUS | FIRMWARE <file>]\r\n");
  Print(L"  WIFI SCAN              list every PCI device (network controllers marked)\r\n");
  Print(L"  WIFI PROBE             find the Intel AC 9462, reset and power it on\r\n");
  Print(L"  WIFI FIRMWARE <file>   check an Intel ucode file (default IWLWIFI.9462.UCODE)\r\n");
  Print(L"  WIFI STATUS            show the last result\r\n");
}
