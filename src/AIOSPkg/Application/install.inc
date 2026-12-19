//
// =====================================================================
//  HyNIX installer support.
//
//  Safety rules that this file never breaks:
//    * It never writes a partition table, never formats a volume and
//      never deletes files. It only copies files into a FAT volume that
//      the firmware already sees.
//    * It asks before it writes.
//    * It refuses a read only volume and a volume with too little space.
//
//  Installation is: copy BOOTX64.EFI to \EFI\HyNIX\BOOTX64.EFI on the
//  chosen volume, and optionally add a "HyNIX" entry to the UEFI boot
//  order. For a USB stick it also writes \EFI\BOOT\BOOTX64.EFI, which
//  every UEFI machine boots without an entry.
// =====================================================================
//

#include <Guid/GlobalVariable.h>
#include <Guid/FileInfo.h>

#define INSTALL_MAX_PARTS  32
#define INSTALL_DIR        L"\\EFI\\HyNIX"
#define INSTALL_FILE       L"\\EFI\\HyNIX\\BOOTX64.EFI"
#define INSTALL_FALLBACK   L"\\EFI\\BOOT\\BOOTX64.EFI"
#define INSTALL_CFGFILE    L"\\EFI\\HyNIX\\HYNIX.CFG"

typedef struct {
  EFI_HANDLE         Handle;
  EFI_FILE_PROTOCOL  *Root;
  UINT64             Size;
  UINT64             Free;
  BOOLEAN            Removable;
  BOOLEAN            ReadOnly;
  BOOLEAN            IsBoot;
  CHAR16             Label[32];
} HYPART;

STATIC HYPART  gParts[INSTALL_MAX_PARTS];
STATIC UINTN   gPartCount = 0;

// gui.inc provides this; the INSTALL command needs it for the list.
STATIC VOID FmtSize(UINT64 Bytes, CHAR16 *Out, UINTN OutBytes);

STATIC
VOID
InstallFreeList(
  VOID
  )
{
  UINTN  I;

  for (I = 0; I < gPartCount; I++) {
    if (gParts[I].Root != NULL) {
      gParts[I].Root->Close(gParts[I].Root);
      gParts[I].Root = NULL;
    }
  }
  gPartCount = 0;
}

//
// Fill gParts with every volume that has a readable file system.
//
STATIC
VOID
InstallScan(
  VOID
  )
{
  EFI_HANDLE  *H = NULL;
  UINTN       N = 0;
  UINTN       I;

  InstallFreeList();

  if (EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &N, &H))) {
    return;
  }

  for (I = 0; I < N && gPartCount < INSTALL_MAX_PARTS; I++) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs = NULL;
    EFI_FILE_PROTOCOL                *Root = NULL;
    EFI_BLOCK_IO_PROTOCOL            *Bio = NULL;
    EFI_FILE_SYSTEM_INFO             *Info = NULL;
    UINTN                            Size = 0;
    HYPART                           *P;

    if (EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs))) {
      continue;
    }
    if (EFI_ERROR(Fs->OpenVolume(Fs, &Root)) || Root == NULL) {
      continue;
    }

    P = &gParts[gPartCount];
    ZeroMem(P, sizeof(*P));
    P->Handle = H[I];
    P->Root = Root;

    if (!EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiBlockIoProtocolGuid, (VOID **)&Bio)) &&
        Bio != NULL && Bio->Media != NULL) {
      P->Removable = Bio->Media->RemovableMedia;
      P->ReadOnly = Bio->Media->ReadOnly;
    }

    if (Root->GetInfo(Root, &gEfiFileSystemInfoGuid, &Size, NULL) == EFI_BUFFER_TOO_SMALL &&
        !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Info))) {
      if (!EFI_ERROR(Root->GetInfo(Root, &gEfiFileSystemInfoGuid, &Size, Info))) {
        P->Size = Info->VolumeSize;
        P->Free = Info->FreeSpace;
        if (Info->ReadOnly) {
          P->ReadOnly = TRUE;
        }
        if (Info->VolumeLabel[0] != L'\0') {
          StrnCpyS(P->Label, sizeof(P->Label) / sizeof(CHAR16), Info->VolumeLabel, 31);
        }
      }
      gBS->FreePool(Info);
    }

    if (P->Label[0] == L'\0') {
      UnicodeSPrint(P->Label, sizeof(P->Label), L"Volume %u", (UINT32)(gPartCount + 1));
    }

    P->IsBoot = (BOOLEAN)(gVolCount > 0 && gCur == 0);

    gPartCount++;
  }

  gBS->FreePool(H);
}

STATIC
EFI_STATUS
InstallMakeDir(
  EFI_FILE_PROTOCOL  *Root,
  CONST CHAR16       *Path
  )
{
  EFI_FILE_PROTOCOL  *Dir = NULL;
  EFI_STATUS         Status;

  Status = Root->Open(Root, &Dir, (CHAR16 *)Path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  if (!EFI_ERROR(Status)) {
    Dir->Close(Dir);
    return EFI_SUCCESS;
  }

  Status = Root->Open(
                   Root,
                   &Dir,
                   (CHAR16 *)Path,
                   EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                   EFI_FILE_DIRECTORY
                   );
  if (!EFI_ERROR(Status)) {
    Dir->Close(Dir);
  }
  return Status;
}

STATIC
EFI_STATUS
InstallWriteFile(
  EFI_FILE_PROTOCOL  *Root,
  CONST CHAR16       *Path,
  VOID               *Data,
  UINTN              Bytes
  )
{
  EFI_FILE_PROTOCOL  *F = NULL;
  EFI_STATUS         Status;
  UINTN              Size;

  Status = Root->Open(Root, &F, (CHAR16 *)Path, EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  if (EFI_ERROR(Status)) {
    return Status;
  }

  // Writing from offset 0 keeps an existing file the same length or shorter.
  Size = Bytes;
  Status = F->Write(F, &Size, Data);
  F->Flush(F);
  F->Close(F);

  if (EFI_ERROR(Status) || Size != Bytes) {
    return EFI_DEVICE_ERROR;
  }
  return EFI_SUCCESS;
}

//
// The running image is already in memory, so the installer never has to
// find its own .EFI file. Copy it to File on the chosen volume.
//
STATIC
EFI_STATUS
InstallCopySelf(
  HYPART        *P,
  CONST CHAR16  *File
  )
{
  EFI_LOADED_IMAGE_PROTOCOL  *Li = NULL;
  EFI_STATUS                 Status;

  if (EFI_ERROR(gBS->HandleProtocol(gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Li))) {
    return EFI_NOT_FOUND;
  }
  if (Li->ImageBase == NULL || Li->ImageSize == 0) {
    return EFI_NOT_FOUND;
  }

  if (P->Free != 0 && P->Free < (UINT64)Li->ImageSize + 65536) {
    return EFI_VOLUME_FULL;
  }

  Status = InstallMakeDir(P->Root, L"\\EFI");
  if (EFI_ERROR(Status) && Status != EFI_ACCESS_DENIED) {
    return Status;
  }
  Status = InstallMakeDir(P->Root, INSTALL_DIR);
  if (EFI_ERROR(Status) && Status != EFI_ACCESS_DENIED) {
    return Status;
  }

  return InstallWriteFile(P->Root, File, Li->ImageBase, (UINTN)Li->ImageSize);
}

//
// USB tethering drivers that must sit next to BOOTX64.EFI.
//
STATIC CONST CHAR16  *gInstallDrivers[] = {
  L"UsbRndis.efi",
  L"UsbCdcEcm.efi",
  L"UsbCdcNcm.efi",
  L"NetworkCommon.efi"
};

//
// Copy one driver from the volume HyNIX booted from to the target volume.
// Same volume: the file is already there, so nothing is done.
//
STATIC
EFI_STATUS
InstallCopyExtra(
  HYPART        *P,
  CONST CHAR16  *Name
  )
{
  EFI_LOADED_IMAGE_PROTOCOL        *Li = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs = NULL;
  EFI_FILE_PROTOCOL                *SrcRoot = NULL;
  EFI_FILE_PROTOCOL                *F = NULL;
  EFI_FILE_INFO                    *Info = NULL;
  UINTN                            InfoSize = 0;
  UINTN                            Size;
  VOID                             *Buf = NULL;
  CHAR16                           Path[96];
  EFI_STATUS                       Status;

  if (EFI_ERROR(gBS->HandleProtocol(gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Li)) || Li == NULL) {
    return EFI_NOT_FOUND;
  }
  if (Li->DeviceHandle == P->Handle) {
    return EFI_SUCCESS;
  }
  if (EFI_ERROR(gBS->HandleProtocol(Li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) || Fs == NULL) {
    return EFI_NOT_FOUND;
  }
  if (EFI_ERROR(Fs->OpenVolume(Fs, &SrcRoot))) {
    return EFI_NOT_FOUND;
  }

  UnicodeSPrint(Path, sizeof(Path), INSTALL_DIR L"%s", Name);
  Status = SrcRoot->Open(SrcRoot, &F, Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR(Status)) {
    SrcRoot->Close(SrcRoot);
    return Status;
  }

  Status = F->GetInfo(F, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL &&
      !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, InfoSize, (VOID **)&Info))) {
    Status = F->GetInfo(F, &gEfiFileInfoGuid, &InfoSize, Info);
  } else {
    Status = EFI_DEVICE_ERROR;
  }

  if (!EFI_ERROR(Status) &&
      !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, (UINTN)Info->FileSize + 1, &Buf))) {
    Size = (UINTN)Info->FileSize;
    Status = F->Read(F, &Size, Buf);
    if (!EFI_ERROR(Status) && Size == (UINTN)Info->FileSize) {
      Status = InstallWriteFile(P->Root, Path, Buf, Size);
    } else {
      Status = EFI_DEVICE_ERROR;
    }
  } else {
    Status = EFI_OUT_OF_RESOURCES;
  }

  if (Buf != NULL) {
    gBS->FreePool(Buf);
  }
  if (Info != NULL) {
    gBS->FreePool(Info);
  }
  F->Close(F);
  SrcRoot->Close(SrcRoot);
  return Status;
}

//
// Add Boot#### / BootOrder. Returns TRUE when the entry was written.
// The entry goes at the end of the order: the firmware keeps its current
// default, and the user can pick HyNIX from the boot menu (F12 / F9).
//
STATIC
BOOLEAN
InstallAddBootEntry(
  HYPART        *P,
  CONST CHAR16  *Description,
  CHAR16        *Why,
  UINTN         WhyBytes
  )
{
  EFI_DEVICE_PATH_PROTOCOL  *Dp = NULL;
  EFI_DEVICE_PATH_PROTOCOL  *FileDp = NULL;
  UINT16                    *Order = NULL;
  UINTN                     OrderBytes = 0;
  UINT16                    Slot = 0xFFFF;
  UINT16                    I;
  UINT8                     *Entry = NULL;
  UINTN                     EntrySize;
  UINTN                     DescBytes;
  EFI_STATUS                Status;
  BOOLEAN                   Ok = FALSE;

  FileDp = FileDevicePath(P->Handle, (CHAR16 *)INSTALL_FILE);
  if (FileDp == NULL) {
    UnicodeSPrint(Why, WhyBytes, L"no device path for this disk");
    return FALSE;
  }
  Dp = FileDp;

  DescBytes = (StrLen(Description) + 1) * sizeof(CHAR16);
  EntrySize = sizeof(UINT32) + sizeof(UINT16) + DescBytes + GetDevicePathSize(Dp);
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, EntrySize, (VOID **)&Entry))) {
    gBS->FreePool(Dp);
    return FALSE;
  }
  ZeroMem(Entry, EntrySize);
  *(UINT32 *)Entry = 0x00000001;                     // LOAD_OPTION_ACTIVE
  *(UINT16 *)(Entry + 4) = (UINT16)GetDevicePathSize(Dp);
  CopyMem(Entry + 6, Description, DescBytes);
  CopyMem(Entry + 6 + DescBytes, Dp, GetDevicePathSize(Dp));

  Status = gRT->GetVariable(L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderBytes, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL) {
    if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, OrderBytes, (VOID **)&Order))) {
      OrderBytes = 0;
    } else if (EFI_ERROR(gRT->GetVariable(L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderBytes, Order))) {
      OrderBytes = 0;
    }
  }

  for (I = 0; I < 0x100; I++) {
    CHAR16  Name[9];
    UINTN   VarSize = 0;

    UnicodeSPrint(Name, sizeof(Name), L"Boot%04x", (UINT32)I);
    //
    // DataSize must be valid: the firmware rejects a NULL size even for
    // a missing variable, which made every slot look taken.
    //
    if (gRT->GetVariable(Name, &gEfiGlobalVariableGuid, NULL, &VarSize, NULL) == EFI_NOT_FOUND) {
      Slot = I;
      break;
    }
  }
  if (Slot == 0xFFFF) {
    UnicodeSPrint(Why, WhyBytes, L"no free Boot#### slot");
    gBS->FreePool(Entry);
    gBS->FreePool(Dp);
    if (Order != NULL) {
      gBS->FreePool(Order);
    }
    return FALSE;
  }

  {
    CHAR16  Name[9];

    UnicodeSPrint(Name, sizeof(Name), L"Boot%04x", (UINT32)Slot);
    Status = gRT->SetVariable(Name, &gEfiGlobalVariableGuid,
                              EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
                              EntrySize, Entry);
    if (!EFI_ERROR(Status)) {
      UINT16  *NewOrder;
      UINTN   NewBytes = OrderBytes + sizeof(UINT16);

      if (!EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, NewBytes, (VOID **)&NewOrder))) {
        if (Order != NULL && OrderBytes > 0) {
          CopyMem(NewOrder, Order, OrderBytes);
        }
        NewOrder[OrderBytes / sizeof(UINT16)] = Slot;
        Status = gRT->SetVariable(L"BootOrder", &gEfiGlobalVariableGuid,
                                  EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
                                  NewBytes, NewOrder);
        gBS->FreePool(NewOrder);
        if (EFI_ERROR(Status)) {
          UnicodeSPrint(Why, WhyBytes, L"BootOrder write failed (%r)", Status);
        } else {
          Ok = TRUE;
        }
      } else {
        UnicodeSPrint(Why, WhyBytes, L"out of memory for BootOrder");
      }
    } else {
      UnicodeSPrint(Why, WhyBytes, L"Boot%04x write failed (%r)", (UINT32)Slot, Status);
    }
  }

  gBS->FreePool(Entry);
  gBS->FreePool(Dp);
  if (Order != NULL) {
    gBS->FreePool(Order);
  }
  return Ok;
}

//
// Install to partition Index (0 based). BootEntry adds the UEFI entry.
//
STATIC
EFI_STATUS
InstallToPartition(
  UINTN   Index,
  BOOLEAN BootEntry,
  BOOLEAN *EntryDone,
  CHAR16  *Msg,
  UINTN   MsgBytes
  )
{
  HYPART      *P;
  EFI_STATUS  Status;

  if (EntryDone != NULL) {
    *EntryDone = FALSE;
  }

  if (Index >= gPartCount) {
    UnicodeSPrint(Msg, MsgBytes, L"No such partition");
    return EFI_NOT_FOUND;
  }

  P = &gParts[Index];
  if (P->ReadOnly) {
    UnicodeSPrint(Msg, MsgBytes, L"%s is read only", P->Label);
    return EFI_WRITE_PROTECTED;
  }

  Status = InstallCopySelf(P, INSTALL_FILE);
  if (EFI_ERROR(Status)) {
    UnicodeSPrint(Msg, MsgBytes, L"Copy failed (%r)", Status);
    return Status;
  }

  //
  // USB tethering drivers, so the copy also has network on a phone link.
  // They are optional: a missing file only means no USB tethering.
  //
  {
    UINTN  D;

    for (D = 0; D < sizeof(gInstallDrivers) / sizeof(gInstallDrivers[0]); D++) {
      InstallCopyExtra(P, gInstallDrivers[D]);
    }
  }

  //
  // A USB stick or other removable volume also gets the fallback path,
  // so the firmware can boot it without a boot entry.
  //
  if (P->Removable) {
    // An existing directory returns an error on some firmware; ignore it.
    InstallMakeDir(P->Root, L"\\EFI\\BOOT");
    InstallCopySelf(P, INSTALL_FALLBACK);
  }

  if (BootEntry) {
    CHAR16   Why[80];
    BOOLEAN  Done;

    StrCpyS(Why, 40, L"unknown error");
    Done = InstallAddBootEntry(P, L"HyNIX", Why, sizeof(Why));

    if (EntryDone != NULL) {
      *EntryDone = Done;
    }
    if (Done) {
      UnicodeSPrint(Msg, MsgBytes, L"Installed to %s with a UEFI boot entry", P->Label);
    } else {
      UnicodeSPrint(Msg, MsgBytes, L"Installed to %s, boot entry failed: %s", P->Label, Why);
    }
  } else {
    UnicodeSPrint(Msg, MsgBytes, L"Installed to %s", P->Label);
  }

  return EFI_SUCCESS;
}

STATIC
VOID
InstallShowParts(
  VOID
  )
{
  UINTN   I;
  CHAR16  Tmp[40];

  InstallScan();

  Print(L"\r\nHyNIX install targets\r\n");
  Print(L"--------------------\r\n");
  if (gPartCount == 0) {
    Print(L"  No file system found. Nothing can be installed.\r\n\r\n");
    return;
  }

  for (I = 0; I < gPartCount; I++) {
    FmtSize(gParts[I].Size, Tmp, sizeof(Tmp));
    Print(L"  %u) %-20s %s", (UINT32)(I + 1), gParts[I].Label, Tmp);
    FmtSize(gParts[I].Free, Tmp, sizeof(Tmp));
    Print(L" free %s%s%s\r\n", Tmp,
          gParts[I].Removable ? L"  [USB]" : L"",
          gParts[I].ReadOnly ? L"  [read only]" : L"");
  }
  Print(L"\r\nHyNIX never formats a drive and never deletes files.\r\n");
  Print(L"It only copies about 1 MB of files to the partition you choose.\r\n\r\n");
}

//
// INSTALL command.
//
STATIC
VOID
CmdInstall(
  CHAR16  *Args
  )
{
  CHAR16      Tok[32];
  CHAR16      *C = Args;
  UINTN       Index;
  CHAR16      Msg[96];
  EFI_STATUS  Status;
  BOOLEAN     Entry;
  UINTN       N = 0;

  InstallShowParts();

  if (gPartCount == 0) {
    return;
  }

  if (NextToken(&C, Tok, 32)) {
    UINTN  I;
    UINTN  Num = 0;

    for (I = 0; Tok[I] >= L'0' && Tok[I] <= L'9'; I++) {
      Num = Num * 10 + (UINTN)(Tok[I] - L'0');
    }
    if (I == 0 || Num == 0) {
      Print(L"Usage: INSTALL [partition number] [entry]\r\n");
      return;
    }
    N = Num - 1;
  } else {
    Print(L"Partition number to install to (1-%u, Enter = cancel): ", (UINT32)gPartCount);
    ReadCommandLine(Tok, 32);
    for (Index = 0; Tok[Index] >= L'0' && Tok[Index] <= L'9'; Index++) {
      N = N * 10 + (UINTN)(Tok[Index] - L'0');
    }
    if (Index == 0 || N == 0) {
      Print(L"canceled\r\n");
      return;
    }
    N--;
  }

  if (N >= gPartCount) {
    Print(L"No such partition.\r\n");
    return;
  }

  Entry = gParts[N].Removable ? FALSE : TRUE;
  Print(L"\r\nCopy HyNIX to %s?  This only adds files; it does not format.\r\n", gParts[N].Label);
  Print(L"Type Y to continue: ");
  {
    EFI_INPUT_KEY  Key;

    if (EFI_ERROR(NextKey(&Key)) || (Key.UnicodeChar != L'y' && Key.UnicodeChar != L'Y')) {
      Print(L"canceled\r\n");
      return;
    }
    Print(L"\r\n");
  }

  Status = InstallToPartition(N, Entry, &Entry, Msg, sizeof(Msg));
  Print(L"%s\r\n", Msg);
  if (EFI_ERROR(Status)) {
    return;
  }

  Print(L"\r\nDone. Restart the computer and choose HyNIX in the firmware boot menu\r\n");
  Print(L"(usually F12 or F9 at power on).\r\n");
}
