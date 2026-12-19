//
// =====================================================================
//  HyNIX Windows subsystem layer
//
//  This file is the first stage of the Windows layer.  It is a real
//  part of HyNIX, next to the shell and the desktop:
//
//    Stage 1 (this file, user programs)
//      - PE64 loader: reads a 64-bit Windows .EXE from the HyNIX file
//        system, copies its sections into memory, applies base
//        relocations and binds its imports to the HyNIX API shim.
//      - A small kernel32 shim: console output, file open/read/write/
//        close, process exit, heap memory, string helpers and timing.
//      - A process state block (gWin) with the image, heap and handles.
//
//    Stage 1b (this file)
//      - More kernel32 calls, a small C run-time (msvcrt.dll /
//        ucrtbase.dll) and a small user32/gdi32 set.
//      - CreateThread: runs the thread function directly and returns
//        its exit code (one thread at a time, no preemption).
//      - TLS (TlsAlloc/Get/Set/Free) and a small TEB/PEB with a GS base.
//      - WINDRV: loads a kernel driver (.SYS) image and checks its
//        imports (kernel-mode start is stage 2, see WINDRV.DESIGN).
//
//    Stage 2 (later, kernel-mode layer for drivers)
//      - A second shim below this one for ntoskrnl/HAL calls (memory
//        mapping, interrupts, PCI, I/O ports, timers) and a driver
//        loader that runs a .SYS image in kernel mode.  The PE loader
//        and the import resolver here are written so they can be
//        reused by that stage with a different import table.
//
//  Usage:  WINRUN <file.exe> [arguments]
//          WINDRV <file.sys>
// =====================================================================
//

#define WIN_MAX_FILES      16
#define WIN_HEAP_SIZE      (4 * 1024 * 1024)
#define WIN_INVALID_HANDLE 0xFFFFFFFFFFFFFFFFULL

//
// PE/COFF structures (minimal, 64-bit image only).
//
typedef struct {
  UINT16  e_magic;
  UINT8   Pad[58];
  UINT32  e_lfanew;
} W_DOS_HEADER;

typedef struct {
  UINT16  Machine;
  UINT16  NumberOfSections;
  UINT32  TimeDateStamp;
  UINT32  PointerToSymbolTable;
  UINT32  NumberOfSymbols;
  UINT16  SizeOfOptionalHeader;
  UINT16  Characteristics;
} W_FILE_HEADER;

typedef struct {
  UINT32  VirtualAddress;
  UINT32  Size;
} W_DATA_DIRECTORY;

typedef struct {
  UINT16            Magic;
  UINT8             MajorLinkerVersion;
  UINT8             MinorLinkerVersion;
  UINT32            SizeOfCode;
  UINT32            SizeOfInitializedData;
  UINT32            SizeOfUninitializedData;
  UINT32            AddressOfEntryPoint;
  UINT32            BaseOfCode;
  UINT64            ImageBase;
  UINT32            SectionAlignment;
  UINT32            FileAlignment;
  UINT16            MajorOperatingSystemVersion;
  UINT16            MinorOperatingSystemVersion;
  UINT16            MajorImageVersion;
  UINT16            MinorImageVersion;
  UINT16            MajorSubsystemVersion;
  UINT16            MinorSubsystemVersion;
  UINT32            Win32VersionValue;
  UINT32            SizeOfImage;
  UINT32            SizeOfHeaders;
  UINT32            CheckSum;
  UINT16            Subsystem;
  UINT16            DllCharacteristics;
  UINT64            SizeOfStackReserve;
  UINT64            SizeOfStackCommit;
  UINT64            SizeOfHeapReserve;
  UINT64            SizeOfHeapCommit;
  UINT32            LoaderFlags;
  UINT32            NumberOfRvaAndSizes;
  W_DATA_DIRECTORY  DataDirectory[16];
} W_OPTIONAL_HEADER64;

typedef struct {
  UINT8   Name[8];
  UINT32  VirtualSize;
  UINT32  VirtualAddress;
  UINT32  SizeOfRawData;
  UINT32  PointerToRawData;
  UINT32  PointerToRelocations;
  UINT32  PointerToLinenumbers;
  UINT16  NumberOfRelocations;
  UINT16  NumberOfLinenumbers;
  UINT32  Characteristics;
} W_SECTION_HEADER;

typedef struct {
  UINT32  OriginalFirstThunk;
  UINT32  TimeDateStamp;
  UINT32  ForwarderChain;
  UINT32  Name;
  UINT32  FirstThunk;
} W_IMPORT_DESCRIPTOR;

//
// Process and handle state.
//
typedef struct {
  EFI_FILE_PROTOCOL  *File;
  BOOLEAN            Used;
} WIN_FILE;

typedef struct {
  BOOLEAN   Active;
  BOOLEAN   Exited;
  INT32     ExitCode;
  UINT32    LastError;
  UINT64    ImageBase;
  UINT8     *Heap;
  UINTN     HeapSize;
  UINTN     HeapUsed;
  WIN_FILE  Files[WIN_MAX_FILES];
  CHAR8     CmdLine[300];
  // Threads, TLS and the TEB/PEB used by the GS segment.
  UINT64    ThreadExitCode;
  UINT64    Tls[64];
  BOOLEAN   TlsUsed[64];
  UINT64    TebBase;
  UINT64    OldGsBase;
  // A minimal window and message state for user32.dll.
  UINT64    WndProc;
  UINT64    Hwnd;
  BOOLEAN   WndPainted;
  BOOLEAN   WndQuit;
  UINT64    WndTitle;
} WIN_STATE;

STATIC WIN_STATE  gWin;

//
// ---- console ----
//
STATIC
VOID
WinConsoleWrite(
  CONST CHAR8  *Buf,
  UINT32       N,
  UINT32       *Written
  )
{
  CHAR16  W[129];
  UINT32  I;
  UINTN   O = 0;
  CHAR8   Prev = '\r';

  if (Written != NULL) {
    *Written = 0;
  }
  if (Buf == NULL) {
    return;
  }

  for (I = 0; I < N; I++) {
    CHAR8  C = Buf[I];

    if (C == '\n' && Prev != '\r') {
      W[O++] = L'\r';
    }
    W[O++] = (CHAR16)(UINT8)C;
    Prev = C;

    if (O >= 126) {
      W[O] = L'\0';
      gST->ConOut->OutputString(gST->ConOut, W);
      O = 0;
    }
  }

  if (O > 0) {
    W[O] = L'\0';
    gST->ConOut->OutputString(gST->ConOut, W);
  }

  if (Written != NULL) {
    *Written = N;
  }
}

//
// ---- file handles ----
//
STATIC
BOOLEAN
WinIsStdHandle(
  UINT64  Handle,
  INT32   Which
  )
{
  return (BOOLEAN)(Handle == (UINT64)(INT64)Which);
}

STATIC
WIN_FILE *
WinGetFile(
  UINT64  Handle
  )
{
  UINTN  Index;

  if (Handle == 0 || Handle == WIN_INVALID_HANDLE || Handle > WIN_MAX_FILES) {
    return NULL;
  }
  Index = (UINTN)Handle - 1;
  if (!gWin.Files[Index].Used) {
    return NULL;
  }
  return &gWin.Files[Index];
}

STATIC
BOOLEAN
WinPathToWide(
  CONST CHAR8  *Path,
  CHAR16       *Out,
  UINTN        OutChars
  )
{
  UINTN  I = 0;

  if (Path == NULL || OutChars < 2) {
    return FALSE;
  }
  while (Path[I] != 0 && I + 1 < OutChars) {
    CHAR16  C = (CHAR16)(UINT8)Path[I];
    if (C == L'/') {
      C = L'\\';
    }
    Out[I] = C;
    I++;
  }
  Out[I] = L'\0';
  return (BOOLEAN)(I > 0);
}

STATIC
UINT64
WinCreateFileA(
  CONST CHAR8  *Path,
  UINT32       Access,
  UINT32       Share,
  VOID         *Security,
  UINT32       Disposition,
  UINT32       Flags,
  UINT64       Template
  )
{
  CHAR16             Wide[MAX_PATH];
  EFI_FILE_PROTOCOL  *F = NULL;
  EFI_STATUS         Status;
  UINTN              Index;
  BOOLEAN            WantRead;
  BOOLEAN            WantWrite;
  UINT64             Mode;

  UNREFERENCED_PARAMETER(Share);
  UNREFERENCED_PARAMETER(Security);
  UNREFERENCED_PARAMETER(Flags);
  UNREFERENCED_PARAMETER(Template);

  gWin.LastError = 2;                             // ERROR_FILE_NOT_FOUND

  if (!WinPathToWide(Path, Wide, MAX_PATH)) {
    gWin.LastError = 3;                           // ERROR_PATH_NOT_FOUND
    return WIN_INVALID_HANDLE;
  }

  WantRead = (BOOLEAN)((Access & 0x80000000U) != 0 || (Access & 0x00000001U) != 0);
  WantWrite = (BOOLEAN)((Access & 0x40000000U) != 0 || (Access & 0x00000002U) != 0);
  if (!WantRead && !WantWrite) {
    WantRead = TRUE;
  }

  // CREATE_ALWAYS (2) and TRUNCATE_EXISTING (5) start with a fresh file.
  if (Disposition == 2 || Disposition == 5) {
    if (!EFI_ERROR(OpenPath(Wide, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0, &F))) {
      if (IsDir(F)) {
        F->Close(F);
        gWin.LastError = 5;                       // ERROR_ACCESS_DENIED
        return WIN_INVALID_HANDLE;
      }
      F->Delete(F);
    }
    if (Disposition == 5) {
      gWin.LastError = 2;
      return WIN_INVALID_HANDLE;
    }
  }

  Mode = 0;
  if (WantWrite) {
    Mode = EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE;
    if (Disposition == 1 || Disposition == 2 || Disposition == 4) {
      Mode |= EFI_FILE_MODE_CREATE;
    }
  } else {
    Mode = EFI_FILE_MODE_READ;
  }

  if (Disposition == 1) {                         // CREATE_NEW: must not exist
    if (!EFI_ERROR(OpenPath(Wide, EFI_FILE_MODE_READ, 0, &F))) {
      F->Close(F);
      gWin.LastError = 80;                        // ERROR_FILE_EXISTS
      return WIN_INVALID_HANDLE;
    }
  }

  Status = OpenPath(Wide, Mode, 0, &F);
  if (EFI_ERROR(Status)) {
    return WIN_INVALID_HANDLE;
  }
  if (IsDir(F)) {
    F->Close(F);
    gWin.LastError = 5;
    return WIN_INVALID_HANDLE;
  }

  for (Index = 0; Index < WIN_MAX_FILES; Index++) {
    if (!gWin.Files[Index].Used) {
      gWin.Files[Index].Used = TRUE;
      gWin.Files[Index].File = F;
      gWin.LastError = 0;
      return (UINT64)(Index + 1);
    }
  }

  F->Close(F);
  gWin.LastError = 4;                             // ERROR_TOO_MANY_OPEN_FILES
  return WIN_INVALID_HANDLE;
}

STATIC
UINT32
WinWriteFile(
  UINT64       Handle,
  CONST VOID   *Buf,
  UINT32       N,
  UINT32       *Written,
  VOID         *Overlapped
  )
{
  WIN_FILE  *F;
  UINTN     Size;

  UNREFERENCED_PARAMETER(Overlapped);

  if (Written != NULL) {
    *Written = 0;
  }

  if (WinIsStdHandle(Handle, -11) || WinIsStdHandle(Handle, -12)) {
    WinConsoleWrite((CONST CHAR8 *)Buf, N, Written);
    return 1;
  }
  if (WinIsStdHandle(Handle, -10)) {
    gWin.LastError = 6;
    return 0;
  }

  F = WinGetFile(Handle);
  if (F == NULL) {
    gWin.LastError = 6;                           // ERROR_INVALID_HANDLE
    return 0;
  }

  Size = N;
  if (EFI_ERROR(F->File->Write(F->File, &Size, (VOID *)Buf))) {
    return 0;
  }
  if (Written != NULL) {
    *Written = (UINT32)Size;
  }
  F->File->Flush(F->File);
  return 1;
}

STATIC
UINT32
WinReadFile(
  UINT64   Handle,
  VOID     *Buf,
  UINT32   N,
  UINT32   *Read,
  VOID     *Overlapped
  )
{
  WIN_FILE  *F;
  UINTN     Size;

  UNREFERENCED_PARAMETER(Overlapped);

  if (Read != NULL) {
    *Read = 0;
  }

  F = WinGetFile(Handle);
  if (F == NULL) {
    gWin.LastError = 6;
    return 0;
  }

  Size = N;
  if (EFI_ERROR(F->File->Read(F->File, &Size, Buf))) {
    return 0;
  }
  if (Read != NULL) {
    *Read = (UINT32)Size;
  }
  gWin.LastError = 0;
  return 1;
}

STATIC
UINT32
WinCloseHandle(
  UINT64  Handle
  )
{
  WIN_FILE  *F;

  if (WinIsStdHandle(Handle, -10) || WinIsStdHandle(Handle, -11) || WinIsStdHandle(Handle, -12)) {
    return 1;
  }
  if (Handle == 0x1001) {
    return 1;                                     // thread handle
  }

  F = WinGetFile(Handle);
  if (F == NULL) {
    gWin.LastError = 6;
    return 0;
  }
  F->File->Close(F->File);
  F->File = NULL;
  F->Used = FALSE;
  return 1;
}

STATIC
UINT32
WinSetFilePointer(
  UINT64   Handle,
  INT32    Distance,
  INT32    *High,
  UINT32   Method
  )
{
  WIN_FILE  *F;
  UINT64    Pos;
  UINT64    NewPos;

  F = WinGetFile(Handle);
  if (F == NULL) {
    gWin.LastError = 6;
    return 0xFFFFFFFFU;
  }

  Pos = 0;
  F->File->GetPosition(F->File, &Pos);

  if (Method == 0) {
    NewPos = ((UINT64)(UINT32)Distance) | ((High != NULL ? (UINT64)(UINT32)*High : 0) << 32);
  } else if (Method == 1) {
    NewPos = Pos + (UINT64)(INT64)Distance;
  } else {
    UINT64  End = 0;
    F->File->GetPosition(F->File, &End);
    // GetPosition is the current position; use file size for the end.
    {
      EFI_FILE_INFO  *Info = GetFileInfo(F->File);
      if (Info != NULL) {
        End = Info->FileSize;
        gBS->FreePool(Info);
      }
    }
    NewPos = End + (UINT64)(INT64)Distance;
  }

  if (EFI_ERROR(F->File->SetPosition(F->File, NewPos))) {
    return 0xFFFFFFFFU;
  }
  if (High != NULL) {
    *High = (INT32)(NewPos >> 32);
  }
  return (UINT32)NewPos;
}

STATIC
UINT32
WinGetFileSize(
  UINT64  Handle,
  UINT32  *High
  )
{
  WIN_FILE      *F;
  EFI_FILE_INFO *Info;

  if (High != NULL) {
    *High = 0;
  }
  F = WinGetFile(Handle);
  if (F == NULL) {
    gWin.LastError = 6;
    return 0xFFFFFFFFU;
  }
  Info = GetFileInfo(F->File);
  if (Info == NULL) {
    return 0xFFFFFFFFU;
  }
  if (High != NULL) {
    *High = (UINT32)(Info->FileSize >> 32);
  }
  {
    UINT32  Low = (UINT32)Info->FileSize;
    gBS->FreePool(Info);
    return Low;
  }
}

//
// ---- heap and virtual memory ----
//
STATIC
VOID *
WinHeapAlloc(
  UINT64  Heap,
  UINT32  Flags,
  UINTN   Size
  )
{
  UINTN  Aligned = (Size + 15) & ~((UINTN)15);
  VOID   *P;

  UNREFERENCED_PARAMETER(Heap);

  if (Aligned == 0) {
    Aligned = 16;
  }
  if (!gWin.Active || gWin.Heap == NULL || gWin.HeapUsed + Aligned > gWin.HeapSize) {
    gWin.LastError = 8;                           // ERROR_NOT_ENOUGH_MEMORY
    return NULL;
  }
  P = gWin.Heap + gWin.HeapUsed;
  gWin.HeapUsed += Aligned;
  if ((Flags & 8) != 0) {                         // HEAP_ZERO_MEMORY
    ZeroMem(P, Aligned);
  }
  return P;
}

STATIC
UINT32
WinHeapFree(
  UINT64  Heap,
  UINT32  Flags,
  VOID    *Mem
  )
{
  UNREFERENCED_PARAMETER(Heap);
  UNREFERENCED_PARAMETER(Flags);
  UNREFERENCED_PARAMETER(Mem);
  return 1;                                       // bump heap: nothing to free
}

STATIC
VOID *
WinVirtualAlloc(
  VOID    *Address,
  UINTN   Size,
  UINT32  Type,
  UINT32  Protect
  )
{
  UNREFERENCED_PARAMETER(Address);
  UNREFERENCED_PARAMETER(Type);
  UNREFERENCED_PARAMETER(Protect);
  return WinHeapAlloc(1, 8, Size);
}

STATIC
UINT32
WinVirtualFree(
  VOID    *Address,
  UINTN   Size,
  UINT32  Type
  )
{
  UNREFERENCED_PARAMETER(Address);
  UNREFERENCED_PARAMETER(Size);
  UNREFERENCED_PARAMETER(Type);
  return 1;
}

//
// ---- string helpers ----
//
STATIC
UINT32
WinLstrLenA(
  CONST CHAR8  *S
  )
{
  UINT32  N = 0;

  if (S == NULL) {
    return 0;
  }
  while (S[N] != 0) {
    N++;
  }
  return N;
}

STATIC
CHAR8 *
WinLstrCpyA(
  CHAR8        *Dst,
  CONST CHAR8  *Src
  )
{
  UINT32  I = 0;

  if (Dst == NULL) {
    return NULL;
  }
  if (Src != NULL) {
    while (Src[I] != 0) {
      Dst[I] = Src[I];
      I++;
    }
  }
  Dst[I] = 0;
  return Dst;
}

STATIC
CHAR8 *
WinLstrCpyNA(
  CHAR8        *Dst,
  CONST CHAR8  *Src,
  INT32        Max
  )
{
  INT32  I = 0;

  if (Dst == NULL || Max <= 0) {
    return Dst;
  }
  if (Src != NULL) {
    while (I < Max - 1 && Src[I] != 0) {
      Dst[I] = Src[I];
      I++;
    }
  }
  Dst[I] = 0;
  return Dst;
}

STATIC
CHAR8 *
WinLstrCatA(
  CHAR8        *Dst,
  CONST CHAR8  *Src
  )
{
  UINT32  N;

  if (Dst == NULL) {
    return NULL;
  }
  N = WinLstrLenA(Dst);
  if (Src != NULL) {
    WinLstrCpyA(Dst + N, Src);
  }
  return Dst;
}

STATIC
INT32
WinLstrCmpA(
  CONST CHAR8  *A,
  CONST CHAR8  *B
  )
{
  UINT32  I = 0;

  if (A == NULL || B == NULL) {
    return (A == B) ? 0 : (A == NULL ? -1 : 1);
  }
  for (;;) {
    if (A[I] != B[I]) {
      return (INT32)(UINT8)A[I] - (INT32)(UINT8)B[I];
    }
    if (A[I] == 0) {
      return 0;
    }
    I++;
  }
}

STATIC
CHAR8
WinLoA(
  CHAR8  C
  )
{
  if (C >= 'A' && C <= 'Z') {
    return (CHAR8)(C - 'A' + 'a');
  }
  return C;
}

STATIC
INT32
WinLstrCmpIA(
  CONST CHAR8  *A,
  CONST CHAR8  *B
  )
{
  UINT32  I = 0;

  if (A == NULL || B == NULL) {
    return (A == B) ? 0 : (A == NULL ? -1 : 1);
  }
  for (;;) {
    CHAR8  Ca = WinLoA(A[I]);
    CHAR8  Cb = WinLoA(B[I]);

    if (Ca != Cb) {
      return (INT32)(UINT8)Ca - (INT32)(UINT8)Cb;
    }
    if (Ca == 0) {
      return 0;
    }
    I++;
  }
}

//
// ---- timing ----
//
STATIC
UINT64
WinMonotonic(VOID)
{
  UINT64  C = 0;

  if (EFI_ERROR(gBS->GetNextMonotonicCount(&C))) {
    return 0;
  }
  return C;
}

STATIC
UINT32
WinGetTickCount(VOID)
{
  return (UINT32)(WinMonotonic() / 10000ULL);
}

STATIC
UINT64
WinGetTickCount64(VOID)
{
  return WinMonotonic() / 10000ULL;
}

STATIC
UINT32
WinQueryPerformanceCounter(
  UINT64  *Counter
  )
{
  if (Counter != NULL) {
    *Counter = WinMonotonic();
  }
  return 1;
}

STATIC
UINT32
WinQueryPerformanceFrequency(
  UINT64  *Frequency
  )
{
  if (Frequency != NULL) {
    *Frequency = 10000000ULL;
  }
  return 1;
}

STATIC
VOID
WinSleep(
  UINT32  Milliseconds
  )
{
  gBS->Stall(Milliseconds * 1000U);
}

STATIC
UINT64
WinDaysFromCivil(
  UINT32  Y,
  UINT32  M,
  UINT32  D
  )
{
  UINT32  Era;
  UINT32  Yoe;
  UINT32  Doy;
  UINT32  Doe;

  Y -= (M <= 2) ? 1 : 0;
  Era = Y / 400;
  Yoe = Y - Era * 400;
  Doy = (153 * (M + (M > 2 ? (UINT32)-3 : 9)) + 2) / 5 + D - 1;
  Doe = Yoe * 365 + Yoe / 4 - Yoe / 100 + Doy;
  return (UINT64)Era * 146097ULL + Doe - 719468ULL;
}

STATIC
VOID
WinGetSystemTimeAsFileTime(
  UINT64  *FileTime
  )
{
  EFI_TIME  Tm;
  UINT64    Days;
  UINT64    Secs;

  if (FileTime == NULL) {
    return;
  }
  ZeroMem(&Tm, sizeof(Tm));
  gRT->GetTime(&Tm, NULL);
  Days = WinDaysFromCivil(Tm.Year, Tm.Month, Tm.Day);
  Secs = Days * 86400ULL + (UINT64)Tm.Hour * 3600ULL + (UINT64)Tm.Minute * 60ULL + Tm.Second;
  *FileTime = Secs * 10000000ULL + 116444736000000000ULL;
}

//
// ---- process API ----
//
STATIC
UINT64
WinGetStdHandle(
  INT32  Which
  )
{
  return (UINT64)(INT64)Which;
}

STATIC
UINT64
WinGetProcessHeap(VOID)
{
  return 1;
}

STATIC
VOID
WinExitProcess(
  UINT32  Code
  )
{
  gWin.ExitCode = (INT32)Code;
  gWin.Exited = TRUE;
}

STATIC
UINT32
WinGetLastError(VOID)
{
  return gWin.LastError;
}

STATIC
VOID
WinSetLastError(
  UINT32  Error
  )
{
  gWin.LastError = Error;
}

STATIC
CONST CHAR8 *
WinGetCommandLineA(VOID)
{
  return gWin.CmdLine;
}

STATIC
UINT64
WinGetModuleHandleA(
  CONST CHAR8  *Name
  )
{
  if (Name == NULL) {
    return gWin.ImageBase;
  }
  if (WinLstrCmpIA(Name, "kernel32.dll") == 0 || WinLstrCmpIA(Name, "kernelbase.dll") == 0) {
    return gWin.ImageBase;
  }
  return 0;
}

STATIC
UINT32
WinGetFileType(
  UINT64  Handle
  )
{
  if (WinIsStdHandle(Handle, -10) || WinIsStdHandle(Handle, -11) || WinIsStdHandle(Handle, -12)) {
    return 2;                                     // FILE_TYPE_CHAR
  }
  if (WinGetFile(Handle) != NULL) {
    return 1;                                     // FILE_TYPE_DISK
  }
  return 0;                                       // FILE_TYPE_UNKNOWN
}

//
// ---- more kernel32 calls ----
//
STATIC UINT32
WinGetConsoleMode(
  UINT64  Handle,
  UINT32  *Mode
  )
{
  UNREFERENCED_PARAMETER(Handle);
  if (Mode != NULL) {
    *Mode = 0;
  }
  return 1;
}

STATIC UINT32
WinSetConsoleMode(
  UINT64  Handle,
  UINT32  Mode
  )
{
  UNREFERENCED_PARAMETER(Handle);
  UNREFERENCED_PARAMETER(Mode);
  return 1;
}

STATIC UINT32
WinFlushFileBuffers(
  UINT64  Handle
  )
{
  WIN_FILE  *F = WinGetFile(Handle);

  if (F != NULL) {
    F->File->Flush(F->File);
    return 1;
  }
  return (UINT32)WinIsStdHandle(Handle, -11);
}

STATIC UINT32
WinSetConsoleTitleA(
  CONST CHAR8  *Title
  )
{
  UNREFERENCED_PARAMETER(Title);
  return 1;
}

STATIC VOID
WinOutputDebugStringA(
  CONST CHAR8  *Text
  )
{
  UNREFERENCED_PARAMETER(Text);
}

STATIC INT32
WinMultiByteToWideChar(
  UINT32       CodePage,
  UINT32       Flags,
  CONST CHAR8  *Src,
  INT32        SrcLen,
  CHAR16       *Dst,
  INT32        DstLen
  )
{
  INT32  I;
  INT32  N = 0;

  UNREFERENCED_PARAMETER(CodePage);
  UNREFERENCED_PARAMETER(Flags);
  if (Src == NULL) {
    return 0;
  }
  if (SrcLen < 0) {
    SrcLen = (INT32)WinLstrLenA(Src) + 1;
  }
  for (I = 0; I < SrcLen; I++) {
    if (Dst != NULL && N < DstLen) {
      Dst[N] = (CHAR16)(UINT8)Src[I];
    }
    N++;
  }
  return N;
}

STATIC INT32
WinWideCharToMultiByte(
  UINT32        CodePage,
  UINT32        Flags,
  CONST CHAR16  *Src,
  INT32         SrcLen,
  CHAR8         *Dst,
  INT32         DstLen,
  CONST CHAR8   *Default,
  UINT32        *UsedDefault
  )
{
  INT32  I;
  INT32  N = 0;

  UNREFERENCED_PARAMETER(CodePage);
  UNREFERENCED_PARAMETER(Flags);
  UNREFERENCED_PARAMETER(Default);
  if (UsedDefault != NULL) {
    *UsedDefault = 0;
  }
  if (Src == NULL) {
    return 0;
  }
  if (SrcLen < 0) {
    SrcLen = (INT32)StrLen(Src) + 1;
  }
  for (I = 0; I < SrcLen; I++) {
    if (Dst != NULL && N < DstLen) {
      Dst[N] = (CHAR8)(UINT8)Src[I];
    }
    N++;
  }
  return N;
}

STATIC UINT32
WinGetVersion(VOID)
{
  return 0x0000000AU;                              // Windows 10
}

STATIC UINT32
WinGetVersionExA(
  UINT32  *Info
  )
{
  UINT32  *P = Info;

  if (P == NULL || P[0] < 148) {
    return 0;
  }
  P[1] = 10;                                       // major
  P[2] = 0;                                        // minor
  P[3] = 19045;                                    // build
  P[4] = 2;                                        // VER_PLATFORM_WIN32_NT
  ZeroMem((UINT8 *)P + 20, 128);
  WinLstrCpyNA((CHAR8 *)P + 20, "HyNIX", 128);
  return 1;
}

STATIC UINT32
WinGetCurrentProcessId(VOID)
{
  return 100;
}

STATIC UINT32
WinGetCurrentThreadId(VOID)
{
  return 101;
}

STATIC UINT64
WinGetCurrentProcess(VOID)
{
  return 0xFFFFFFFFFFFFFFFFULL;
}

STATIC UINT64
WinGetCurrentThread(VOID)
{
  return 0xFFFFFFFFFFFFFFFEULL;
}

STATIC UINT32
WinGetModuleFileNameA(
  UINT64  Module,
  CHAR8   *Buf,
  UINT32  Size
  )
{
  UINT32  I = 0;

  UNREFERENCED_PARAMETER(Module);
  if (Buf == NULL || Size == 0) {
    return 0;
  }
  while (gWin.CmdLine[I] != 0 && gWin.CmdLine[I] != ' ' && I + 1 < Size) {
    Buf[I] = gWin.CmdLine[I];
    I++;
  }
  if (I == 0) {
    WinLstrCpyNA(Buf, "PROGRAM.EXE", (INT32)Size);
    return WinLstrLenA(Buf);
  }
  Buf[I] = 0;
  return I;
}

STATIC UINT32
WinGetEnvironmentVariableA(
  CONST CHAR8  *Name,
  CHAR8        *Buf,
  UINT32       Size
  )
{
  UNREFERENCED_PARAMETER(Name);
  UNREFERENCED_PARAMETER(Buf);
  UNREFERENCED_PARAMETER(Size);
  gWin.LastError = 203;                            // ERROR_ENVVAR_NOT_FOUND
  return 0;
}

STATIC VOID
WinGetSystemInfo(
  UINT32  *Info
  )
{
  UINT8  *P = (UINT8 *)Info;

  if (P == NULL) {
    return;
  }
  ZeroMem(P, 48);
  *(UINT16 *)(P + 0) = 9;                          // PROCESSOR_ARCHITECTURE_AMD64
  *(UINT32 *)(P + 4) = 4096;                       // page size
  *(UINT64 *)(P + 8) = 0x10000ULL;                 // min app address
  *(UINT64 *)(P + 16) = 0x7FFFFFFEFFFFULL;         // max app address
  *(UINT64 *)(P + 24) = 1;                         // active processor mask
  *(UINT32 *)(P + 32) = 1;                         // number of processors
  *(UINT32 *)(P + 36) = 8664;                      // processor type
  *(UINT32 *)(P + 40) = 0x10000;                   // allocation granularity
  *(UINT16 *)(P + 44) = 6;                         // processor level
}

STATIC VOID
WinGetStartupInfoA(
  UINT8  *Info
  )
{
  if (Info != NULL) {
    ZeroMem(Info, 104);
    *(UINT32 *)Info = 104;
  }
}

STATIC UINT32
WinIsDebuggerPresent(VOID)
{
  return 0;
}

STATIC UINT64
WinSetUnhandledExceptionFilter(
  UINT64  Filter
  )
{
  UNREFERENCED_PARAMETER(Filter);
  return 0;
}

STATIC VOID
WinCriticalSection(
  VOID  *Cs
  )
{
  UNREFERENCED_PARAMETER(Cs);
}

STATIC UINT32
WinInterlockedIncrement(
  UINT32  *Value
  )
{
  if (Value == NULL) {
    return 0;
  }
  (*Value)++;
  return *Value;
}

STATIC UINT32
WinInterlockedDecrement(
  UINT32  *Value
  )
{
  if (Value == NULL) {
    return 0;
  }
  (*Value)--;
  return *Value;
}

STATIC UINT32
WinInterlockedExchange(
  UINT32  *Value,
  UINT32  NewValue
  )
{
  UINT32  Old = 0;

  if (Value != NULL) {
    Old = *Value;
    *Value = NewValue;
  }
  return Old;
}

STATIC UINT32
WinInterlockedCompareExchange(
  UINT32  *Dest,
  UINT32  Exchange,
  UINT32  Compare
  )
{
  UINT32  Old = 0;

  if (Dest != NULL) {
    Old = *Dest;
    if (Old == Compare) {
      *Dest = Exchange;
    }
  }
  return Old;
}

STATIC UINT32
WinGetACP(VOID)
{
  return 1252;
}

//
// ---- threads ----
//
// HyNIX runs one thread at a time.  CreateThread calls the thread
// function now and returns when it ends.  A handle is still returned,
// so WaitForSingleObject, GetExitCodeThread and CloseHandle work.
//
STATIC UINT64
WinCreateThread(
  VOID    *Security,
  UINTN   StackSize,
  UINT64  Start,
  VOID    *Param,
  UINT32  Flags,
  UINT32  *ThreadId
  )
{
  UINT32  (__cdecl *Fn)(VOID *);

  UNREFERENCED_PARAMETER(Security);
  UNREFERENCED_PARAMETER(StackSize);
  UNREFERENCED_PARAMETER(Flags);
  if (ThreadId != NULL) {
    *ThreadId = WinGetCurrentThreadId();
  }
  if (Start == 0) {
    gWin.LastError = 87;                           // ERROR_INVALID_PARAMETER
    return 0;
  }
  Fn = (UINT32 (__cdecl *)(VOID *))(UINTN)Start;
  gWin.ThreadExitCode = Fn(Param);
  return 0x1001;                                   // thread handle
}

STATIC VOID
WinExitThread(
  UINT32  Code
  )
{
  gWin.ThreadExitCode = Code;
  gWin.Exited = TRUE;
}

STATIC UINT32
WinWaitForSingleObject(
  UINT64  Handle,
  UINT32  Milliseconds
  )
{
  UNREFERENCED_PARAMETER(Handle);
  UNREFERENCED_PARAMETER(Milliseconds);
  return 0;                                        // WAIT_OBJECT_0
}

STATIC UINT32
WinGetExitCodeThread(
  UINT64  Handle,
  UINT32  *Code
  )
{
  UNREFERENCED_PARAMETER(Handle);
  if (Code != NULL) {
    *Code = (UINT32)gWin.ThreadExitCode;
  }
  return 1;
}

STATIC UINT32
WinTlsAlloc(VOID)
{
  UINTN  I;

  for (I = 0; I < 64; I++) {
    if (!gWin.TlsUsed[I]) {
      gWin.TlsUsed[I] = TRUE;
      gWin.Tls[I] = 0;
      return (UINT32)I;
    }
  }
  return 0xFFFFFFFFU;
}

STATIC UINT32
WinTlsFree(
  UINT32  Index
  )
{
  if (Index >= 64) {
    return 0;
  }
  gWin.TlsUsed[Index] = FALSE;
  gWin.Tls[Index] = 0;
  return 1;
}

STATIC UINT32
WinTlsSetValue(
  UINT32  Index,
  UINT64  Value
  )
{
  if (Index >= 64) {
    return 0;
  }
  gWin.TlsUsed[Index] = TRUE;
  gWin.Tls[Index] = Value;
  return 1;
}

STATIC UINT64
WinTlsGetValue(
  UINT32  Index
  )
{
  if (Index >= 64) {
    return 0;
  }
  return gWin.Tls[Index];
}

//
// ---- C run-time (msvcrt.dll, ucrtbase.dll) ----
//
STATIC VOID
WinBufPut(
  CHAR8  *Out,
  UINTN  Max,
  UINTN  *Len,
  CHAR8  C
  )
{
  if (Out != NULL && Max > 0 && *Len + 1 < Max) {
    Out[*Len] = C;
  }
  (*Len)++;
}

STATIC UINTN
WinFormatV(
  CHAR8        *Out,
  UINTN        Max,
  CONST CHAR8  *Fmt,
  VA_LIST      *Ap
  )
{
  UINTN  Len = 0;
  UINTN  I = 0;
  CHAR8  Tmp[32];

  if (Fmt == NULL) {
    if (Out != NULL && Max > 0) {
      Out[0] = 0;
    }
    return 0;
  }
  while (Fmt[I] != 0) {
    CHAR8  C = Fmt[I];

    if (C != '%') {
      WinBufPut(Out, Max, &Len, C);
      I++;
      continue;
    }
    I++;
    if (Fmt[I] == '%') {
      WinBufPut(Out, Max, &Len, '%');
      I++;
      continue;
    }

    // Flags and width (only the zero padding flag changes the output).
    {
      BOOLEAN  Zero = FALSE;
      UINTN    Width = 0;
      CHAR8    Spec;
      UINTN    N = 0;
      UINTN    J;

      while (Fmt[I] == '-' || Fmt[I] == '+' || Fmt[I] == ' ' || Fmt[I] == '#' || Fmt[I] == '0') {
        if (Fmt[I] == '0') {
          Zero = TRUE;
        }
        I++;
      }
      while (Fmt[I] >= '0' && Fmt[I] <= '9') {
        Width = Width * 10 + (UINTN)(Fmt[I] - '0');
        I++;
      }
      while (Fmt[I] == 'l' || Fmt[I] == 'h' || Fmt[I] == 'I' || Fmt[I] == 'z') {
        I++;
      }
      Spec = Fmt[I];
      if (Spec == 0) {
        break;
      }
      I++;

      if (Spec == 's') {
        CONST CHAR8  *S = (CONST CHAR8 *)(UINTN)VA_ARG(*Ap, UINT64);
        UINTN        K = 0;

        if (S == NULL) {
          S = "(null)";
        }
        while (S[K] != 0) {
          K++;
        }
        while (K < Width) {
          WinBufPut(Out, Max, &Len, ' ');
          Width--;
        }
        for (K = 0; S[K] != 0; K++) {
          WinBufPut(Out, Max, &Len, S[K]);
        }
        continue;
      }
      if (Spec == 'c') {
        CHAR8  Ch = (CHAR8)(UINT8)VA_ARG(*Ap, UINT64);
        WinBufPut(Out, Max, &Len, Ch);
        continue;
      }
      if (Spec == 'd' || Spec == 'i' || Spec == 'u' || Spec == 'x' || Spec == 'X' || Spec == 'p') {
        UINT64  V;
        UINT64  Base = 10;
        BOOLEAN  Neg = FALSE;

        if (Spec == 'p') {
          V = VA_ARG(*Ap, UINT64);
          Base = 16;
          Tmp[N++] = '0';
          Tmp[N++] = 'x';
        } else if (Spec == 'd' || Spec == 'i') {
          V = (UINT64)(INT64)(INT32)(UINT32)VA_ARG(*Ap, UINT64);
          if ((INT32)V < 0) {
            Neg = TRUE;
            V = (UINT64)(-(INT64)(INT32)V);
          }
        } else if (Spec == 'x' || Spec == 'X') {
          V = (UINT64)(UINT32)VA_ARG(*Ap, UINT64);
          Base = 16;
        } else {
          V = (UINT64)(UINT32)VA_ARG(*Ap, UINT64);
        }

        {
          CHAR8  Digits[24];
          UINTN  D = 0;
          CONST CHAR8  *Hex = (Spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";

          if (V == 0) {
            Digits[D++] = '0';
          }
          while (V != 0 && D < 24) {
            Digits[D++] = Hex[V % Base];
            V /= Base;
          }
          if (Neg) {
            Tmp[N++] = '-';
          }
          while (N + D < Width && Zero) {
            Tmp[N++] = '0';
          }
          while (D > 0) {
            Tmp[N++] = Digits[--D];
          }
        }
        for (J = 0; J < N; J++) {
          WinBufPut(Out, Max, &Len, Tmp[J]);
        }
        continue;
      }

      // Unknown specifier: print it as it was written.
      WinBufPut(Out, Max, &Len, '%');
      WinBufPut(Out, Max, &Len, Spec);
    }
  }

  if (Out != NULL && Max > 0) {
    Out[(Len < Max) ? Len : (Max - 1)] = 0;
  }
  return Len;
}

STATIC VOID
WinCrtPrintf(
  CONST CHAR8  *Fmt,
  ...
  )
{
  CHAR8    Buf[1024];
  VA_LIST  Ap;
  UINTN    N;

  VA_START(Ap, Fmt);
  N = WinFormatV(Buf, sizeof(Buf), Fmt, &Ap);
  VA_END(Ap);
  if (N > sizeof(Buf) - 1) {
    N = sizeof(Buf) - 1;
  }
  WinConsoleWrite(Buf, (UINT32)N, NULL);
}

STATIC UINT32
WinCrtSprintf(
  CHAR8        *Dst,
  CONST CHAR8  *Fmt,
  ...
  )
{
  VA_LIST  Ap;
  UINTN    N;

  VA_START(Ap, Fmt);
  N = WinFormatV(Dst, 0x7FFFFFFFU, Fmt, &Ap);
  VA_END(Ap);
  return (UINT32)N;
}

STATIC UINT32
WinCrtSnprintf(
  CHAR8        *Dst,
  UINTN        Size,
  CONST CHAR8  *Fmt,
  ...
  )
{
  VA_LIST  Ap;
  UINTN    N;

  VA_START(Ap, Fmt);
  N = WinFormatV(Dst, Size, Fmt, &Ap);
  VA_END(Ap);
  return (UINT32)N;
}

// ucrtbase: __stdio_common_vfprintf(options, stream, format, locale, arglist)
STATIC INT32
WinCrtVfprintf(
  UINT64       Options,
  VOID         *Stream,
  CONST CHAR8  *Fmt,
  VOID         *Locale,
  VA_LIST      ArgList
  )
{
  CHAR8  Buf[1024];
  UINTN  N;

  UNREFERENCED_PARAMETER(Options);
  UNREFERENCED_PARAMETER(Stream);
  UNREFERENCED_PARAMETER(Locale);
  N = WinFormatV(Buf, sizeof(Buf), Fmt, &ArgList);
  if (N > sizeof(Buf) - 1) {
    N = sizeof(Buf) - 1;
  }
  WinConsoleWrite(Buf, (UINT32)N, NULL);
  return (INT32)N;
}

// ucrtbase: __stdio_common_vsprintf(options, buffer, count, format, locale, arglist)
STATIC INT32
WinCrtVsprintf(
  UINT64       Options,
  CHAR8        *Buf,
  UINTN        Count,
  CONST CHAR8  *Fmt,
  VOID         *Locale,
  VA_LIST      ArgList
  )
{
  UNREFERENCED_PARAMETER(Options);
  UNREFERENCED_PARAMETER(Locale);
  return (INT32)WinFormatV(Buf, Count, Fmt, &ArgList);
}

STATIC VOID
WinCrtPuts(
  CONST CHAR8  *S
  )
{
  UINT32  N;

  if (S == NULL) {
    return;
  }
  N = WinLstrLenA(S);
  WinConsoleWrite(S, N, NULL);
  WinConsoleWrite("\r\n", 2, NULL);
}

STATIC INT32
WinCrtPutchar(
  INT32  Ch
  )
{
  CHAR8  C = (CHAR8)(UINT8)Ch;

  WinConsoleWrite(&C, 1, NULL);
  return Ch;
}

STATIC VOID *
WinCrtMalloc(
  UINTN  Size
  )
{
  return WinHeapAlloc(1, 0, Size);
}

STATIC VOID *
WinCrtCalloc(
  UINTN  Count,
  UINTN  Size
  )
{
  return WinHeapAlloc(1, 8, Count * Size);
}

STATIC VOID *
WinCrtRealloc(
  VOID   *Ptr,
  UINTN  Size
  )
{
  VOID  *P = WinHeapAlloc(1, 0, Size);

  if (P != NULL && Ptr != NULL) {
    UINTN  I;
    UINT8  *D = (UINT8 *)P;
    UINT8  *S = (UINT8 *)Ptr;

    for (I = 0; I < Size; I++) {
      D[I] = S[I];
    }
  }
  return P;
}

STATIC VOID
WinCrtFree(
  VOID  *Ptr
  )
{
  UNREFERENCED_PARAMETER(Ptr);
}

STATIC UINTN
WinCrtStrlen(
  CONST CHAR8  *S
  )
{
  return (UINTN)WinLstrLenA(S);
}

STATIC CHAR8 *
WinCrtStrcpy(
  CHAR8        *Dst,
  CONST CHAR8  *Src
  )
{
  return WinLstrCpyA(Dst, Src);
}

STATIC CHAR8 *
WinCrtStrncpy(
  CHAR8        *Dst,
  CONST CHAR8  *Src,
  UINTN        Max
  )
{
  UINTN  I = 0;

  if (Dst == NULL) {
    return NULL;
  }
  if (Src != NULL) {
    while (I < Max && Src[I] != 0) {
      Dst[I] = Src[I];
      I++;
    }
  }
  while (I < Max) {
    Dst[I++] = 0;
  }
  return Dst;
}

STATIC INT32
WinCrtStrcmp(
  CONST CHAR8  *A,
  CONST CHAR8  *B
  )
{
  return WinLstrCmpA(A, B);
}

STATIC INT32
WinCrtStrncmp(
  CONST CHAR8  *A,
  CONST CHAR8  *B,
  UINTN        Max
  )
{
  UINTN  I;

  if (A == NULL || B == NULL) {
    return (A == B) ? 0 : (A == NULL ? -1 : 1);
  }
  for (I = 0; I < Max; I++) {
    if (A[I] != B[I]) {
      return (INT32)(UINT8)A[I] - (INT32)(UINT8)B[I];
    }
    if (A[I] == 0) {
      return 0;
    }
  }
  return 0;
}

STATIC CHAR8 *
WinCrtStrchr(
  CONST CHAR8  *S,
  INT32        Ch
  )
{
  if (S == NULL) {
    return NULL;
  }
  for (;;) {
    if (*S == (CHAR8)Ch) {
      return (CHAR8 *)S;
    }
    if (*S == 0) {
      return NULL;
    }
    S++;
  }
}

STATIC CHAR8 *
WinCrtStrrchr(
  CONST CHAR8  *S,
  INT32        Ch
  )
{
  CONST CHAR8  *Last = NULL;

  if (S == NULL) {
    return NULL;
  }
  for (;;) {
    if (*S == (CHAR8)Ch) {
      Last = S;
    }
    if (*S == 0) {
      return (CHAR8 *)Last;
    }
    S++;
  }
}

STATIC CHAR8 *
WinCrtStrstr(
  CONST CHAR8  *Hay,
  CONST CHAR8  *Needle
  )
{
  UINTN  N;

  if (Hay == NULL || Needle == NULL) {
    return NULL;
  }
  N = (UINTN)WinLstrLenA(Needle);
  if (N == 0) {
    return (CHAR8 *)Hay;
  }
  while (*Hay != 0) {
    if (WinCrtStrncmp(Hay, Needle, N) == 0) {
      return (CHAR8 *)Hay;
    }
    Hay++;
  }
  return NULL;
}

STATIC CHAR8 *
WinCrtStrcat(
  CHAR8        *Dst,
  CONST CHAR8  *Src
  )
{
  return WinLstrCatA(Dst, Src);
}

STATIC INT32
WinCrtAtoi(
  CONST CHAR8  *S
  )
{
  INT32  Sign = 1;
  INT32  V = 0;

  if (S == NULL) {
    return 0;
  }
  while (*S == ' ' || *S == '\t') {
    S++;
  }
  if (*S == '-') {
    Sign = -1;
    S++;
  } else if (*S == '+') {
    S++;
  }
  while (*S >= '0' && *S <= '9') {
    V = V * 10 + (*S - '0');
    S++;
  }
  return Sign * V;
}

STATIC VOID *
WinCrtMemcpy(
  VOID        *Dst,
  CONST VOID   *Src,
  UINTN       N
  )
{
  UINT8        *D = (UINT8 *)Dst;
  CONST UINT8  *S = (CONST UINT8 *)Src;
  UINTN        I;

  for (I = 0; I < N; I++) {
    D[I] = S[I];
  }
  return Dst;
}

STATIC VOID *
WinCrtMemmove(
  VOID        *Dst,
  CONST VOID   *Src,
  UINTN       N
  )
{
  UINT8        *D = (UINT8 *)Dst;
  CONST UINT8  *S = (CONST UINT8 *)Src;

  if (D < S) {
    UINTN  I;
    for (I = 0; I < N; I++) {
      D[I] = S[I];
    }
  } else if (D > S) {
    UINTN  I;
    for (I = N; I > 0; I--) {
      D[I - 1] = S[I - 1];
    }
  }
  return Dst;
}

STATIC VOID *
WinCrtMemset(
  VOID   *Dst,
  INT32  Ch,
  UINTN  N
  )
{
  UINT8  *D = (UINT8 *)Dst;
  UINTN  I;

  for (I = 0; I < N; I++) {
    D[I] = (UINT8)Ch;
  }
  return Dst;
}

STATIC INT32
WinCrtMemcmp(
  CONST VOID   *A,
  CONST VOID   *B,
  UINTN        N
  )
{
  CONST UINT8  *P = (CONST UINT8 *)A;
  CONST UINT8  *Q = (CONST UINT8 *)B;
  UINTN        I;

  for (I = 0; I < N; I++) {
    if (P[I] != Q[I]) {
      return (INT32)P[I] - (INT32)Q[I];
    }
  }
  return 0;
}

STATIC VOID
WinCrtExit(
  INT32  Code
  )
{
  gWin.ExitCode = Code;
  gWin.Exited = TRUE;
}

STATIC VOID
WinCrtAbort(VOID)
{
  gWin.ExitCode = 3;
  gWin.Exited = TRUE;
}

STATIC VOID *
WinCrtIobFunc(
  UINT32  Index
  )
{
  UNREFERENCED_PARAMETER(Index);
  return (VOID *)(UINTN)1;                         // any non-null FILE pointer
}

STATIC VOID
WinCrtInitterm(
  UINT64  *Start,
  UINT64  *End
  )
{
  while (Start < End) {
    if (*Start != 0) {
      ((VOID (__cdecl *)(VOID))(UINTN)*Start)();
    }
    Start++;
  }
}

STATIC INT32
WinCrtInittermE(
  UINT64  *Start,
  UINT64  *End
  )
{
  WinCrtInitterm(Start, End);
  return 0;
}

//
// ---- user32 / gdi32 (small set) ----
//
// A window is a message loop only: WM_CREATE, WM_PAINT once, then
// WM_QUIT.  MessageBoxA prints a framed message in the terminal.
// Drawing calls accept their arguments and return success.
//
STATIC INT32
WinMessageBoxA(
  UINT64       Owner,
  CONST CHAR8  *Text,
  CONST CHAR8  *Caption,
  UINT32       Type
  )
{
  UNREFERENCED_PARAMETER(Owner);
  UNREFERENCED_PARAMETER(Type);
  WinConsoleWrite("\r\n[ ", 3, NULL);
  WinConsoleWrite((Caption != NULL) ? Caption : "Message", WinLstrLenA((Caption != NULL) ? Caption : "Message"), NULL);
  WinConsoleWrite(" ]\r\n  ", 5, NULL);
  WinConsoleWrite((Text != NULL) ? Text : "", WinLstrLenA((Text != NULL) ? Text : ""), NULL);
  WinConsoleWrite("\r\n", 2, NULL);
  return 1;                                        // IDOK
}

STATIC UINT16
WinRegisterClassA(
  UINT8  *Wc
  )
{
  if (Wc != NULL) {
    gWin.WndProc = *(UINT64 *)(Wc + 8);
  }
  return 1;
}

STATIC UINT16
WinRegisterClassExA(
  UINT8  *Wc
  )
{
  return WinRegisterClassA(Wc);
}

STATIC UINT64
WinCreateWindowExA(
  UINT32        ExStyle,
  CONST CHAR8   *Class,
  CONST CHAR8   *Title,
  UINT32        Style,
  INT32         X,
  INT32         Y,
  INT32         W,
  INT32         H,
  UINT64        Parent,
  UINT64        Menu,
  UINT64        Instance,
  VOID          *Param
  )
{
  UNREFERENCED_PARAMETER(ExStyle);
  UNREFERENCED_PARAMETER(Class);
  UNREFERENCED_PARAMETER(Title);
  UNREFERENCED_PARAMETER(Style);
  UNREFERENCED_PARAMETER(X);
  UNREFERENCED_PARAMETER(Y);
  UNREFERENCED_PARAMETER(W);
  UNREFERENCED_PARAMETER(H);
  UNREFERENCED_PARAMETER(Parent);
  UNREFERENCED_PARAMETER(Menu);
  UNREFERENCED_PARAMETER(Instance);
  gWin.Hwnd = 0x2001;
  gWin.WndPainted = FALSE;
  gWin.WndQuit = FALSE;
  if (gWin.WndProc != 0) {
    ((UINT64 (__cdecl *)(UINT64, UINT32, UINT64, UINT64))(UINTN)gWin.WndProc)(gWin.Hwnd, 1, 0, (UINT64)(UINTN)Param);
  }
  return gWin.Hwnd;
}

STATIC UINT32
WinShowWindow(
  UINT64  Hwnd,
  UINT32  Cmd
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(Cmd);
  return 1;
}

STATIC UINT32
WinUpdateWindow(
  UINT64  Hwnd
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  return 1;
}

STATIC UINT32
WinDestroyWindow(
  UINT64  Hwnd
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  if (gWin.WndProc != 0) {
    ((UINT64 (__cdecl *)(UINT64, UINT32, UINT64, UINT64))(UINTN)gWin.WndProc)(gWin.Hwnd, 2, 0, 0);
  }
  gWin.WndQuit = TRUE;
  return 1;
}

STATIC UINT64
WinDefWindowProcA(
  UINT64  Hwnd,
  UINT32  Msg,
  UINT64  WParam,
  UINT64  LParam
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(WParam);
  UNREFERENCED_PARAMETER(LParam);
  if (Msg == 2) {                                  // WM_DESTROY
    gWin.WndQuit = TRUE;
  }
  return 0;
}

STATIC UINT32
WinGetMessageA(
  UINT8   *Msg,
  UINT64  Hwnd,
  UINT32  Min,
  UINT32  Max
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(Min);
  UNREFERENCED_PARAMETER(Max);
  if (Msg == NULL) {
    return 0;
  }
  if (gWin.WndQuit) {
    return 0;
  }
  ZeroMem(Msg, 48);
  *(UINT64 *)(Msg + 0) = gWin.Hwnd;
  if (!gWin.WndPainted) {
    gWin.WndPainted = TRUE;
    *(UINT32 *)(Msg + 8) = 15;                     // WM_PAINT
    return 1;
  }
  *(UINT32 *)(Msg + 8) = 18;                       // WM_QUIT
  return 0;
}

STATIC UINT32
WinPeekMessageA(
  UINT8   *Msg,
  UINT64  Hwnd,
  UINT32  Min,
  UINT32  Max,
  UINT32  Remove
  )
{
  UNREFERENCED_PARAMETER(Remove);
  return WinGetMessageA(Msg, Hwnd, Min, Max) ? 1 : 0;
}

STATIC UINT32
WinTranslateMessage(
  VOID  *Msg
  )
{
  UNREFERENCED_PARAMETER(Msg);
  return 1;
}

STATIC UINT64
WinDispatchMessageA(
  UINT8  *Msg
  )
{
  if (Msg != NULL && gWin.WndProc != 0) {
    return ((UINT64 (__cdecl *)(UINT64, UINT32, UINT64, UINT64))(UINTN)gWin.WndProc)(
             *(UINT64 *)(Msg + 0), *(UINT32 *)(Msg + 8), *(UINT64 *)(Msg + 16), *(UINT64 *)(Msg + 24));
  }
  return 0;
}

STATIC VOID
WinPostQuitMessage(
  INT32  Code
  )
{
  UNREFERENCED_PARAMETER(Code);
  gWin.WndQuit = TRUE;
}

STATIC UINT64
WinBeginPaint(
  UINT64  Hwnd,
  UINT8   *Ps
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  if (Ps != NULL) {
    ZeroMem(Ps, 72);
  }
  return 1;
}

STATIC UINT32
WinEndPaint(
  UINT64  Hwnd,
  VOID    *Ps
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(Ps);
  return 1;
}

STATIC UINT64
WinGetDC(
  UINT64  Hwnd
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  return 1;
}

STATIC INT32
WinReleaseDC(
  UINT64  Hwnd,
  UINT64  Hdc
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(Hdc);
  return 1;
}

STATIC UINT32
WinGetClientRect(
  UINT64  Hwnd,
  UINT32  *Rect
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  if (Rect != NULL) {
    Rect[0] = 0;
    Rect[1] = 0;
    Rect[2] = 640;
    Rect[3] = 400;
  }
  return 1;
}

STATIC INT32
WinFillRect(
  UINT64  Hdc,
  UINT32  *Rect,
  UINT64  Brush
  )
{
  UNREFERENCED_PARAMETER(Hdc);
  UNREFERENCED_PARAMETER(Rect);
  UNREFERENCED_PARAMETER(Brush);
  return 1;
}

STATIC UINT32
WinTextOutA(
  UINT64       Hdc,
  INT32        X,
  INT32        Y,
  CONST CHAR8  *Text,
  INT32        Count
  )
{
  UNREFERENCED_PARAMETER(Hdc);
  UNREFERENCED_PARAMETER(X);
  UNREFERENCED_PARAMETER(Y);
  if (Text == NULL) {
    return 1;
  }
  WinConsoleWrite(Text, (Count < 0) ? WinLstrLenA(Text) : (UINT32)Count, NULL);
  WinConsoleWrite("\r\n", 2, NULL);
  return 1;
}

STATIC INT32
WinDrawTextA(
  UINT64       Hdc,
  CONST CHAR8  *Text,
  INT32        Count,
  UINT32       *Rect,
  UINT32       Format
  )
{
  UNREFERENCED_PARAMETER(Rect);
  UNREFERENCED_PARAMETER(Format);
  return (INT32)WinTextOutA(Hdc, 0, 0, Text, Count);
}

STATIC UINT32
WinValidateRect(
  UINT64  Hwnd,
  VOID    *Rect
  )
{
  UNREFERENCED_PARAMETER(Hwnd);
  UNREFERENCED_PARAMETER(Rect);
  return 1;
}

STATIC UINT32
WinMessageBeep(
  UINT32  Type
  )
{
  UNREFERENCED_PARAMETER(Type);
  return 1;
}

STATIC UINT64
WinLoadIconA(
  UINT64       Instance,
  CONST CHAR8  *Name
  )
{
  UNREFERENCED_PARAMETER(Instance);
  UNREFERENCED_PARAMETER(Name);
  return 1;
}

STATIC UINT64
WinLoadCursorA(
  UINT64       Instance,
  CONST CHAR8  *Name
  )
{
  UNREFERENCED_PARAMETER(Instance);
  UNREFERENCED_PARAMETER(Name);
  return 1;
}

//
// ---- import table ----
//
typedef struct {
  CONST CHAR8  *Name;
  VOID         *Fn;
} WIN_IMPORT;

//
// ---- kernel-mode shim (stage 2, start) ----
//
STATIC VOID
WinKernelDbgPrint(
  CONST CHAR8  *Fmt,
  ...
  )
{
  CHAR8    Buf[512];
  VA_LIST  Ap;
  UINTN    N;

  if (Fmt == NULL) {
    return;
  }
  VA_START(Ap, Fmt);
  N = WinFormatV(Buf, sizeof(Buf), Fmt, &Ap);
  VA_END(Ap);
  if (N > sizeof(Buf) - 1) {
    N = sizeof(Buf) - 1;
  }
  WinConsoleWrite(Buf, (UINT32)N, NULL);
}

STATIC CONST WIN_IMPORT  gWinKernelImports[] = {
  { "DbgPrint",  (VOID *)WinKernelDbgPrint  },
};

#define WIN_KERNEL_IMPORT_COUNT  (sizeof(gWinKernelImports) / sizeof(gWinKernelImports[0]))

STATIC CONST WIN_IMPORT  gWinImports[] = {
  { "CreateFileA",                  (VOID *)WinCreateFileA                  },
  { "ReadFile",                     (VOID *)WinReadFile                     },
  { "WriteFile",                    (VOID *)WinWriteFile                    },
  { "CloseHandle",                  (VOID *)WinCloseHandle                  },
  { "SetFilePointer",               (VOID *)WinSetFilePointer               },
  { "GetFileSize",                  (VOID *)WinGetFileSize                  },
  { "GetFileType",                  (VOID *)WinGetFileType                  },
  { "GetStdHandle",                 (VOID *)WinGetStdHandle                 },
  { "WriteConsoleA",                (VOID *)WinWriteFile                    },
  { "ExitProcess",                  (VOID *)WinExitProcess                  },
  { "GetLastError",                 (VOID *)WinGetLastError                 },
  { "SetLastError",                 (VOID *)WinSetLastError                 },
  { "GetCommandLineA",              (VOID *)WinGetCommandLineA              },
  { "GetModuleHandleA",             (VOID *)WinGetModuleHandleA             },
  { "GetProcessHeap",               (VOID *)WinGetProcessHeap              },
  { "HeapAlloc",                    (VOID *)WinHeapAlloc                    },
  { "HeapFree",                     (VOID *)WinHeapFree                     },
  { "VirtualAlloc",                 (VOID *)WinVirtualAlloc                 },
  { "VirtualFree",                  (VOID *)WinVirtualFree                  },
  { "lstrlenA",                     (VOID *)WinLstrLenA                     },
  { "lstrcpyA",                     (VOID *)WinLstrCpyA                     },
  { "lstrcpynA",                    (VOID *)WinLstrCpyNA                    },
  { "lstrcatA",                     (VOID *)WinLstrCatA                     },
  { "lstrcmpA",                     (VOID *)WinLstrCmpA                     },
  { "lstrcmpiA",                    (VOID *)WinLstrCmpIA                    },
  { "GetTickCount",                 (VOID *)WinGetTickCount                 },
  { "GetTickCount64",               (VOID *)WinGetTickCount64               },
  { "QueryPerformanceCounter",      (VOID *)WinQueryPerformanceCounter      },
  { "QueryPerformanceFrequency",    (VOID *)WinQueryPerformanceFrequency    },
  { "Sleep",                        (VOID *)WinSleep                        },
  { "GetSystemTimeAsFileTime",      (VOID *)WinGetSystemTimeAsFileTime      },
  { "GetConsoleMode",               (VOID *)WinGetConsoleMode               },
  { "SetConsoleMode",               (VOID *)WinSetConsoleMode               },
  { "FlushFileBuffers",             (VOID *)WinFlushFileBuffers             },
  { "SetConsoleTitleA",             (VOID *)WinSetConsoleTitleA             },
  { "OutputDebugStringA",           (VOID *)WinOutputDebugStringA           },
  { "MultiByteToWideChar",          (VOID *)WinMultiByteToWideChar          },
  { "WideCharToMultiByte",          (VOID *)WinWideCharToMultiByte          },
  { "GetVersion",                   (VOID *)WinGetVersion                   },
  { "GetVersionExA",                (VOID *)WinGetVersionExA                },
  { "GetCurrentProcessId",          (VOID *)WinGetCurrentProcessId          },
  { "GetCurrentThreadId",           (VOID *)WinGetCurrentThreadId           },
  { "GetCurrentProcess",            (VOID *)WinGetCurrentProcess            },
  { "GetCurrentThread",             (VOID *)WinGetCurrentThread             },
  { "GetModuleFileNameA",           (VOID *)WinGetModuleFileNameA           },
  { "GetEnvironmentVariableA",      (VOID *)WinGetEnvironmentVariableA      },
  { "GetSystemInfo",                (VOID *)WinGetSystemInfo                },
  { "GetStartupInfoA",              (VOID *)WinGetStartupInfoA              },
  { "IsDebuggerPresent",            (VOID *)WinIsDebuggerPresent            },
  { "SetUnhandledExceptionFilter",  (VOID *)WinSetUnhandledExceptionFilter  },
  { "InitializeCriticalSection",    (VOID *)WinCriticalSection              },
  { "EnterCriticalSection",         (VOID *)WinCriticalSection              },
  { "LeaveCriticalSection",         (VOID *)WinCriticalSection              },
  { "DeleteCriticalSection",        (VOID *)WinCriticalSection              },
  { "InterlockedIncrement",         (VOID *)WinInterlockedIncrement         },
  { "InterlockedDecrement",         (VOID *)WinInterlockedDecrement         },
  { "InterlockedExchange",          (VOID *)WinInterlockedExchange          },
  { "InterlockedCompareExchange",   (VOID *)WinInterlockedCompareExchange   },
  { "GetACP",                       (VOID *)WinGetACP                       },
  { "CreateThread",                 (VOID *)WinCreateThread                 },
  { "ExitThread",                   (VOID *)WinExitThread                   },
  { "WaitForSingleObject",          (VOID *)WinWaitForSingleObject          },
  { "GetExitCodeThread",            (VOID *)WinGetExitCodeThread            },
  { "TlsAlloc",                     (VOID *)WinTlsAlloc                     },
  { "TlsFree",                      (VOID *)WinTlsFree                      },
  { "TlsSetValue",                  (VOID *)WinTlsSetValue                  },
  { "TlsGetValue",                  (VOID *)WinTlsGetValue                  },
  // C run-time (msvcrt.dll, ucrtbase.dll, vcruntime140.dll)
  { "printf",                       (VOID *)WinCrtPrintf                    },
  { "sprintf",                      (VOID *)WinCrtSprintf                   },
  { "snprintf",                     (VOID *)WinCrtSnprintf                  },
  { "_snprintf",                    (VOID *)WinCrtSnprintf                  },
  { "__stdio_common_vfprintf",      (VOID *)WinCrtVfprintf                  },
  { "__stdio_common_vsprintf",      (VOID *)WinCrtVsprintf                  },
  { "puts",                         (VOID *)WinCrtPuts                      },
  { "_putch",                       (VOID *)WinCrtPutchar                   },
  { "putchar",                      (VOID *)WinCrtPutchar                   },
  { "malloc",                       (VOID *)WinCrtMalloc                    },
  { "calloc",                       (VOID *)WinCrtCalloc                    },
  { "realloc",                      (VOID *)WinCrtRealloc                   },
  { "free",                         (VOID *)WinCrtFree                      },
  { "strlen",                       (VOID *)WinCrtStrlen                    },
  { "strcpy",                       (VOID *)WinCrtStrcpy                    },
  { "strncpy",                      (VOID *)WinCrtStrncpy                   },
  { "strcmp",                       (VOID *)WinCrtStrcmp                    },
  { "strncmp",                      (VOID *)WinCrtStrncmp                   },
  { "strchr",                       (VOID *)WinCrtStrchr                    },
  { "strrchr",                      (VOID *)WinCrtStrrchr                   },
  { "strstr",                       (VOID *)WinCrtStrstr                    },
  { "strcat",                       (VOID *)WinCrtStrcat                    },
  { "atoi",                         (VOID *)WinCrtAtoi                      },
  { "memcpy",                       (VOID *)WinCrtMemcpy                    },
  { "memmove",                      (VOID *)WinCrtMemmove                   },
  { "memset",                       (VOID *)WinCrtMemset                    },
  { "memcmp",                       (VOID *)WinCrtMemcmp                    },
  { "exit",                         (VOID *)WinCrtExit                      },
  { "_exit",                        (VOID *)WinCrtExit                      },
  { "abort",                        (VOID *)WinCrtAbort                     },
  { "__acrt_iob_func",              (VOID *)WinCrtIobFunc                   },
  { "_initterm",                    (VOID *)WinCrtInitterm                  },
  { "_initterm_e",                  (VOID *)WinCrtInittermE                 },
  // user32.dll / gdi32.dll
  { "MessageBoxA",                  (VOID *)WinMessageBoxA                  },
  { "RegisterClassA",               (VOID *)WinRegisterClassA               },
  { "RegisterClassExA",             (VOID *)WinRegisterClassExA             },
  { "CreateWindowExA",              (VOID *)WinCreateWindowExA              },
  { "ShowWindow",                   (VOID *)WinShowWindow                   },
  { "UpdateWindow",                 (VOID *)WinUpdateWindow                 },
  { "DestroyWindow",                (VOID *)WinDestroyWindow                },
  { "DefWindowProcA",               (VOID *)WinDefWindowProcA               },
  { "GetMessageA",                  (VOID *)WinGetMessageA                  },
  { "PeekMessageA",                 (VOID *)WinPeekMessageA                 },
  { "TranslateMessage",             (VOID *)WinTranslateMessage             },
  { "DispatchMessageA",             (VOID *)WinDispatchMessageA             },
  { "PostQuitMessage",              (VOID *)WinPostQuitMessage              },
  { "BeginPaint",                   (VOID *)WinBeginPaint                   },
  { "EndPaint",                     (VOID *)WinEndPaint                     },
  { "GetDC",                        (VOID *)WinGetDC                        },
  { "ReleaseDC",                    (VOID *)WinReleaseDC                    },
  { "GetClientRect",                (VOID *)WinGetClientRect                },
  { "FillRect",                     (VOID *)WinFillRect                     },
  { "TextOutA",                     (VOID *)WinTextOutA                     },
  { "DrawTextA",                    (VOID *)WinDrawTextA                    },
  { "ValidateRect",                 (VOID *)WinValidateRect                 },
  { "MessageBeep",                  (VOID *)WinMessageBeep                  },
  { "LoadIconA",                    (VOID *)WinLoadIconA                    },
  { "LoadCursorA",                  (VOID *)WinLoadCursorA                  },
};

#define WIN_IMPORT_COUNT  (sizeof(gWinImports) / sizeof(gWinImports[0]))

STATIC
VOID *
WinFindImport(
  CONST CHAR8  *Name
  )
{
  UINTN  I;

  for (I = 0; I < WIN_IMPORT_COUNT; I++) {
    if (WinLstrCmpA(Name, gWinImports[I].Name) == 0) {
      return gWinImports[I].Fn;
    }
  }
  return NULL;
}

STATIC
VOID *
WinFindKernelImport(
  CONST CHAR8  *Name
  )
{
  UINTN  I;

  for (I = 0; I < WIN_KERNEL_IMPORT_COUNT; I++) {
    if (WinLstrCmpA(Name, gWinKernelImports[I].Name) == 0) {
      return gWinKernelImports[I].Fn;
    }
  }
  return NULL;
}

STATIC
BOOLEAN
WinIsSupportedDll(
  CONST CHAR8  *Name
  )
{
  UINTN  N = WinLstrLenA(Name);

  if (WinLstrCmpIA(Name, "kernel32.dll") == 0 ||
      WinLstrCmpIA(Name, "kernelbase.dll") == 0 ||
      WinLstrCmpIA(Name, "kernel32") == 0 ||
      WinLstrCmpIA(Name, "msvcrt.dll") == 0 ||
      WinLstrCmpIA(Name, "ucrtbase.dll") == 0 ||
      WinLstrCmpIA(Name, "vcruntime140.dll") == 0 ||
      WinLstrCmpIA(Name, "user32.dll") == 0 ||
      WinLstrCmpIA(Name, "gdi32.dll") == 0) {
    return TRUE;
  }
  // The Windows API-set CRT forwarders all share this prefix.
  if (N > 14 && WinCrtStrncmp(Name, "api-ms-win-crt-", 15) == 0) {
    return TRUE;
  }
  return FALSE;
}

//
// ---- PE64 loader ----
//
STATIC
BOOLEAN
WinRunPe(
  CONST CHAR16  *Path,
  CONST CHAR8   *CmdLine
  )
{
  EFI_FILE_PROTOCOL    *F = NULL;
  EFI_FILE_INFO        *Info = NULL;
  EFI_STATUS           Status;
  UINT8                *Buf = NULL;
  UINTN                FileSize;
  UINTN                Total;
  W_DOS_HEADER         *Dos;
  UINT32               Lfanew;
  W_FILE_HEADER        *Fh;
  W_OPTIONAL_HEADER64  *Opt;
  W_SECTION_HEADER     *Sec;
  UINT8                *Image = NULL;
  UINT64               Delta;
  UINTN                I;
  UINTN                J;
  W_IMPORT_DESCRIPTOR  *Desc;
  UINT64               *Oft;
  UINT64               *Iat;
  UINT64               Thunk;
  CONST CHAR8          *DllName;
  CONST CHAR8          *FnName;
  VOID                 *Fn;
  UINT8                *Entry;
  INT32                Result;
  UINTN                Copy;
  UINTN                Chunk;
  UINT8                *Teb = NULL;

  gWin.LastError = 0;

  if (EFI_ERROR(OpenPath(Path, EFI_FILE_MODE_READ, 0, &F))) {
    Print(L"WINRUN: cannot open %s\r\n", Path);
    return FALSE;
  }
  Info = GetFileInfo(F);
  if (Info == NULL || (Info->Attribute & EFI_FILE_DIRECTORY) != 0) {
    Print(L"WINRUN: %s is not a file\r\n", Path);
    if (Info != NULL) {
      gBS->FreePool(Info);
    }
    F->Close(F);
    return FALSE;
  }
  FileSize = (UINTN)Info->FileSize;
  gBS->FreePool(Info);
  Info = NULL;

  if (FileSize < sizeof(W_DOS_HEADER) || FileSize > 64U * 1024U * 1024U) {
    Print(L"WINRUN: %s is not a valid Windows program\r\n", Path);
    F->Close(F);
    return FALSE;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, FileSize, (VOID **)&Buf))) {
    F->Close(F);
    return FALSE;
  }
  Total = 0;
  while (Total < FileSize) {
    Chunk = FileSize - Total;
    Status = F->Read(F, &Chunk, Buf + Total);
    if (EFI_ERROR(Status) || Chunk == 0) {
      break;
    }
    Total += Chunk;
  }
  F->Close(F);
  F = NULL;
  if (Total < FileSize) {
    Print(L"WINRUN: could not read all of %s\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }

  Dos = (W_DOS_HEADER *)Buf;
  if (Dos->e_magic != 0x5A4D) {
    Print(L"WINRUN: %s is not a Windows PE file\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }
  Lfanew = Dos->e_lfanew;
  if (Lfanew < sizeof(W_DOS_HEADER) ||
      Lfanew + 4 + sizeof(W_FILE_HEADER) + sizeof(W_OPTIONAL_HEADER64) > FileSize ||
      *(UINT32 *)(Buf + Lfanew) != 0x00004550) {
    Print(L"WINRUN: %s is not a Windows PE file\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }

  Fh = (W_FILE_HEADER *)(Buf + Lfanew + 4);
  if (Fh->Machine != 0x8664) {
    Print(L"WINRUN: %s is not a 64-bit Windows program (PE32 is not supported yet)\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }
  Opt = (W_OPTIONAL_HEADER64 *)((UINT8 *)Fh + sizeof(W_FILE_HEADER));
  if (Opt->Magic != 0x20B || Opt->SizeOfImage == 0 || Opt->SizeOfImage > 256U * 1024U * 1024U ||
      Fh->NumberOfSections > 96) {
    Print(L"WINRUN: %s has a bad PE header\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Opt->SizeOfImage, (VOID **)&Image))) {
    Print(L"WINRUN: not enough memory for %s\r\n", Path);
    gBS->FreePool(Buf);
    return FALSE;
  }
  ZeroMem(Image, Opt->SizeOfImage);

  Copy = Opt->SizeOfHeaders;
  if (Copy > FileSize) {
    Copy = FileSize;
  }
  if (Copy > Opt->SizeOfImage) {
    Copy = Opt->SizeOfImage;
  }
  CopyMem(Image, Buf, Copy);

  Sec = (W_SECTION_HEADER *)((UINT8 *)Opt + Fh->SizeOfOptionalHeader);
  if ((UINT8 *)Sec + (UINTN)Fh->NumberOfSections * sizeof(W_SECTION_HEADER) > Buf + FileSize) {
    Print(L"WINRUN: %s has a bad section table\r\n", Path);
    gBS->FreePool(Image);
    gBS->FreePool(Buf);
    return FALSE;
  }
  for (I = 0; I < Fh->NumberOfSections; I++) {
    UINTN  Src = Sec[I].PointerToRawData;
    UINTN  Dst = Sec[I].VirtualAddress;
    UINTN  Len = Sec[I].SizeOfRawData;

    if (Len == 0 || Src + Len > FileSize || Dst + Len > Opt->SizeOfImage) {
      continue;
    }
    CopyMem(Image + Dst, Buf + Src, Len);
  }

  // Base relocations (only when the image is not at its preferred base).
  Delta = (UINT64)(UINTN)Image - Opt->ImageBase;
  if (Delta != 0 && Opt->NumberOfRvaAndSizes > 5 && Opt->DataDirectory[5].Size > 0) {
    UINTN  Rva = Opt->DataDirectory[5].VirtualAddress;
    UINTN  End = Rva + Opt->DataDirectory[5].Size;
    UINTN  Guard = 0;

    if (End > Opt->SizeOfImage) {
      End = Opt->SizeOfImage;
    }
    while (Rva + 8 <= End && Guard++ < 4096) {
      UINT32  PageRva = *(UINT32 *)(Image + Rva);
      UINT32  BlockSize = *(UINT32 *)(Image + Rva + 4);
      UINTN   K;

      if (BlockSize < 8 || Rva + BlockSize > End) {
        break;
      }
      for (K = 8; K + 2 <= BlockSize; K += 2) {
        UINT16  Item = *(UINT16 *)(Image + Rva + K);
        UINT32  Type = Item >> 12;
        UINTN   Off = PageRva + (Item & 0x0FFF);

        if (Type == 10 && Off + 8 <= Opt->SizeOfImage) {          // IMAGE_REL_BASED_DIR64
          *(UINT64 *)(Image + Off) += Delta;
        } else if (Type == 3 && Off + 4 <= Opt->SizeOfImage) {    // IMAGE_REL_BASED_HIGHLOW
          *(UINT32 *)(Image + Off) += (UINT32)Delta;
        }
      }
      Rva += BlockSize;
    }
  }

  // Imports.
  if (Opt->NumberOfRvaAndSizes > 1 && Opt->DataDirectory[1].Size > 0) {
    UINTN  Rva = Opt->DataDirectory[1].VirtualAddress;

    if (Rva + sizeof(W_IMPORT_DESCRIPTOR) > Opt->SizeOfImage) {
      Print(L"WINRUN: %s has a bad import table\r\n", Path);
      gBS->FreePool(Image);
      gBS->FreePool(Buf);
      return FALSE;
    }
    Desc = (W_IMPORT_DESCRIPTOR *)(Image + Rva);
    for (I = 0; Desc[I].Name != 0 && I < 64; I++) {
      if (Desc[I].Name >= Opt->SizeOfImage || Desc[I].FirstThunk >= Opt->SizeOfImage) {
        Print(L"WINRUN: %s has a bad import table\r\n", Path);
        gBS->FreePool(Image);
        gBS->FreePool(Buf);
        return FALSE;
      }
      DllName = (CONST CHAR8 *)(Image + Desc[I].Name);
      if (!WinIsSupportedDll(DllName)) {
        Print(L"WINRUN: DLL %a is not supported by the HyNIX Windows layer yet\r\n", DllName);
        gBS->FreePool(Image);
        gBS->FreePool(Buf);
        return FALSE;
      }
      Oft = (UINT64 *)(Image + (Desc[I].OriginalFirstThunk != 0 ? Desc[I].OriginalFirstThunk : Desc[I].FirstThunk));
      Iat = (UINT64 *)(Image + Desc[I].FirstThunk);
      for (J = 0; J < 4096; J++) {
        Thunk = Oft[J];
        if (Thunk == 0) {
          break;
        }
        if ((Thunk >> 63) != 0) {
          Print(L"WINRUN: ordinal imports are not supported yet (%a)\r\n", DllName);
          gBS->FreePool(Image);
          gBS->FreePool(Buf);
          return FALSE;
        }
        if (Thunk + 2 + 1 >= Opt->SizeOfImage) {
          Print(L"WINRUN: %s has a bad import name\r\n", Path);
          gBS->FreePool(Image);
          gBS->FreePool(Buf);
          return FALSE;
        }
        FnName = (CONST CHAR8 *)(Image + (UINTN)(Thunk & 0x7FFFFFFFULL) + 2);
        Fn = WinFindImport(FnName);
        if (Fn == NULL) {
          Print(L"WINRUN: Windows API %a is not supported by HyNIX yet\r\n", FnName);
          gBS->FreePool(Image);
          gBS->FreePool(Buf);
          return FALSE;
        }
        Iat[J] = (UINT64)(UINTN)Fn;
      }
    }
  }

  if (Opt->AddressOfEntryPoint == 0 || Opt->AddressOfEntryPoint >= Opt->SizeOfImage) {
    Print(L"WINRUN: %s has no valid entry point\r\n", Path);
    gBS->FreePool(Image);
    gBS->FreePool(Buf);
    return FALSE;
  }
  Entry = Image + Opt->AddressOfEntryPoint;

  // Set up the process state.
  ZeroMem(&gWin, sizeof(gWin));
  gWin.Active = TRUE;
  gWin.ImageBase = (UINT64)(UINTN)Image;
  gWin.ExitCode = 0;
  gWin.LastError = 0;
  if (CmdLine != NULL) {
    WinLstrCpyNA(gWin.CmdLine, CmdLine, (INT32)sizeof(gWin.CmdLine));
  }
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, WIN_HEAP_SIZE, (VOID **)&gWin.Heap))) {
    Print(L"WINRUN: not enough memory for the process heap\r\n");
    gWin.Active = FALSE;
    gBS->FreePool(Image);
    gBS->FreePool(Buf);
    return FALSE;
  }
  ZeroMem(gWin.Heap, WIN_HEAP_SIZE);
  gWin.HeapSize = WIN_HEAP_SIZE;
  gWin.HeapUsed = 0;

  //
  // A small TEB and PEB for the GS segment, so C run-times can read
  // gs:[0x30] (self), gs:[0x58] (TLS array) and gs:[0x60] (PEB).
  //
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, 0x2000, (VOID **)&Teb))) {
    Teb = NULL;
  } else {
    UINT8  *Peb = Teb + 0x1000;

    ZeroMem(Teb, 0x2000);
    *(UINT64 *)(Teb + 0x08) = (UINT64)(UINTN)(Teb + 0x2000);   // StackBase
    *(UINT64 *)(Teb + 0x10) = (UINT64)(UINTN)Teb;              // StackLimit
    *(UINT64 *)(Teb + 0x30) = (UINT64)(UINTN)Teb;              // Self
    *(UINT64 *)(Teb + 0x58) = (UINT64)(UINTN)gWin.Tls;         // TLS array
    *(UINT64 *)(Teb + 0x60) = (UINT64)(UINTN)Peb;              // PEB
    Peb[2] = 0;                                                // BeingDebugged
    *(UINT64 *)(Peb + 0x10) = gWin.ImageBase;                  // ImageBaseAddress
    *(UINT64 *)(Peb + 0x30) = (UINT64)(UINTN)gWin.Heap;        // ProcessHeap
    gWin.TebBase = (UINT64)(UINTN)Teb;
    gWin.OldGsBase = AsmReadMsr64(0xC0000101);
    AsmWriteMsr64(0xC0000101, gWin.TebBase);
  }

  gBS->FreePool(Buf);
  Buf = NULL;
  Print(L"WINRUN: starting %s (image at 0x%lx, entry 0x%lx)\r\n",
        Path, (UINT64)(UINTN)Image, (UINT64)(UINTN)Entry);

  Result = ((INT32 (*)(VOID))Entry)();

  if (Teb != NULL) {
    AsmWriteMsr64(0xC0000101, gWin.OldGsBase);
    gBS->FreePool(Teb);
    Teb = NULL;
  }

  if (!gWin.Exited) {
    gWin.ExitCode = Result;
  }

  // Close files the program left open, then release the process memory.
  for (I = 0; I < WIN_MAX_FILES; I++) {
    if (gWin.Files[I].Used && gWin.Files[I].File != NULL) {
      gWin.Files[I].File->Close(gWin.Files[I].File);
      gWin.Files[I].Used = FALSE;
      gWin.Files[I].File = NULL;
    }
  }
  gBS->FreePool(gWin.Heap);
  gWin.Heap = NULL;
  gWin.Active = FALSE;

  gBS->FreePool(Image);

  Print(L"WINRUN: Windows program ended with exit code %d\r\n", gWin.ExitCode);
  return TRUE;
}

//
// Run a Windows .EXE from the HyNIX file system with an optional
// argument string.  Used by WINRUN and by typing the .EXE name.
//
STATIC
BOOLEAN
WinRunFile(
  CONST CHAR16  *Path,
  CONST CHAR16  *Args
  )
{
  CHAR8  Cmd[300];
  UINTN  O = 0;
  UINTN  I;

  for (I = 0; Path[I] != L'\0' && O < sizeof(Cmd) - 2; I++) {
    Cmd[O++] = (CHAR8)(UINT8)Path[I];
  }
  while (Args != NULL && (*Args == L' ' || *Args == L'\t')) {
    Args++;
  }
  if (Args != NULL && *Args != L'\0') {
    if (O < sizeof(Cmd) - 1) {
      Cmd[O++] = ' ';
    }
    for (I = 0; Args[I] != L'\0' && O < sizeof(Cmd) - 1; I++) {
      Cmd[O++] = (CHAR8)(UINT8)Args[I];
    }
  }
  Cmd[O] = 0;

  return WinRunPe(Path, Cmd);
}

STATIC
VOID
CmdWinRun(
  CHAR16  *Args
  )
{
  CHAR16  Name[MAX_PATH];
  CHAR16  Path[MAX_PATH];
  CHAR16  *C = Args;

  if (!NextToken(&C, Name, MAX_PATH)) {
    Print(L"Usage: WINRUN <file.exe> [arguments]\r\n");
    return;
  }
  if (!NeedVolume()) {
    return;
  }

  StrCpyS(Path, MAX_PATH, Name);
  if (!HasExtension(Name, L".EXE") && !FileExists(Path)) {
    StrCatS(Path, MAX_PATH, L".EXE");
  }
  if (!FileExists(Path)) {
    NotFound(Name);
    return;
  }

  WinRunFile(Path, C);
}

//
// ---- kernel driver loader (stage 2, first part) ----
//
// WINDRV reads a 64-bit Windows driver image (.SYS, native subsystem),
// copies its sections into memory, and resolves its imports against the
// small kernel shim table (gWinKernelImports).  HyNIX does not switch
// the CPU to kernel mode yet, so DriverEntry is NOT called.  This is
// the base for the next step: ntoskrnl/HAL functions and the driver
// entry point.
//
STATIC
BOOLEAN
WinCheckDriver(
  CONST CHAR16  *Path
  )
{
  EFI_FILE_PROTOCOL    *F = NULL;
  EFI_FILE_INFO        *Info = NULL;
  EFI_STATUS           St;
  UINT8                *Buf = NULL;
  UINTN                FileSize;
  UINTN                Total;
  UINTN                Chunk;
  W_DOS_HEADER         *Dos;
  UINT32               Lfanew;
  W_FILE_HEADER        *Fh;
  W_OPTIONAL_HEADER64  *Opt;
  W_SECTION_HEADER     *Sec;
  UINT8                *Image = NULL;
  UINTN                I;
  UINTN                Imports = 0;
  UINTN                Resolved = 0;
  UINT32               EntryRva = 0;
  UINT32               ImageSize = 0;

  St = OpenPath(Path, EFI_FILE_MODE_READ, 0, &F);
  if (EFI_ERROR(St)) {
    Print(L"WINDRV: cannot open %s (%r). Check the file name and the current drive.\r\n", Path, St);
    return FALSE;
  }
  Info = GetFileInfo(F);
  if (Info == NULL || (Info->Attribute & EFI_FILE_DIRECTORY) != 0) {
    if (Info != NULL) {
      gBS->FreePool(Info);
    }
    F->Close(F);
    Print(L"WINDRV: %s is a folder or has no file information.\r\n", Path);
    return FALSE;
  }
  FileSize = (UINTN)Info->FileSize;
  gBS->FreePool(Info);
  if (FileSize < sizeof(W_DOS_HEADER) || FileSize > 64U * 1024U * 1024U) {
    F->Close(F);
    Print(L"WINDRV: %s has a bad size (%u bytes). A .SYS driver is usually 1 KB to 10 MB.\r\n",
          Path, (UINT32)FileSize);
    return FALSE;
  }
  St = gBS->AllocatePool(EfiBootServicesData, FileSize, (VOID **)&Buf);
  if (EFI_ERROR(St)) {
    F->Close(F);
    Print(L"WINDRV: not enough memory for %u bytes (%r).\r\n", (UINT32)FileSize, St);
    return FALSE;
  }
  Total = 0;
  while (Total < FileSize) {
    Chunk = FileSize - Total;
    St = F->Read(F, &Chunk, Buf + Total);
    if (EFI_ERROR(St) || Chunk == 0) {
      break;
    }
    Total += Chunk;
  }
  F->Close(F);
  if (Total < FileSize) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: could not read all of %s: got %u of %u bytes (%r).\r\n",
          Path, (UINT32)Total, (UINT32)FileSize, St);
    return FALSE;
  }

  Dos = (W_DOS_HEADER *)Buf;
  if (Dos->e_magic != 0x5A4D) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: %s is not a Windows PE file (DOS magic 0x%04x, need 0x5A4D \"MZ\").\r\n",
          Path, (UINT32)Dos->e_magic);
    return FALSE;
  }
  Lfanew = Dos->e_lfanew;
  if (Lfanew < sizeof(W_DOS_HEADER) ||
      Lfanew + 4 + sizeof(W_FILE_HEADER) + sizeof(W_OPTIONAL_HEADER64) > FileSize) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: %s is not a Windows PE file (PE header offset 0x%x is outside the %u-byte file).\r\n",
          Path, Lfanew, (UINT32)FileSize);
    return FALSE;
  }
  if (*(UINT32 *)(Buf + Lfanew) != 0x00004550) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: %s is not a Windows PE file (no \"PE\" signature at offset 0x%x).\r\n", Path, Lfanew);
    return FALSE;
  }
  Fh = (W_FILE_HEADER *)(Buf + Lfanew + 4);
  Opt = (W_OPTIONAL_HEADER64 *)((UINT8 *)Fh + sizeof(W_FILE_HEADER));
  if (Fh->Machine != 0x8664 || Opt->Magic != 0x20B) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: %s is not a 64-bit PE image (machine 0x%04x, magic 0x%04x; need 0x8664 and 0x020B).\r\n",
          Path, (UINT32)Fh->Machine, (UINT32)Opt->Magic);
    return FALSE;
  }
  Print(L"WINDRV: %s: PE32+ subsystem %u (1 = native driver), image %u bytes, entry RVA 0x%x\r\n",
        Path, (UINT32)Opt->Subsystem, Opt->SizeOfImage, Opt->AddressOfEntryPoint);
  if (Opt->Subsystem != 1) {
    Print(L"WINDRV: warning: subsystem is not native (1); this may not be a .SYS driver.\r\n");
  }
  if (Opt->SizeOfImage == 0 || Opt->SizeOfImage > 64U * 1024U * 1024U || Fh->NumberOfSections > 96 ||
      Fh->SizeOfOptionalHeader < sizeof(W_OPTIONAL_HEADER64)) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: bad PE header (image size %u, %u sections, optional header %u bytes).\r\n",
          Opt->SizeOfImage, (UINT32)Fh->NumberOfSections, (UINT32)Fh->SizeOfOptionalHeader);
    return FALSE;
  }
  Sec = (W_SECTION_HEADER *)((UINT8 *)Opt + Fh->SizeOfOptionalHeader);
  if ((UINT8 *)Sec < Buf || (UINTN)((UINT8 *)Sec - Buf) > FileSize ||
      (UINTN)((UINT8 *)Sec - Buf) + Fh->NumberOfSections * sizeof(W_SECTION_HEADER) > FileSize) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: bad section table: %u sections do not fit in the %u-byte file.\r\n",
          (UINT32)Fh->NumberOfSections, (UINT32)FileSize);
    return FALSE;
  }

  St = gBS->AllocatePool(EfiBootServicesData, Opt->SizeOfImage, (VOID **)&Image);
  if (EFI_ERROR(St)) {
    gBS->FreePool(Buf);
    Print(L"WINDRV: not enough memory for the driver image (%u bytes, %r).\r\n", Opt->SizeOfImage, St);
    return FALSE;
  }
  ZeroMem(Image, Opt->SizeOfImage);
  {
    UINTN  Copy = Opt->SizeOfHeaders;
    if (Copy > FileSize) {
      Copy = FileSize;
    }
    if (Copy > Opt->SizeOfImage) {
      Copy = Opt->SizeOfImage;
    }
    CopyMem(Image, Buf, Copy);
  }
  {
    UINTN  Bad = 0;

    for (I = 0; I < Fh->NumberOfSections; I++) {
      UINTN  Src = Sec[I].PointerToRawData;
      UINTN  Dst = Sec[I].VirtualAddress;
      UINTN  Len = Sec[I].SizeOfRawData;

      if (Len == 0) {
        continue;
      }
      if (Src + Len > FileSize || Dst + Len > Opt->SizeOfImage) {
        if (Bad++ < 4) {
          Print(L"WINDRV: section %u is outside the file or the image (raw 0x%x+0x%x, virtual 0x%x).\r\n",
                (UINT32)I, Src, Len, Dst);
        }
        continue;
      }
      CopyMem(Image + Dst, Buf + Src, Len);
    }
    if (Bad != 0) {
      Print(L"WINDRV: warning: %u section(s) not copied; the file may be cut short or damaged.\r\n", (UINT32)Bad);
    }
  }
  EntryRva = Opt->AddressOfEntryPoint;
  ImageSize = Opt->SizeOfImage;
  gBS->FreePool(Buf);
  Buf = NULL;
  if (EntryRva >= ImageSize) {
    Print(L"WINDRV: warning: entry RVA 0x%x is outside the mapped image (%u bytes).\r\n",
          EntryRva, ImageSize);
  }

  // List the imports and see which ones the kernel shim has.
  if (Opt->NumberOfRvaAndSizes > 1 && Opt->DataDirectory[1].Size > 0 &&
      Opt->DataDirectory[1].VirtualAddress + sizeof(W_IMPORT_DESCRIPTOR) <= Opt->SizeOfImage) {
    W_IMPORT_DESCRIPTOR  *Desc = (W_IMPORT_DESCRIPTOR *)(Image + Opt->DataDirectory[1].VirtualAddress);

    for (I = 0; Desc[I].Name != 0 && I < 32; I++) {
      CONST CHAR8  *DllName;
      UINT64       *Oft;
      UINTN        J;

      if (Desc[I].Name >= Opt->SizeOfImage || Desc[I].FirstThunk >= Opt->SizeOfImage) {
        break;
      }
      DllName = (CONST CHAR8 *)(Image + Desc[I].Name);
      Oft = (UINT64 *)(Image + (Desc[I].OriginalFirstThunk != 0 ? Desc[I].OriginalFirstThunk : Desc[I].FirstThunk));
      for (J = 0; J < 2048; J++) {
        UINT64       Thunk = Oft[J];
        CONST CHAR8  *FnName;
        VOID         *Fn;

        if (Thunk == 0) {
          break;
        }
        if ((Thunk >> 63) != 0 || (Thunk & 0x7FFFFFFFULL) + 2 >= Opt->SizeOfImage) {
          break;
        }
        FnName = (CONST CHAR8 *)(Image + (UINTN)(Thunk & 0x7FFFFFFFULL) + 2);
        Imports++;
        Fn = WinFindKernelImport(FnName);
        if (Fn != NULL) {
          Resolved++;
        } else if (Imports <= 8) {
          Print(L"WINDRV:   import %a!%a: not in the kernel shim\r\n", DllName, FnName);
        }
      }
    }
  }

  Print(L"WINDRV: image mapped at 0x%lx: %u imports, %u resolved by the kernel shim\r\n",
        (UINT64)(UINTN)Image, Imports, Resolved);
  Print(L"WINDRV: OK: %s is a valid 64-bit driver image. DriverEntry is NOT called yet.\r\n", Path);
  Print(L"WINDRV: The kernel-mode shim and start are stage 2.\r\n");
  gBS->FreePool(Image);
  return TRUE;
}

STATIC
VOID
CmdWinDrv(
  CHAR16  *Args
  )
{
  CHAR16  Name[MAX_PATH];
  CHAR16  Path[MAX_PATH];
  CHAR16  *C = Args;
  UINTN   Vol;
  UINTN   Tries = 0;
  BOOLEAN Found = FALSE;

  if (!NextToken(&C, Name, MAX_PATH)) {
    Print(L"Usage: WINDRV <file.sys>\r\n");
    Print(L"  Checks a Windows driver (.SYS) image and its imports.  DriverEntry is not called yet.\r\n");
    return;
  }
  if (!NeedVolume()) {
    return;
  }
  StrCpyS(Path, MAX_PATH, Name);
  if (HasExtension(Name, L".SYS") && FileExists(Path)) {
    Found = TRUE;
  }
  if (!Found) {
    if (!HasExtension(Path, L".SYS") && FileExists(Path)) {
      Found = TRUE;
    }
  }
  if (!Found && !HasExtension(Path, L".SYS")) {
    StrCatS(Path, MAX_PATH, L".SYS");
    if (FileExists(Path)) {
      Found = TRUE;
    }
  }
  if (Found) {
    WinCheckDriver(Path);
    return;
  }

  NotFound(Name);
  if (gVolCount > 0) {
    CHAR16        Drive[4];
    CHAR16        Try[MAX_PATH];
    CONST CHAR16  *Dirs[] = { L"", L"EFI\\HyNIX\\", L"EFI\\BOOT\\" };
    UINTN         D;

    Print(L"WINDRV: looking for %s in the drive root and common folders...\r\n", Name);
    for (Vol = 0; Vol < gVolCount && !Found; Vol++) {
      Drive[0] = (CHAR16)(L'C' + Vol);
      Drive[1] = L':';
      Drive[2] = L'\\';
      Drive[3] = L'\0';
      for (D = 0; D < sizeof(Dirs) / sizeof(Dirs[0]) && !Found; D++) {
        StrCpyS(Try, MAX_PATH, Drive);
        StrCatS(Try, MAX_PATH, Dirs[D]);
        StrCatS(Try, MAX_PATH, Name);
        if (!HasExtension(Try, L".SYS")) {
          StrCatS(Try, MAX_PATH, L".SYS");
        }
        Tries++;
        Print(L"WINDRV:   try %s ... ", Try);
        if (FileExists(Try)) {
          Print(L"found\r\n");
          StrCpyS(Path, MAX_PATH, Try);
          Found = TRUE;
        } else {
          Print(L"not found\r\n");
        }
      }
    }
  }
  if (Found) {
    WinCheckDriver(Path);
    return;
  }
  Print(L"WINDRV: file not found. Tried %u path(s).\r\n", (UINT32)Tries);
  Print(L"WINDRV: Copy the .SYS file to the USB root (the folder with the EFI folder)\r\n");
  Print(L"WINDRV: and run: WINDRV <name>.SYS\r\n");
}
