//
// =====================================================================
//  HyNIX network support.
//
//  Uses the UEFI network stack that the firmware provides:
//    SimpleNetwork  - adapter and link state
//    Ip4Config2     - IPv4 address, mask and DHCP policy
//    Dns4           - host name lookup
//    Tcp4           - the HTTP client used by the browser
//
//  HyNIX does not bring its own Wi-Fi driver. A wireless card (for
//  example the Intel Wireless-AC 9462) only works here when the laptop
//  firmware exposes it as a UEFI network adapter. Wired and USB
//  Ethernet adapters normally do.
// =====================================================================
//

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleNetwork.h>
#include <Protocol/Ip4Config2.h>
#include <Protocol/Tcp4.h>
#include <Protocol/Dns4.h>
#include <Protocol/UsbIo.h>
#include <Protocol/ServiceBinding.h>

#define NET_HTTP_MAX   (192 * 1024)

typedef struct {
  BOOLEAN              Present;
  UINTN                Count;
  UINTN                IpCount;
  CHAR16               Name[40];
  UINT8                Mac[6];
  BOOLEAN              LinkUp;
  BOOLEAN              HasIp;
  EFI_IPv4_ADDRESS     Ip;
  EFI_IPv4_ADDRESS     Mask;
  EFI_IP4_CONFIG2_POLICY  Policy;
  UINT32               DnsCount;
  EFI_IPv4_ADDRESS     Dns[2];
} HYNETINFO;

STATIC
VOID
NetIpText(
  EFI_IPv4_ADDRESS  *A,
  CHAR16            *Out,
  UINTN             OutBytes
  )
{
  UnicodeSPrint(
    Out,
    OutBytes,
    L"%u.%u.%u.%u",
    (UINT32)A->Addr[0],
    (UINT32)A->Addr[1],
    (UINT32)A->Addr[2],
    (UINT32)A->Addr[3]
    );
}

//
// Set to TRUE while an app or the NET command wants HyNIX to run DHCP
// itself (the firmware usually does this at power on).
//
STATIC BOOLEAN  gNetTryDhcp = FALSE;

//
// USB tethering. The drivers are shipped next to HyNIX.EFI and loaded
// at start-up, because the firmware does not know about them.
// RNDIS covers Android phones (Samsung, Pixel and most others) and
// iPhone tethering. CDC-ECM covers Linux phones and some routers.
//
STATIC UINTN    gUsbNetLoaded = 0;
STATIC UINTN    gUsbNetFailed = 0;
STATIC BOOLEAN  gUsbDrvFound[4] = { FALSE, FALSE, FALSE, FALSE };
STATIC CHAR16   gUsbDrvDir[24]  = L"\\EFI\\HyNIX\\";

//
// Folders, on the boot volume, that are searched for the drivers. Any one
// of them works, so BOOTX64.EFI (or HyNIX.EFI) and the four drivers can
// also sit together in one folder.
//
STATIC CONST CHAR16  *gUsbDriverDirs[] = {
  L"\\EFI\\HyNIX\\",
  L"\\EFI\\BOOT\\",
  L"\\EFI\\",
  L"\\"
};

STATIC CONST CHAR16  *gUsbDriverFiles[] = {
  L"UsbRndis.efi",
  L"UsbCdcEcm.efi",
  L"UsbCdcNcm.efi",
  L"NetworkCommon.efi"
};

STATIC
EFI_HANDLE
NetLoadImageFile(
  EFI_HANDLE    Parent,
  CONST CHAR16  *Name
  )
{
  EFI_LOADED_IMAGE_PROTOCOL  *Li = NULL;
  EFI_DEVICE_PATH_PROTOCOL   *Dp = NULL;
  EFI_HANDLE                 Image = NULL;
  EFI_STATUS                 Status;
  CHAR16                     Path[96];
  UINTN                      D;

  if (EFI_ERROR(gBS->HandleProtocol(Parent, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) || Li == NULL) {
    return NULL;
  }

  for (D = 0; D < sizeof(gUsbDriverDirs) / sizeof(gUsbDriverDirs[0]); D++) {
    UnicodeSPrint(Path, sizeof(Path), L"%s%s", gUsbDriverDirs[D], Name);
    Dp = FileDevicePath(Li->DeviceHandle, Path);
    if (Dp == NULL) {
      continue;
    }

    Status = gBS->LoadImage(FALSE, Parent, Dp, NULL, 0, &Image);
    gBS->FreePool(Dp);

    if (!EFI_ERROR(Status) && Image != NULL) {
      StrCpyS(gUsbDrvDir, sizeof(gUsbDrvDir) / sizeof(gUsbDrvDir[0]), (CHAR16 *)gUsbDriverDirs[D]);
      return Image;
    }
    Image = NULL;
  }

  return NULL;
}

//
// Give every new driver a chance to bind to the hardware it supports.
//
STATIC
VOID
NetConnectAll(
  VOID
  )
{
  EFI_HANDLE  *Handles = NULL;
  UINTN       Count = 0;
  UINTN       I;

  if (EFI_ERROR(gBS->LocateHandleBuffer(AllHandles, NULL, NULL, &Count, &Handles))) {
    return;
  }

  for (I = 0; I < Count; I++) {
    gBS->ConnectController(Handles[I], NULL, NULL, TRUE);
  }
  gBS->FreePool(Handles);
}

STATIC
VOID
NetLoadUsbDrivers(
  EFI_HANDLE  Parent
  )
{
  EFI_HANDLE  Image;
  UINTN       I;

  for (I = 0; I < sizeof(gUsbDriverFiles) / sizeof(gUsbDriverFiles[0]); I++) {
    Image = NetLoadImageFile(Parent, gUsbDriverFiles[I]);
    gUsbDrvFound[I] = (BOOLEAN)(Image != NULL);
    if (Image == NULL) {
      continue;
    }
    if (EFI_ERROR(gBS->StartImage(Image, NULL, NULL))) {
      gUsbNetFailed++;
    } else {
      gUsbNetLoaded++;
    }
  }

  if (gUsbNetLoaded > 0) {
    //
    // Two passes: the first starts the USB bus, the second binds the
    // network drivers to the interfaces that the bus just created.
    //
    NetConnectAll();
    gBS->Stall(200 * 1000);
    NetConnectAll();
  }
}

//
// Print every USB interface the firmware knows about, with its class
// numbers, so a phone that is not picked up can be identified.
//
STATIC
VOID
NetUsbInfo(
  VOID
  )
{
  EFI_HANDLE  *H = NULL;
  UINTN       Count = 0;
  UINTN       I;
  UINTN       Shown = 0;

  Print(L"\r\nUSB interfaces\r\n--------------\r\n");
  Print(L"  Drivers found : %u of 4 in %s\r\n", (UINT32)gUsbNetLoaded, gUsbDrvDir);

  if (EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiUsbIoProtocolGuid, NULL, &Count, &H))) {
    Print(L"  The firmware reports no USB interfaces.\r\n\r\n");
    return;
  }

  for (I = 0; I < Count; I++) {
    EFI_USB_IO_PROTOCOL           *Usb = NULL;
    EFI_USB_INTERFACE_DESCRIPTOR  Id;
    EFI_USB_DEVICE_DESCRIPTOR     Dev;
    EFI_SIMPLE_NETWORK_PROTOCOL   *Snp = NULL;
    BOOLEAN                       HasNet;

    if (EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiUsbIoProtocolGuid, (VOID **)&Usb)) || Usb == NULL) {
      continue;
    }

    ZeroMem(&Id, sizeof(Id));
    ZeroMem(&Dev, sizeof(Dev));
    Usb->UsbGetInterfaceDescriptor(Usb, &Id);
    Usb->UsbGetDeviceDescriptor(Usb, &Dev);
    HasNet = (BOOLEAN)!EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiSimpleNetworkProtocolGuid, (VOID **)&Snp));

    Print(
      L"  %u) %04x:%04x if %u class %02x/%02x/%02x %s\r\n",
      (UINT32)Shown,
      (UINT32)Dev.IdVendor,
      (UINT32)Dev.IdProduct,
      (UINT32)Id.InterfaceNumber,
      (UINT32)Id.InterfaceClass,
      (UINT32)Id.InterfaceSubClass,
      (UINT32)Id.InterfaceProtocol,
      HasNet ? L"(network adapter)" : L""
      );
    Shown++;
  }

  if (Shown == 0) {
    Print(L"  No USB interface could be read.\r\n");
  }

  Print(L"\r\n  USB tethering needs class e0/01/03 (Android) or 02/06/00.\r\n\r\n");
  gBS->FreePool(H);
}

STATIC
VOID
NetMacText(
  UINT8   *Mac,
  CHAR16  *Out,
  UINTN   OutBytes
  )
{
  UnicodeSPrint(
    Out,
    OutBytes,
    L"%02x:%02x:%02x:%02x:%02x:%02x",
    (UINT32)Mac[0],
    (UINT32)Mac[1],
    (UINT32)Mac[2],
    (UINT32)Mac[3],
    (UINT32)Mac[4],
    (UINT32)Mac[5]
    );
}

//
// Read adapter, address and DNS information. Safe to call at any time;
// missing pieces are simply reported as absent.
//
STATIC
VOID
NetQuery(
  HYNETINFO  *N
  )
{
  EFI_HANDLE                     *H = NULL;
  UINTN                          Count = 0;
  UINTN                          I;
  EFI_SIMPLE_NETWORK_PROTOCOL    *Snp = NULL;
  EFI_HANDLE                     SnpHandle = NULL;
  BOOLEAN                        SnpHasIp = FALSE;
  EFI_IP4_CONFIG2_PROTOCOL       *Cfg = NULL;
  EFI_DNS4_PROTOCOL              *Dns = NULL;
  EFI_DNS4_MODE_DATA             Mode;

  ZeroMem(N, sizeof(*N));
  N->Policy = Ip4Config2PolicyDhcp;

  if (!EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiSimpleNetworkProtocolGuid, NULL, &Count, &H))) {
    for (I = 0; I < Count; I++) {
      EFI_SIMPLE_NETWORK_PROTOCOL  *P = NULL;
      EFI_IP4_CONFIG2_PROTOCOL     *Cfg2 = NULL;
      BOOLEAN                      ThisHasIp = FALSE;

      if (EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiSimpleNetworkProtocolGuid, (VOID **)&P)) || P == NULL) {
        continue;
      }
      if (P->Mode == NULL) {
        continue;
      }
      N->Count++;

      //
      // Prefer an adapter that already has an IPv4 address, so a USB
      // tethered phone wins over an unconfigured wired port.
      //
      if (!EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiIp4Config2ProtocolGuid, (VOID **)&Cfg2)) && Cfg2 != NULL) {
        UINTN                          Size = 0;
        EFI_IP4_CONFIG2_INTERFACE_INFO *Info = NULL;

        if (Cfg2->GetData(Cfg2, Ip4Config2DataTypeInterfaceInfo, &Size, NULL) == EFI_BUFFER_TOO_SMALL &&
            !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Info))) {
          if (!EFI_ERROR(Cfg2->GetData(Cfg2, Ip4Config2DataTypeInterfaceInfo, &Size, Info))) {
            ThisHasIp = (BOOLEAN)((Info->StationAddress.Addr[0] | Info->StationAddress.Addr[1] |
                                   Info->StationAddress.Addr[2] | Info->StationAddress.Addr[3]) != 0);
          }
          gBS->FreePool(Info);
        }
      }

      if (Snp == NULL || (ThisHasIp && !SnpHasIp)) {
        Snp = P;
        SnpHandle = H[I];
        SnpHasIp = ThisHasIp;
      }
    }
    gBS->FreePool(H);
  }

  if (Snp != NULL) {
    //
    // Some firmware leaves the adapter stopped until an application
    // starts it. DHCP needs it running.
    //
    if (Snp->Mode->State == EfiSimpleNetworkStopped) {
      Snp->Start(Snp);
    }
    if (Snp->Mode->State == EfiSimpleNetworkStarted) {
      Snp->Initialize(Snp, 0, 0);
    }

    N->Present = TRUE;
    CopyMem(N->Mac, Snp->Mode->CurrentAddress.Addr, 6);
    N->LinkUp = Snp->Mode->MediaPresentSupported ? Snp->Mode->MediaPresent : TRUE;
    UnicodeSPrint(N->Name, sizeof(N->Name), L"UEFI network adapter");
  }

  //
  // IPv4 configuration. The firmware normally runs DHCP during POST.
  //
  if (SnpHandle != NULL) {
    gBS->HandleProtocol(SnpHandle, &gEfiIp4Config2ProtocolGuid, (VOID **)&Cfg);
  }
  if (Cfg == NULL) {
    gBS->LocateProtocol(&gEfiIp4Config2ProtocolGuid, NULL, (VOID **)&Cfg);
  }
  if (Cfg != NULL) {
    UINTN                                 Size = 0;
    EFI_IP4_CONFIG2_INTERFACE_INFO        *Info = NULL;
    EFI_IP4_CONFIG2_POLICY                Policy = Ip4Config2PolicyDhcp;

    if (Cfg->GetData(Cfg, Ip4Config2DataTypeInterfaceInfo, &Size, NULL) == EFI_BUFFER_TOO_SMALL &&
        Size >= sizeof(EFI_IP4_CONFIG2_INTERFACE_INFO) &&
        !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Info))) {
      if (!EFI_ERROR(Cfg->GetData(Cfg, Ip4Config2DataTypeInterfaceInfo, &Size, Info))) {
        CopyMem(&N->Ip, &Info->StationAddress, sizeof(N->Ip));
        CopyMem(&N->Mask, &Info->SubnetMask, sizeof(N->Mask));
        N->HasIp = (BOOLEAN)((N->Ip.Addr[0] | N->Ip.Addr[1] | N->Ip.Addr[2] | N->Ip.Addr[3]) != 0);
        N->IpCount = 1;
        if (Info->HwAddressSize == 6 && Snp == NULL) {
          CopyMem(N->Mac, Info->HwAddress.Addr, 6);
          N->Present = TRUE;
        }
      }
      gBS->FreePool(Info);
    }

    Size = sizeof(Policy);
    if (!EFI_ERROR(Cfg->GetData(Cfg, Ip4Config2DataTypePolicy, &Size, &Policy))) {
      N->Policy = Policy;
    }
  }

  //
  // No address yet: ask the firmware DHCP client for one. This can take
  // a few seconds, so it only happens when an app asks for it.
  //
  if (!N->HasIp && gNetTryDhcp && Cfg != NULL) {
    EFI_IP4_CONFIG2_POLICY  Policy = Ip4Config2PolicyDhcp;
    UINTN                   Try;

    if (!EFI_ERROR(Cfg->SetData(Cfg, Ip4Config2DataTypePolicy, sizeof(Policy), &Policy))) {
      for (Try = 0; Try < 24 && !N->HasIp; Try++) {
        UINTN                            Size2 = 0;
        EFI_IP4_CONFIG2_INTERFACE_INFO   *Info2 = NULL;

        gBS->Stall(250 * 1000);

        if (Cfg->GetData(Cfg, Ip4Config2DataTypeInterfaceInfo, &Size2, NULL) == EFI_BUFFER_TOO_SMALL &&
            Size2 >= sizeof(EFI_IP4_CONFIG2_INTERFACE_INFO) &&
            !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size2, (VOID **)&Info2))) {
          if (!EFI_ERROR(Cfg->GetData(Cfg, Ip4Config2DataTypeInterfaceInfo, &Size2, Info2))) {
            CopyMem(&N->Ip, &Info2->StationAddress, sizeof(N->Ip));
            CopyMem(&N->Mask, &Info2->SubnetMask, sizeof(N->Mask));
            N->HasIp = (BOOLEAN)((N->Ip.Addr[0] | N->Ip.Addr[1] | N->Ip.Addr[2] | N->Ip.Addr[3]) != 0);
          }
          gBS->FreePool(Info2);
        }
      }
      N->Policy = Ip4Config2PolicyDhcp;
    }
  }

  //
  // DNS servers, if the firmware configured them.
  //
  if (!EFI_ERROR(gBS->LocateProtocol(&gEfiDns4ProtocolGuid, NULL, (VOID **)&Dns)) && Dns != NULL) {
    ZeroMem(&Mode, sizeof(Mode));
    if (!EFI_ERROR(Dns->GetModeData(Dns, &Mode)) && Mode.DnsServerList != NULL) {
      N->DnsCount = (Mode.DnsServerCount > 2) ? 2 : Mode.DnsServerCount;
      for (I = 0; I < N->DnsCount; I++) {
        CopyMem(&N->Dns[I], &Mode.DnsServerList[I], sizeof(EFI_IPv4_ADDRESS));
      }
      gBS->FreePool(Mode.DnsServerList);
    }
  }
}

//
// ---------------------------------------------------------------
// Small network helper functions
// ---------------------------------------------------------------
//
STATIC
EFI_STATUS
NetWait(
  EFI_EVENT  Event,
  UINTN      Milliseconds
  )
{
  EFI_STATUS  Status;
  EFI_EVENT   Timer = NULL;
  EFI_EVENT   Events[2];
  UINTN       Index = 1;

  if (EFI_ERROR(gBS->CreateEvent(EVT_TIMER, TPL_APPLICATION, NULL, NULL, &Timer))) {
    gBS->WaitForEvent(1, &Event, &Index);
    return EFI_SUCCESS;
  }

  gBS->SetTimer(Timer, TimerRelative, (UINT64)Milliseconds * 10000ULL);
  Events[0] = Event;
  Events[1] = Timer;
  Status = gBS->WaitForEvent(2, Events, &Index);
  gBS->SetTimer(Timer, TimerCancel, 0);
  gBS->CloseEvent(Timer);

  if (EFI_ERROR(Status)) {
    return Status;
  }
  return (Index == 0) ? EFI_SUCCESS : EFI_TIMEOUT;
}

STATIC
BOOLEAN
NetParseIp(
  CONST CHAR16      *Text,
  EFI_IPv4_ADDRESS  *Ip
  )
{
  UINTN  Part = 0;
  UINTN  Value = 0;
  UINTN  Digits = 0;
  CONST CHAR16  *P = Text;

  ZeroMem(Ip, sizeof(*Ip));

  for (;;) {
    if (*P >= L'0' && *P <= L'9') {
      Value = Value * 10 + (UINTN)(*P - L'0');
      Digits++;
      if (Value > 255 || Digits > 3) {
        return FALSE;
      }
      P++;
      continue;
    }

    if (*P != L'.' && *P != L'\0') {
      return FALSE;
    }
    if (Digits == 0 || Part > 3) {
      return FALSE;
    }

    Ip->Addr[Part++] = (UINT8)Value;
    Value = 0;
    Digits = 0;

    if (*P == L'\0') {
      break;
    }
    P++;
  }

  return (BOOLEAN)(Part == 4);
}

//
// Some firmware and some phone links hand out an address but no DNS
// server. Use two public servers then, so that BROWSE <name> still works.
//
STATIC
VOID
NetDnsEnsure(
  EFI_DNS4_PROTOCOL  *Dns
  )
{
  EFI_DNS4_MODE_DATA    Mode;
  EFI_DNS4_CONFIG_DATA  Cfg;
  EFI_IPv4_ADDRESS      *Servers;

  if (Dns == NULL) {
    return;
  }

  ZeroMem(&Mode, sizeof(Mode));
  if (EFI_ERROR(Dns->GetModeData(Dns, &Mode))) {
    return;
  }

  if (Mode.DnsServerCount > 0) {
    if (Mode.DnsServerList != NULL) {
      gBS->FreePool(Mode.DnsServerList);
    }
    return;
  }
  if (Mode.DnsServerList != NULL) {
    gBS->FreePool(Mode.DnsServerList);
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, 2 * sizeof(EFI_IPv4_ADDRESS), (VOID **)&Servers))) {
    return;
  }

  ZeroMem(Servers, 2 * sizeof(EFI_IPv4_ADDRESS));
  Servers[0].Addr[0] = 8;
  Servers[0].Addr[1] = 8;
  Servers[0].Addr[2] = 8;
  Servers[0].Addr[3] = 8;
  Servers[1].Addr[0] = 1;
  Servers[1].Addr[1] = 1;
  Servers[1].Addr[2] = 1;
  Servers[1].Addr[3] = 1;

  ZeroMem(&Cfg, sizeof(Cfg));
  Cfg.DnsServerListCount = 2;
  Cfg.DnsServerList      = Servers;
  Cfg.UseDefaultSetting  = TRUE;
  Cfg.EnableDnsCache     = TRUE;
  Cfg.Protocol           = 17;      // UDP
  Cfg.RetryCount         = 2;
  Cfg.RetryInterval      = 2;

  Dns->Configure(Dns, &Cfg);
  gBS->FreePool(Servers);
}

STATIC
BOOLEAN
NetResolve(
  CONST CHAR16      *Host,
  EFI_IPv4_ADDRESS  *Ip,
  CHAR16            *Msg,
  UINTN             MsgBytes
  )
{
  EFI_DNS4_PROTOCOL          *Dns = NULL;
  EFI_DNS4_COMPLETION_TOKEN  Token;
  EFI_STATUS                 Status;
  BOOLEAN                    Ok = FALSE;

  if (NetParseIp(Host, Ip)) {
    UnicodeSPrint(Msg, MsgBytes, L"Using address %s", Host);
    return TRUE;
  }

  if (EFI_ERROR(gBS->LocateProtocol(&gEfiDns4ProtocolGuid, NULL, (VOID **)&Dns)) || Dns == NULL) {
    UnicodeSPrint(Msg, MsgBytes, L"No DNS in firmware. Try an IP address.");
    return FALSE;
  }

  NetDnsEnsure(Dns);

  ZeroMem(&Token, sizeof(Token));
  if (EFI_ERROR(gBS->CreateEvent(0, TPL_APPLICATION, NULL, NULL, &Token.Event))) {
    UnicodeSPrint(Msg, MsgBytes, L"Out of memory");
    return FALSE;
  }
  Token.RetryCount = 2;
  Token.RetryInterval = 2;

  Status = Dns->HostNameToIp(Dns, (CHAR16 *)Host, &Token);
  if (!EFI_ERROR(Status)) {
    Status = NetWait(Token.Event, 9000);
  }

  if (!EFI_ERROR(Status) && !EFI_ERROR(Token.Status) &&
      Token.RspData.H2AData != NULL && Token.RspData.H2AData->IpCount > 0 &&
      Token.RspData.H2AData->IpList != NULL) {
    CopyMem(Ip, &Token.RspData.H2AData->IpList[0], sizeof(*Ip));
    Ok = TRUE;
    UnicodeSPrint(Msg, MsgBytes, L"Resolved %s", Host);
  } else {
    UnicodeSPrint(Msg, MsgBytes, L"Could not resolve %s", Host);
  }

  if (Token.RspData.H2AData != NULL) {
    if (Token.RspData.H2AData->IpList != NULL) {
      gBS->FreePool(Token.RspData.H2AData->IpList);
    }
    gBS->FreePool(Token.RspData.H2AData);
  }
  gBS->CloseEvent(Token.Event);
  return Ok;
}

//
// Open a TCP connection. On success *Tcp and *Child are set and must be
// passed to NetTcpClose.
//
STATIC
EFI_STATUS
NetTcpOpen(
  EFI_IPv4_ADDRESS  *Ip,
  UINT16            Port,
  EFI_TCP4_PROTOCOL **Tcp,
  EFI_SERVICE_BINDING_PROTOCOL **Binding,
  EFI_HANDLE        *Child
  )
{
  EFI_TCP4_PROTOCOL          *T = NULL;
  EFI_SERVICE_BINDING_PROTOCOL *Sb = NULL;
  EFI_TCP4_CONFIG_DATA       Cfg;
  EFI_TCP4_CONNECTION_TOKEN  Token;
  EFI_STATUS                 Status;

  *Tcp = NULL;
  *Binding = NULL;
  *Child = NULL;

  if (EFI_ERROR(gBS->LocateProtocol(&gEfiTcp4ServiceBindingProtocolGuid, NULL, (VOID **)&Sb)) || Sb == NULL) {
    return EFI_NOT_FOUND;
  }

  Status = Sb->CreateChild(Sb, Child);
  if (EFI_ERROR(Status)) {
    return Status;
  }

  if (EFI_ERROR(gBS->HandleProtocol(*Child, &gEfiTcp4ProtocolGuid, (VOID **)&T)) || T == NULL) {
    Sb->DestroyChild(Sb, *Child);
    *Child = NULL;
    return EFI_NOT_FOUND;
  }

  ZeroMem(&Cfg, sizeof(Cfg));
  Cfg.TypeOfService = 0;
  Cfg.TimeToLive = 64;
  Cfg.AccessPoint.UseDefaultAddress = TRUE;
  Cfg.AccessPoint.StationPort = 0;
  Cfg.AccessPoint.ActiveFlag = TRUE;
  Cfg.AccessPoint.RemotePort = Port;
  CopyMem(&Cfg.AccessPoint.RemoteAddress, Ip, sizeof(*Ip));

  Status = T->Configure(T, &Cfg);
  if (EFI_ERROR(Status)) {
    Sb->DestroyChild(Sb, *Child);
    *Child = NULL;
    return Status;
  }

  ZeroMem(&Token, sizeof(Token));
  if (EFI_ERROR(gBS->CreateEvent(0, TPL_APPLICATION, NULL, NULL, &Token.CompletionToken.Event))) {
    T->Configure(T, NULL);
    Sb->DestroyChild(Sb, *Child);
    *Child = NULL;
    return EFI_OUT_OF_RESOURCES;
  }

  Status = T->Connect(T, &Token);
  if (!EFI_ERROR(Status)) {
    Status = NetWait(Token.CompletionToken.Event, 8000);
    if (!EFI_ERROR(Status)) {
      Status = Token.CompletionToken.Status;
    }
  }
  gBS->CloseEvent(Token.CompletionToken.Event);

  if (EFI_ERROR(Status)) {
    T->Configure(T, NULL);
    Sb->DestroyChild(Sb, *Child);
    *Child = NULL;
    return Status;
  }

  *Tcp = T;
  *Binding = Sb;
  return EFI_SUCCESS;
}

STATIC
VOID
NetTcpClose(
  EFI_TCP4_PROTOCOL             *Tcp,
  EFI_SERVICE_BINDING_PROTOCOL  *Binding,
  EFI_HANDLE                    Child
  )
{
  EFI_TCP4_CLOSE_TOKEN  CloseTok;

  if (Tcp != NULL) {
    ZeroMem(&CloseTok, sizeof(CloseTok));
    if (!EFI_ERROR(gBS->CreateEvent(0, TPL_APPLICATION, NULL, NULL, &CloseTok.CompletionToken.Event))) {
      if (!EFI_ERROR(Tcp->Close(Tcp, &CloseTok))) {
        NetWait(CloseTok.CompletionToken.Event, 2000);
      }
      gBS->CloseEvent(CloseTok.CompletionToken.Event);
    }
    Tcp->Configure(Tcp, NULL);
  }
  if (Binding != NULL && Child != NULL) {
    Binding->DestroyChild(Binding, Child);
  }
}

STATIC
EFI_STATUS
NetTcpSend(
  EFI_TCP4_PROTOCOL  *Tcp,
  CHAR8              *Data,
  UINTN              Length
  )
{
  EFI_TCP4_IO_TOKEN          Token;
  EFI_TCP4_TRANSMIT_DATA     Tx;
  EFI_STATUS                 Status;

  ZeroMem(&Token, sizeof(Token));
  ZeroMem(&Tx, sizeof(Tx));
  Tx.Push = TRUE;
  Tx.DataLength = (UINT32)Length;
  Tx.FragmentCount = 1;
  Tx.FragmentTable[0].FragmentLength = (UINT32)Length;
  Tx.FragmentTable[0].FragmentBuffer = Data;

  if (EFI_ERROR(gBS->CreateEvent(0, TPL_APPLICATION, NULL, NULL, &Token.CompletionToken.Event))) {
    return EFI_OUT_OF_RESOURCES;
  }

  Token.Packet.TxData = &Tx;
  Status = Tcp->Transmit(Tcp, &Token);
  if (!EFI_ERROR(Status)) {
    Status = NetWait(Token.CompletionToken.Event, 8000);
    if (!EFI_ERROR(Status)) {
      Status = Token.CompletionToken.Status;
    }
  }

  gBS->CloseEvent(Token.CompletionToken.Event);
  return Status;
}

//
// Read the whole response until the peer closes the connection.
//
STATIC
UINTN
NetTcpReceiveAll(
  EFI_TCP4_PROTOCOL  *Tcp,
  CHAR8              *Out,
  UINTN              OutMax
  )
{
  EFI_TCP4_IO_TOKEN       Token;
  EFI_TCP4_RECEIVE_DATA   Rx;
  EFI_STATUS              Status;
  UINTN                   Total = 0;
  UINTN                   Got;
  UINTN                   Guard = 0;

  while (Total + 1 < OutMax && Guard++ < 4096) {
    Got = OutMax - Total - 1;
    if (Got > 32768) {
      Got = 32768;
    }

    ZeroMem(&Token, sizeof(Token));
    ZeroMem(&Rx, sizeof(Rx));
    Rx.UrgentFlag = FALSE;
    Rx.DataLength = (UINT32)Got;
    Rx.FragmentCount = 1;
    Rx.FragmentTable[0].FragmentLength = (UINT32)Got;
    Rx.FragmentTable[0].FragmentBuffer = Out + Total;

    if (EFI_ERROR(gBS->CreateEvent(0, TPL_APPLICATION, NULL, NULL, &Token.CompletionToken.Event))) {
      break;
    }

    Token.Packet.RxData = &Rx;
    Status = Tcp->Receive(Tcp, &Token);
    if (!EFI_ERROR(Status)) {
      Status = NetWait(Token.CompletionToken.Event, 12000);
      if (!EFI_ERROR(Status)) {
        Status = Token.CompletionToken.Status;
      }
    }
    gBS->CloseEvent(Token.CompletionToken.Event);

    if (Status == EFI_CONNECTION_FIN || Status == EFI_CONNECTION_RESET) {
      break;
    }
    if (EFI_ERROR(Status)) {
      break;
    }
    if (Rx.DataLength == 0) {
      break;
    }

    Total += Rx.DataLength;
    Out[Total] = '\0';

    if (AsciiStrStr(Out, "\r\n\r\n") != NULL && Rx.DataLength < 1400) {
      // Likely a small complete answer; keep reading once more for safety.
    }
  }

  Out[Total] = '\0';
  return Total;
}

//
// Simple HTTP/1.0 GET. Returns the number of body bytes in Out.
// Msg receives a human readable status.
//
STATIC
UINTN
NetHttpGet(
  CONST CHAR16  *Host,
  UINT16        Port,
  CONST CHAR8   *Path,
  CHAR8         *Out,
  UINTN         OutMax,
  CHAR16        *Msg,
  UINTN         MsgBytes
  )
{
  EFI_IPv4_ADDRESS              Ip;
  EFI_TCP4_PROTOCOL             *Tcp = NULL;
  EFI_SERVICE_BINDING_PROTOCOL  *Binding = NULL;
  EFI_HANDLE                    Child = NULL;
  EFI_STATUS                    Status;
  CHAR8                         Request[512];
  UINTN                         Len = 0;
  UINTN                         Body = 0;
  UINTN                         HeaderEnd = 0;
  CHAR8                         *P;
  CHAR8                         HostA[128];
  UINTN                         I;

  Out[0] = '\0';

  if (!NetResolve(Host, &Ip, Msg, MsgBytes)) {
    return 0;
  }

  for (I = 0; Host[I] != L'\0' && I < 127; I++) {
    HostA[I] = (CHAR8)Host[I];
  }
  HostA[I] = 0;

  Status = NetTcpOpen(&Ip, Port, &Tcp, &Binding, &Child);
  if (EFI_ERROR(Status)) {
    UnicodeSPrint(Msg, MsgBytes, L"Connection failed (%r)", Status);
    return 0;
  }

  AsciiSPrint(
    Request,
    sizeof(Request),
    "GET %a HTTP/1.0\r\nHost: %a\r\nUser-Agent: HyNIX/1.0\r\nAccept: text/html,text/plain\r\nConnection: close\r\n\r\n",
    Path,
    HostA
    );

  Status = NetTcpSend(Tcp, Request, AsciiStrLen(Request));
  if (EFI_ERROR(Status)) {
    UnicodeSPrint(Msg, MsgBytes, L"Send failed (%r)", Status);
    NetTcpClose(Tcp, Binding, Child);
    return 0;
  }

  Len = NetTcpReceiveAll(Tcp, Out, OutMax);
  NetTcpClose(Tcp, Binding, Child);

  if (Len == 0) {
    UnicodeSPrint(Msg, MsgBytes, L"No data received");
    return 0;
  }

  if (AsciiStrnCmp(Out, "HTTP/", 5) != 0) {
    UnicodeSPrint(Msg, MsgBytes, L"Not an HTTP answer");
    return 0;
  }

  P = AsciiStrStr(Out, "\r\n\r\n");
  if (P != NULL) {
    HeaderEnd = (UINTN)(P - Out) + 4;
  }

  if (AsciiStrStr(Out, " 200 ") == NULL && AsciiStrStr(Out, " 200\r") == NULL) {
    UnicodeSPrint(Msg, MsgBytes, L"Server did not return 200 OK");
    return 0;
  }

  Body = Len - HeaderEnd;
  CopyMem(Out, Out + HeaderEnd, Body);
  Out[Body] = '\0';

  UnicodeSPrint(Msg, MsgBytes, L"%u bytes received", (UINT32)Body);
  return Body;
}
