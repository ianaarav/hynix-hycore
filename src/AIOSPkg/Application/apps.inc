//
// =====================================================================
//  HyNIX desktop apps.  #included from gui.inc after the window helpers.
//
//  Notifications, Settings (control panel), System Monitor, Browser,
//  Network status and the HyNIX installer.
// =====================================================================
//

//
// ---------------------------------------------------------------
// Notifications and toasts
// ---------------------------------------------------------------
//
#define NOTIFY_MAX  6

STATIC CHAR16        gNotifyText[NOTIFY_MAX][96];
STATIC CHAR16        gNotifyTime[NOTIFY_MAX][6];
STATIC UINTN         gNotifyCount = 0;
STATIC UINTN         gNotifyUnread = 0;
STATIC BOOLEAN       gNotifyOpen = FALSE;
STATIC CHAR16        gToastText[96];
STATIC UINTN         gToastTick = 0;
STATIC BOOLEAN       gToastOn = FALSE;

STATIC
VOID
Notify(
  CONST CHAR16  *Text
  )
{
  UINTN     I;
  EFI_TIME  Tm;

  for (I = NOTIFY_MAX - 1; I > 0; I--) {
    CopyMem(gNotifyText[I], gNotifyText[I - 1], sizeof(gNotifyText[0]));
    CopyMem(gNotifyTime[I], gNotifyTime[I - 1], sizeof(gNotifyTime[0]));
  }

  StrnCpyS(gNotifyText[0], 96, Text, 94);
  if (!EFI_ERROR(gRT->GetTime(&Tm, NULL))) {
    UnicodeSPrint(gNotifyTime[0], sizeof(gNotifyTime[0]), L"%02u:%02u", (UINT32)Tm.Hour, (UINT32)Tm.Minute);
  } else {
    StrCpyS(gNotifyTime[0], 6, L"--:--");
  }

  if (gNotifyCount < NOTIFY_MAX) {
    gNotifyCount++;
  }
  gNotifyUnread++;

  if (gCfg.Notif) {
    StrnCpyS(gToastText, 96, Text, 94);
    gToastTick = gTicks;
    gToastOn = TRUE;
  }

  Inval(0, gSH - gTB, gSW, gTB);
  Inval(gSW / 2, gSH - gTB - 60, gSW / 2, 80);
  if (gNotifyOpen) {
    Inval(gSW - 42 * gCW, gSH - gTB - 26 * gCH, 42 * gCW, 26 * gCH);
  }
}

STATIC
VOID
NotifyPanelRect(
  RECT  *R
  )
{
  INT32  W = Imax(30 * gCW, 340);
  INT32  H = 8 * gCH + 9 * gS;

  SetRect(R, gSW - W - 4 * gS, gSH - gTB - H - 4 * gS, W, H);
}

STATIC
VOID
DrawToast(
  VOID
  )
{
  INT32   W;
  INT32   X;
  INT32   Y;
  CHAR16  T[100];

  if (!gToastOn || gTicks - gToastTick > gTicksPerSec * 3) {
    return;
  }

  W = Imax(26 * gCW, 260);
  X = gSW - W - 4 * gS;
  Y = gSH - gTB - 4 * gCH;

  Fill(X + gS, Y + gS, W, 3 * gCH + 4 * gS, 0x05080F);
  Fill(X, Y, W, 3 * gCH + 4 * gS, gTheme.Chrome0);
  Fill(X, Y, W, 2 * gS, gTheme.Accent);

  UnicodeSPrint(T, sizeof(T), L"HyNIX  %s", gNotifyTime[0]);
  DrawText(X + 6 * gS, TextY(Y + 3 * gS), T, gTheme.Accent);
  DrawTextN(X + 6 * gS, TextY(Y + 3 * gS + gCH), gToastText, 30, gTheme.ChromeText);
}

STATIC
VOID
DrawNotifyPanel(
  VOID
  )
{
  RECT    R;
  UINTN   I;
  CHAR16  T[80];

  NotifyPanelRect(&R);
  Fill(R.X0 + gS, R.Y0 + gS, R.X1 - R.X0, R.Y1 - R.Y0, 0x05080F);
  Fill(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0, gTheme.Chrome0);
  Fill(R.X0, R.Y0, R.X1 - R.X0, 2 * gS, gTheme.Accent);

  UnicodeSPrint(T, sizeof(T), L"Notifications   (%u new)", (UINT32)gNotifyUnread);
  DrawText(R.X0 + 6 * gS, TextY(R.Y0 + 4 * gS), T, gTheme.ChromeText);
  DrawText(R.X0 + 6 * gS, TextY(R.Y0 + 4 * gS + gCH + 4 * gS), L"F1 or click the bell to close", gTheme.ChromeDim);

  if (gNotifyCount == 0) {
    DrawText(R.X0 + 6 * gS, TextY(R.Y0 + 6 * gCH), L"No notifications yet.", gTheme.ChromeDim);
  }

  for (I = 0; I < gNotifyCount; I++) {
    INT32  Y = R.Y0 + 6 * gCH + (INT32)I * (2 * gCH + 5 * gS);

    Fill(R.X0 + 5 * gS, Y - 2 * gS, R.X1 - R.X0 - 10 * gS, 2 * gCH + 4 * gS, gTheme.Chrome1);
    Fill(R.X0 + 5 * gS, Y - 2 * gS, 2 * gS, 2 * gCH + 4 * gS, gTheme.Accent);
    DrawText(R.X0 + 8 * gS, TextY(Y), gNotifyText[I], gTheme.ChromeText);
    DrawText(R.X1 - 12 * gS, TextY(Y), gNotifyTime[I], gTheme.ChromeDim);
  }
}

//
// ---------------------------------------------------------------
// Settings file: \EFI\HyNIX\HYNIX.CFG on the boot drive
// ---------------------------------------------------------------
//
STATIC
VOID
SettingsEnsureDir(
  VOID
  )
{
  EFI_FILE_PROTOCOL  *D = NULL;

  if (gVolCount == 0) {
    return;
  }
  if (EFI_ERROR(gVols[0].Root->Open(gVols[0].Root, &D, L"\\EFI", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) {
    gVols[0].Root->Open(gVols[0].Root, &D, L"\\EFI",
                        EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, EFI_FILE_DIRECTORY);
  }
  if (D != NULL) {
    D->Close(D);
    D = NULL;
  }
  if (EFI_ERROR(gVols[0].Root->Open(gVols[0].Root, &D, L"\\EFI\\HyNIX", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) {
    gVols[0].Root->Open(gVols[0].Root, &D, L"\\EFI\\HyNIX",
                        EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, EFI_FILE_DIRECTORY);
  }
  if (D != NULL) {
    D->Close(D);
  }
}

STATIC
VOID
SettingsSave(
  VOID
  )
{
  EFI_FILE_PROTOCOL  *F = NULL;
  CHAR8              Text[160];
  UINTN              Len;
  UINTN              Size;

  if (gVolCount == 0) {
    return;
  }

  SettingsEnsureDir();
  if (EFI_ERROR(gVols[0].Root->Open(gVols[0].Root, &F, L"\\EFI\\HyNIX\\HYNIX.CFG",
                                    EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) {
    return;
  }

  Len = (UINTN)AsciiSPrint(
                   Text,
                   sizeof(Text),
                   "version=1\ndark=%u\nwall=%u\naccent=%u\nseconds=%u\nalerts=%u\nfastboot=%u\n",
                   gCfg.Dark ? 1 : 0,
                   (UINT32)gCfg.Wall,
                   (UINT32)gCfg.Accent,
                   gCfg.Seconds ? 1 : 0,
                   gCfg.Notif ? 1 : 0,
                   gCfg.FastBoot ? 1 : 0
                   );
  Size = Len;
  F->Write(F, &Size, Text);
  F->Flush(F);
  F->Close(F);
}

//
// Returns TRUE when a settings file was found and read.
//
STATIC
BOOLEAN
SettingsLoad(
  VOID
  )
{
  EFI_FILE_PROTOCOL  *F = NULL;
  CHAR8              Text[128];
  UINTN              Size = sizeof(Text) - 1;
  CHAR8              *P;

  if (gVolCount == 0) {
    return FALSE;
  }
  if (EFI_ERROR(gVols[0].Root->Open(gVols[0].Root, &F, L"\\EFI\\HyNIX\\HYNIX.CFG", EFI_FILE_MODE_READ, 0))) {
    return FALSE;
  }

  ZeroMem(Text, sizeof(Text));
  if (EFI_ERROR(F->Read(F, &Size, Text))) {
    F->Close(F);
    return FALSE;
  }
  F->Close(F);
  Text[Size] = 0;

  P = AsciiStrStr(Text, "dark=");
  if (P != NULL) {
    gCfg.Dark = (BOOLEAN)(P[5] == '1');
  }
  P = AsciiStrStr(Text, "wall=");
  if (P != NULL) {
    gCfg.Wall = (INT32)(P[5] - '0');
  }
  P = AsciiStrStr(Text, "accent=");
  if (P != NULL) {
    gCfg.Accent = (INT32)(P[7] - '0');
  }
  P = AsciiStrStr(Text, "seconds=");
  if (P != NULL) {
    gCfg.Seconds = (BOOLEAN)(P[8] == '1');
  }
  P = AsciiStrStr(Text, "alerts=");
  if (P != NULL) {
    gCfg.Notif = (BOOLEAN)(P[7] == '1');
  }
  P = AsciiStrStr(Text, "fastboot=");
  if (P != NULL) {
    gCfg.FastBoot = (BOOLEAN)(P[9] == '1');
  }

  if (gCfg.Wall < 0 || gCfg.Wall > 2) {
    gCfg.Wall = 0;
  }
  if (gCfg.Accent < 0 || gCfg.Accent > 3) {
    gCfg.Accent = 0;
  }
  return TRUE;
}

//
// ---------------------------------------------------------------
// App: Settings (the HyNIX control panel)
// ---------------------------------------------------------------
//
STATIC VOID GuiRender(VOID);

typedef struct {
  INT32   Sel;
  CHAR16  Msg[72];
} SETTINGSDATA;

typedef struct {
  CONST CHAR16  *Label;
  INT32         Kind;      // 0 = section header
} SETROW;

STATIC CONST SETROW  gSetRows[] = {
  { L"APPEARANCE",             0 },
  { L"Theme",                  1 },
  { L"Wallpaper",              2 },
  { L"Accent colour",          3 },
  { L"Clock shows seconds",    4 },
  { L"Desktop alerts",         5 },
  { L"INPUT",                  0 },
  { L"PS/2 mouse polling",     6 },
  { L"SYSTEM",                 0 },
  { L"System Monitor",         7 },
  { L"Network status",         8 },
  { L"Install HyNIX",          9 },
  { L"About HyNIX",           10 },
  { L"Reset all settings",    11 }
};

#define SETROW_COUNT  (sizeof(gSetRows) / sizeof(gSetRows[0]))

STATIC
VOID
SettingsRowValue(
  INT32   Kind,
  CHAR16  *Out,
  UINTN   OutBytes
  )
{
  switch (Kind) {
    case 1:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gCfg.Dark ? L"Dark" : L"Light");
      break;
    case 2:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gWallNames[gCfg.Wall & 3]);
      break;
    case 3:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gAccentNames[gCfg.Accent & 3]);
      break;
    case 4:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gCfg.Seconds ? L"On" : L"Off");
      break;
    case 5:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gCfg.Notif ? L"On" : L"Off");
      break;
    case 6:
      StrCpyS(Out, OutBytes / sizeof(CHAR16), gNoPs2 ? L"Off" : L"On");
      break;
    default:
      Out[0] = L'\0';
      break;
  }
}

STATIC
VOID
DrawSettings(
  INT32         Slot,
  CONST RECT    *C
  )
{
  SETTINGSDATA  *D = (SETTINGSDATA *)gWins[Slot].Data;
  INT32         Y;
  INT32         RowH = gCH + 4 * gS;
  UINTN         I;
  CHAR16        T[80];
  CHAR16        V[24];
  UINT32        Fg;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  UnicodeSPrint(T, sizeof(T), L"Control panel    HyNIX " HYNIX_VERSION L"    HyCORE " HYCORE_VERSION);
  DrawText(C->X0 + 6 * gS, TextY(C->Y0 + 3 * gS), T, C_DIM);

  Y = C->Y0 + 3 * gCH;
  for (I = 0; I < SETROW_COUNT; I++) {
    BOOLEAN  Hot = (BOOLEAN)((INT32)I == D->Sel);
    BOOLEAN  Head = (BOOLEAN)(gSetRows[I].Kind == 0);

    if (Head) {
      DrawText(C->X0 + 6 * gS, TextY(Y + 2 * gS), gSetRows[I].Label, gTheme.Accent);
      Y += RowH - 2 * gS;
      continue;
    }

    if (Hot) {
      Fill(C->X0 + 4 * gS, Y - gS, C->X1 - C->X0 - 8 * gS, RowH, gTheme.SurfaceAlt);
      Fill(C->X0 + 4 * gS, Y - gS, 2 * gS, RowH, gTheme.Accent);
    }

    Fg = Hot ? C_TEXT : C_DIM;
    DrawText(C->X0 + 9 * gS, TextY(Y), gSetRows[I].Label, Fg);

    SettingsRowValue(gSetRows[I].Kind, V, sizeof(V));
    if (V[0] != L'\0') {
      DrawText(C->X1 - 8 * gS - (INT32)StrLen(V) * gCW, TextY(Y), V, gTheme.Accent);
    } else if (gSetRows[I].Kind >= 7) {
      DrawText(C->X1 - 11 * gS, TextY(Y), L">", gTheme.Accent);
    }

    Y += RowH;
  }

  if (D->Msg[0] != L'\0') {
    DrawTextN(C->X0 + 6 * gS, TextY(C->Y1 - 2 * gCH), D->Msg, 46, gTheme.Accent);
  } else {
    DrawText(C->X0 + 6 * gS, TextY(C->Y1 - 2 * gCH), L"Up/Down select   Enter change   Esc close", C_DIM);
  }
}

STATIC INT32 OpenMonitor(VOID);
STATIC INT32 OpenNetwork(VOID);
STATIC INT32 OpenBrowser(CONST CHAR16 *Url);
STATIC INT32 OpenInstaller(VOID);

STATIC
VOID
SettingsApply(
  INT32  Slot,
  INT32  Kind
  )
{
  SETTINGSDATA  *D = (SETTINGSDATA *)gWins[Slot].Data;

  D->Msg[0] = L'\0';

  switch (Kind) {
    case 1:
      gCfg.Dark = (BOOLEAN)!gCfg.Dark;
      ApplyTheme();
      InvalAll();
      StrCpyS(D->Msg, 72, gCfg.Dark ? L"Theme: dark" : L"Theme: light");
      break;
    case 2:
      gCfg.Wall = (gCfg.Wall + 1) % 3;
      InvalAll();
      UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Wallpaper: %s", gWallNames[gCfg.Wall]);
      break;
    case 3:
      gCfg.Accent = (gCfg.Accent + 1) % 4;
      ApplyTheme();
      InvalAll();
      UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Accent: %s", gAccentNames[gCfg.Accent]);
      break;
    case 4:
      gCfg.Seconds = (BOOLEAN)!gCfg.Seconds;
      Inval(0, gSH - gTB, gSW, gTB);
      break;
    case 5:
      gCfg.Notif = (BOOLEAN)!gCfg.Notif;
      break;
    case 6:
      gNoPs2 = (BOOLEAN)!gNoPs2;
      if (gNoPs2) {
        gPs2Ok = FALSE;
      } else {
        Ps2MouseInit();
      }
      StrCpyS(D->Msg, 72, gNoPs2 ? L"PS/2 polling off" : L"PS/2 polling on");
      break;
    case 7:
      OpenMonitor();
      break;
    case 8:
      OpenNetwork();
      break;
    case 9:
      OpenInstaller();
      break;
    case 10:
      NewWin(W_ABOUT, 72 * gCW, 24 * gCH, NULL);
      break;
    case 11:
      gCfg.Dark = TRUE;
      gCfg.Wall = 0;
      gCfg.Accent = 0;
      gCfg.Seconds = TRUE;
      gCfg.Notif = TRUE;
      gCfg.FastBoot = FALSE;
      ApplyTheme();
      InvalAll();
      StrCpyS(D->Msg, 72, L"Settings reset");
      break;
    default:
      return;
  }

  SettingsSave();
  InvalClient(Slot);
}

STATIC
VOID
SettingsClick(
  INT32        Slot,
  CONST RECT   *C,
  INT32        Px,
  INT32        Py
  )
{
  SETTINGSDATA  *D = (SETTINGSDATA *)gWins[Slot].Data;
  INT32         RowH = gCH + 4 * gS;
  INT32         Y = C->Y0 + 3 * gCH;
  UINTN         I;

  UNREFERENCED_PARAMETER(Px);

  for (I = 0; I < SETROW_COUNT; I++) {
    INT32  H = (gSetRows[I].Kind == 0) ? (RowH - 2 * gS) : RowH;

    if (Py >= Y - gS && Py < Y - gS + H) {
      D->Sel = (INT32)I;
      if (gSetRows[I].Kind != 0) {
        SettingsApply(Slot, gSetRows[I].Kind);
      }
      InvalClient(Slot);
      return;
    }
    Y += H;
  }
}

STATIC
VOID
SettingsKey(
  INT32         Slot,
  EFI_INPUT_KEY *Key
  )
{
  SETTINGSDATA  *D = (SETTINGSDATA *)gWins[Slot].Data;

  if (Key->ScanCode == SCAN_UP && D->Sel > 0) {
    D->Sel--;
  } else if (Key->ScanCode == SCAN_DOWN && D->Sel + 1 < (INT32)SETROW_COUNT) {
    D->Sel++;
  } else if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
    if (gSetRows[D->Sel].Kind != 0) {
      SettingsApply(Slot, gSetRows[D->Sel].Kind);
    }
  } else if (Key->ScanCode != SCAN_ESC) {
    return;
  } else {
    CloseWin(Slot);
    return;
  }

  InvalClient(Slot);
}

STATIC
INT32
OpenSettings(
  VOID
  )
{
  SETTINGSDATA  *D;
  INT32         Slot = FindWin(W_SETTINGS);

  if (Slot >= 0) {
    BringToFront(Slot);
    return Slot;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(SETTINGSDATA), (VOID **)&D))) {
    return -1;
  }
  ZeroMem(D, sizeof(*D));
  D->Sel = 1;

  Slot = NewWin(W_SETTINGS, 62 * gCW, 28 * gCH, D);
  if (Slot < 0) {
    gBS->FreePool(D);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// App: System Monitor
// ---------------------------------------------------------------
//
typedef struct {
  UINTN  Ticks;
} MONITORDATA;

STATIC
BOOLEAN
VolSpace(
  UINTN   Vol,
  UINT64  *Total,
  UINT64  *Free
  )
{
  EFI_FILE_SYSTEM_INFO  *Info = NULL;
  UINTN                 Size = 0;
  BOOLEAN               Ok = FALSE;

  *Total = 0;
  *Free = 0;
  if (Vol >= gVolCount) {
    return FALSE;
  }
  if (gVols[Vol].Root->GetInfo(gVols[Vol].Root, &gEfiFileSystemInfoGuid, &Size, NULL) == EFI_BUFFER_TOO_SMALL &&
      !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Info))) {
    if (!EFI_ERROR(gVols[Vol].Root->GetInfo(gVols[Vol].Root, &gEfiFileSystemInfoGuid, &Size, Info))) {
      *Total = Info->VolumeSize;
      *Free = Info->FreeSpace;
      Ok = TRUE;
    }
    gBS->FreePool(Info);
  }
  return Ok;
}

STATIC
VOID
MonitorBar(
  INT32   X,
  INT32   Y,
  INT32   W,
  INT32   H,
  UINT64  Used,
  UINT64  Total
  )
{
  INT32   FillW;
  UINT32  Color;

  Fill(X, Y, W, H, gTheme.SurfaceAlt);
  Fill(X, Y, W, gS, C_BORDER);

  if (Total == 0) {
    return;
  }
  FillW = (INT32)((Used * (UINT64)W) / Total);
  if (FillW < 0) {
    FillW = 0;
  }
  if (FillW > W) {
    FillW = W;
  }

  Color = gTheme.Accent;
  if (Total != 0 && (Used * 100) / Total > 88) {
    Color = 0xE0604A;
  }
  Fill(X + gS, Y + gS, Imax(0, FillW - gS), H - 2 * gS, Color);
}

STATIC
VOID
DrawMonitor(
  INT32       Slot,
  CONST RECT  *C
  )
{
  UINT64     FreeMb;
  UINT64     TotalMb;
  UINT64     Total;
  UINT64     Free;
  UINT64     Used;
  INT32      X = C->X0 + 7 * gS;
  INT32      Y = C->Y0 + 4 * gS;
  CHAR16     T[96];
  UINTN      I;
  UINTN      Up = (gTicksPerSec > 0) ? (gTicks / gTicksPerSec) : 0;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  DrawText(X, TextY(Y), L"SYSTEM MONITOR", gTheme.Accent);
  Y += 2 * gCH;

  GuiMemTotals(&FreeMb, &TotalMb);
  Used = (TotalMb > FreeMb) ? (TotalMb - FreeMb) : 0;
  UnicodeSPrint(T, sizeof(T), L"Memory   %lu MB free of %lu MB", FreeMb, TotalMb);
  DrawText(X, TextY(Y), T, C_TEXT);
  MonitorBar(X, Y + gCH, C->X1 - X - 8 * gS, 2 * gS + 4, Used, TotalMb);
  Y += 3 * gCH;

  UnicodeSPrint(T, sizeof(T), L"Uptime   %u:%02u:%02u", (UINT32)(Up / 3600), (UINT32)((Up / 60) % 60), (UINT32)(Up % 60));
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Windows  %u of %u    Drives %u", (UINT32)gWinCount, (UINT32)GUI_MAX_WINS, (UINT32)gVolCount);
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Mouse    %u events    PS/2 %s", (UINT32)(gPtrEventsRel + gPtrEventsAbs), gPs2Ok ? L"on" : L"off");
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += 2 * gCH;

  DrawText(X, TextY(Y), L"STORAGE", gTheme.Accent);
  Y += gCH + 2 * gS;

  for (I = 0; I < gVolCount && I < 5; I++) {
    if (!VolSpace(I, &Total, &Free)) {
      continue;
    }
    Used = (Total > Free) ? (Total - Free) : 0;

    UnicodeSPrint(T, sizeof(T), L"%c:  ", DriveLetter(I));
    DrawText(X, TextY(Y), T, C_TEXT);

    UnicodeSPrint(T, sizeof(T), L"%u MB free of %u MB", (UINT32)(Free / 1048576ULL), (UINT32)(Total / 1048576ULL));
    DrawText(X + 4 * gCW, TextY(Y), T, C_DIM);
    MonitorBar(X, Y + gCH, C->X1 - X - 8 * gS, 2 * gS + 4, Used, Total);
    Y += 2 * gCH + gS;
  }

  DrawTextN(X, TextY(C->Y1 - 3 * gCH), L"Per-core CPU load is not reported by the firmware.", 50, C_DIM);
}

STATIC
INT32
OpenMonitor(
  VOID
  )
{
  MONITORDATA  *D;
  INT32        Slot = FindWin(W_MONITOR);

  if (Slot >= 0) {
    BringToFront(Slot);
    return Slot;
  }
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(MONITORDATA), (VOID **)&D))) {
    return -1;
  }
  ZeroMem(D, sizeof(*D));
  Slot = NewWin(W_MONITOR, 52 * gCW, 21 * gCH, D);
  if (Slot < 0) {
    gBS->FreePool(D);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// App: Browser
// ---------------------------------------------------------------
//
typedef struct {
  CHAR16   Url[MAX_PATH];
  CHAR16   Msg[96];
  CHAR16   *Text;
  UINTN    Len;
  INT32    Top;
  BOOLEAN  Busy;
} BROWSERDATA;

#define HTML_MAX_LINES  (96 * 1024)

STATIC
VOID
BrowserFree(
  INT32  Slot
  )
{
  BROWSERDATA  *B = (BROWSERDATA *)gWins[Slot].Data;

  if (B != NULL && B->Text != NULL) {
    gBS->FreePool(B->Text);
    B->Text = NULL;
  }
}

STATIC
VOID
HtmlPut(
  BROWSERDATA  *B,
  CHAR16       Ch
  )
{
  if (B->Len + 2 >= HTML_MAX_LINES) {
    return;
  }
  B->Text[B->Len++] = Ch;
}

STATIC
VOID
HtmlNewLine(
  BROWSERDATA  *B
  )
{
  if (B->Len > 0 && B->Text[B->Len - 1] != L'\n') {
    HtmlPut(B, L'\n');
  }
}

STATIC
VOID
HtmlSpace(
  BROWSERDATA  *B
  )
{
  if (B->Len > 0 && B->Text[B->Len - 1] != L' ' && B->Text[B->Len - 1] != L'\n') {
    HtmlPut(B, L' ');
  }
}

//
// Turn simple HTML into readable text. Tags are removed, block tags make
// new lines, script and style content is dropped, and a few entities are
// decoded. This is deliberately small: it reads pages, it is not a full
// HTML engine.
//
STATIC
VOID
HtmlToText(
  BROWSERDATA  *B,
  CONST CHAR8  *Html,
  UINTN        Len
  )
{
  UINTN   I = 0;
  UINTN   Col = 0;
  BOOLEAN InTag = FALSE;
  BOOLEAN Skip = FALSE;
  CHAR8   Tag[16];
  UINTN   TagLen = 0;
  CHAR8   Low;
  UINTN   Wrap = 88;

  B->Len = 0;

  while (I < Len && B->Len + 2 < HTML_MAX_LINES) {
    CHAR8  C = Html[I];

    if (InTag) {
      if (C == '>') {
        InTag = FALSE;
        Tag[TagLen] = 0;

        if (AsciiStrCmp(Tag, "script") == 0 || AsciiStrCmp(Tag, "style") == 0) {
          Skip = TRUE;
        } else if (AsciiStrCmp(Tag, "/script") == 0 || AsciiStrCmp(Tag, "/style") == 0) {
          Skip = FALSE;
        } else if (
                   AsciiStrCmp(Tag, "p") == 0 || AsciiStrCmp(Tag, "/p") == 0 ||
                   AsciiStrCmp(Tag, "br") == 0 || AsciiStrCmp(Tag, "br/") == 0 ||
                   AsciiStrCmp(Tag, "div") == 0 || AsciiStrCmp(Tag, "/div") == 0 ||
                   AsciiStrCmp(Tag, "tr") == 0 || AsciiStrCmp(Tag, "/tr") == 0 ||
                   AsciiStrCmp(Tag, "h1") == 0 || AsciiStrCmp(Tag, "h2") == 0 || AsciiStrCmp(Tag, "h3") == 0 ||
                   AsciiStrCmp(Tag, "/h1") == 0 || AsciiStrCmp(Tag, "/h2") == 0 || AsciiStrCmp(Tag, "/h3") == 0 ||
                   AsciiStrCmp(Tag, "title") == 0 || AsciiStrCmp(Tag, "/title") == 0 ||
                   AsciiStrCmp(Tag, "ul") == 0 || AsciiStrCmp(Tag, "/ul") == 0 ||
                   AsciiStrCmp(Tag, "table") == 0 || AsciiStrCmp(Tag, "/table") == 0)
        {
          HtmlNewLine(B);
          Col = 0;
        } else if (AsciiStrCmp(Tag, "li") == 0) {
          HtmlNewLine(B);
          HtmlPut(B, L'-');
          HtmlPut(B, L' ');
          Col = 2;
        } else if (AsciiStrCmp(Tag, "hr") == 0) {
          HtmlNewLine(B);
          while (Col++ < 40) {
            HtmlPut(B, L'-');
          }
          HtmlNewLine(B);
          Col = 0;
        }
        TagLen = 0;
      } else if (TagLen < sizeof(Tag) - 1) {
        Low = C;
        if (Low >= 'A' && Low <= 'Z') {
          Low = (CHAR8)(Low - 'A' + 'a');
        }
        // Keep the tag name only; stop before attributes and spaces.
        if (Low == '/' || (Low >= 'a' && Low <= 'z') || (Low >= '0' && Low <= '9')) {
          if (TagLen == 0 && Low == ' ') {
            ;
          } else if (TagLen < 12) {
            Tag[TagLen++] = Low;
          }
        }
      }
      I++;
      continue;
    }

    if (C == '<') {
      InTag = TRUE;
      TagLen = 0;
      Tag[0] = 0;
      I++;
      continue;
    }

    if (Skip) {
      I++;
      continue;
    }

    if (C == '&') {
      if (AsciiStrnCmp(Html + I, "&amp;", 5) == 0) {
        HtmlPut(B, L'&');
        I += 5;
        Col++;
        continue;
      }
      if (AsciiStrnCmp(Html + I, "&lt;", 4) == 0) {
        HtmlPut(B, L'<');
        I += 4;
        Col++;
        continue;
      }
      if (AsciiStrnCmp(Html + I, "&gt;", 4) == 0) {
        HtmlPut(B, L'>');
        I += 4;
        Col++;
        continue;
      }
      if (AsciiStrnCmp(Html + I, "&quot;", 6) == 0) {
        HtmlPut(B, L'"');
        I += 6;
        Col++;
        continue;
      }
      if (AsciiStrnCmp(Html + I, "&nbsp;", 6) == 0) {
        HtmlSpace(B);
        I += 6;
        Col++;
        continue;
      }
      if (AsciiStrnCmp(Html + I, "&#39;", 5) == 0) {
        HtmlPut(B, L'\'');
        I += 5;
        Col++;
        continue;
      }
    }

    if (C == '\r') {
      I++;
      continue;
    }
    if (C == '\n' || C == '\t' || C == ' ') {
      HtmlSpace(B);
      I++;
      continue;
    }

    if (C < 32) {
      I++;
      continue;
    }

    HtmlPut(B, (CHAR16)C);
    Col++;
    I++;

    if (Col >= Wrap) {
      HtmlNewLine(B);
      Col = 0;
    }
  }

}

STATIC
BOOLEAN
ParseUrl(
  CONST CHAR16  *In,
  CHAR16        *Host,
  UINT16        *Port,
  CHAR8         *Path,
  UINTN         PathMax
  )
{
  CONST CHAR16  *P = In;
  UINTN         I = 0;
  UINTN         J = 0;
  UINT32        Num = 0;

  while (*P == L' ') {
    P++;
  }

  if (PrefixMatch(P, L"https://")) {
    return FALSE;               // TLS is not available in this UEFI client
  }
  if (PrefixMatch(P, L"http://")) {
    P += 7;
  }

  while (*P != L'\0' && *P != L'/' && *P != L':' && J < 60) {
    Host[J++] = *P++;
  }
  Host[J] = L'\0';
  if (J == 0) {
    return FALSE;
  }

  *Port = 80;
  if (*P == L':') {
    P++;
    while (*P >= L'0' && *P <= L'9') {
      Num = Num * 10 + (UINT32)(*P - L'0');
      P++;
    }
    *Port = (UINT16)Num;
  }

  if (*P == L'\0') {
    Path[0] = '/';
    Path[1] = '\0';
    return TRUE;
  }
  if (*P != L'/') {
    return FALSE;
  }

  while (*P != L'\0' && I + 1 < PathMax) {
    Path[I++] = (CHAR8)*P++;
  }
  Path[I] = '\0';
  return TRUE;
}

STATIC
VOID
BrowserGo(
  INT32  Slot
  )
{
  BROWSERDATA  *B = (BROWSERDATA *)gWins[Slot].Data;
  CHAR16       Host[64];
  UINT16       Port;
  CHAR8        Path[512];
  CHAR8        *Raw = NULL;

  if (!ParseUrl(B->Url, Host, &Port, Path, sizeof(Path))) {
    StrCpyS(B->Msg, 96, L"Only http:// addresses work. TLS (https) is not available.");
    InvalClient(Slot);
    return;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, NET_HTTP_MAX, (VOID **)&Raw))) {
    StrCpyS(B->Msg, 96, L"Out of memory");
    InvalClient(Slot);
    return;
  }

  B->Busy = TRUE;
  StrCpyS(B->Msg, 96, L"Loading...");
  InvalClient(Slot);
  GuiRender();

  NetHttpGet(Host, Port, Path, Raw, NET_HTTP_MAX, B->Msg, sizeof(B->Msg));
  HtmlToText(B, Raw, AsciiStrLen(Raw));
  gBS->FreePool(Raw);

  B->Top = 0;
  B->Busy = FALSE;
  InvalWin(Slot);
}

STATIC
VOID
DrawBrowser(
  INT32       Slot,
  CONST RECT  *C,
  BOOLEAN     Focused
  )
{
  BROWSERDATA  *B = (BROWSERDATA *)gWins[Slot].Data;
  INT32        ToolH = gCH + 6 * gS;
  INT32        StatH = gCH + 4 * gS;
  INT32        X0 = C->X0 + 5 * gS;
  INT32        Y0 = C->Y0 + ToolH + 3 * gS;
  INT32        X1 = C->X1 - 5 * gS;
  INT32        Y1 = C->Y1 - StatH;
  INT32        Rows;
  INT32        I;
  INT32        Line = 0;
  UINTN        Pos = 0;
  UINTN        End;
  UINTN        K;
  CHAR16       T[96];

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  // URL bar
  Sunken(C->X0 + 4 * gS, C->Y0 + 3 * gS, C->X1 - C->X0 - 4 * gS - 8 * gCW - 4 * gS, ToolH, C_SURF);
  DrawTextN(C->X0 + 7 * gS, TextY(C->Y0 + 3 * gS + gS), B->Url, 40, C_TEXT);
  Button(C->X1 - 8 * gCW - 5 * gS, C->Y0 + 3 * gS, 8 * gCW, ToolH, L"Go", FALSE);

  // Page area
  Sunken(X0, Y0, X1 - X0, Y1 - Y0, C_SURF);

  Rows = Imax(1, (Y1 - Y0 - 2 * gS) / gCH);
  if (B->Len == 0) {
    DrawText(X0 + 3 * gS, TextY(Y0 + 3 * gS), L"Type an address and press Enter.", C_DIM);
    DrawText(X0 + 3 * gS, TextY(Y0 + 3 * gS + gCH), L"Example: http://example.com/", C_DIM);
  } else {
    for (I = 0; I < (INT32)B->Top && Pos < B->Len; I++) {
      End = Pos;
      while (End < B->Len && B->Text[End] != L'\n') {
        End++;
      }
      Pos = (End < B->Len) ? End + 1 : End;
    }

    for (I = 0; I < Rows && Pos < B->Len; I++) {
      End = Pos;
      while (End < B->Len && B->Text[End] != L'\n') {
        End++;
      }
      for (K = 0; K + Pos < End && K < 110; K++) {
        DrawGlyph(X0 + 3 * gS + (INT32)K * gCW, TextY(Y0 + 2 * gS + I * gCH), B->Text[Pos + K], C_TEXT);
      }
      Pos = (End < B->Len) ? End + 1 : End;
    }

    Line = B->Top + Rows;
    if (Line > (INT32)B->Top + Rows) {
      Line = B->Top + Rows;
    }
  }

  UnicodeSPrint(T, sizeof(T), L"line %u   F5 reload   Up/Down scroll", (UINT32)(B->Top + 1));
  DrawText(C->X1 - (INT32)StrLen(T) * gCW - 4 * gS, TextY(C->Y1 - StatH + gS), T, C_DIM);

  {
    INT32  MaxCh = (C->X1 - C->X0 - 16 * gS - (INT32)StrLen(T) * gCW) / gCW;

    if (MaxCh < 10) {
      MaxCh = 10;
    }
    DrawTextN(C->X0 + 5 * gS, TextY(C->Y1 - StatH + gS), B->Msg, (UINTN)MaxCh, Focused ? gTheme.Accent : C_DIM);
  }
}

STATIC
VOID
BrowserKey(
  INT32         Slot,
  EFI_INPUT_KEY *Key
  )
{
  BROWSERDATA  *B = (BROWSERDATA *)gWins[Slot].Data;
  UINTN        Len = StrLen(B->Url);

  if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
    BrowserGo(Slot);
    return;
  }
  if (Key->UnicodeChar == CHAR_BACKSPACE) {
    if (Len > 0) {
      B->Url[Len - 1] = L'\0';
      InvalClient(Slot);
    }
    return;
  }
  if (Key->UnicodeChar >= L' ' && Key->UnicodeChar <= L'~' && Len < MAX_PATH - 2) {
    B->Url[Len] = Key->UnicodeChar;
    B->Url[Len + 1] = L'\0';
    InvalClient(Slot);
    return;
  }

  if (Key->ScanCode == SCAN_UP && B->Top > 0) {
    B->Top--;
  } else if (Key->ScanCode == SCAN_DOWN) {
    B->Top++;
  } else if (Key->ScanCode == SCAN_PAGE_UP) {
    B->Top = (B->Top > 15) ? B->Top - 15 : 0;
  } else if (Key->ScanCode == SCAN_PAGE_DOWN) {
    B->Top += 15;
  } else if (Key->ScanCode == SCAN_HOME) {
    B->Top = 0;
  } else if (Key->ScanCode == SCAN_F5) {
    BrowserGo(Slot);
    return;
  } else {
    return;
  }

  InvalClient(Slot);
}

STATIC
VOID
BrowserClick(
  INT32       Slot,
  CONST RECT  *C,
  INT32       Px,
  INT32       Py
  )
{
  INT32  ToolH = gCH + 6 * gS;

  if (Py < C->Y0 + ToolH + 6 * gS) {
    if (Px >= C->X1 - 8 * gCW - 5 * gS) {
      BrowserGo(Slot);
    }
    return;
  }

  if (Py < C->Y1 - (gCH + 4 * gS)) {
    InvalClient(Slot);
  }
}

STATIC
INT32
OpenBrowser(
  CONST CHAR16  *Url
  )
{
  BROWSERDATA  *B;
  INT32        Slot = FindWin(W_BROWSER);

  if (Slot >= 0) {
    B = (BROWSERDATA *)gWins[Slot].Data;
    if (Url != NULL && Url[0] != L'\0') {
      StrCpyS(B->Url, MAX_PATH, Url);
      BringToFront(Slot);
      BrowserGo(Slot);
    } else {
      BringToFront(Slot);
    }
    return Slot;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(BROWSERDATA), (VOID **)&B))) {
    return -1;
  }
  ZeroMem(B, sizeof(*B));
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, HTML_MAX_LINES * sizeof(CHAR16), (VOID **)&B->Text))) {
    gBS->FreePool(B);
    return -1;
  }
  B->Text[0] = L'\0';
  StrCpyS(B->Url, MAX_PATH, (Url != NULL && Url[0] != L'\0') ? Url : L"http://example.com/");
  StrCpyS(B->Msg, 96, L"Ready");

  Slot = NewWin(W_BROWSER, 76 * gCW, 26 * gCH, B);
  if (Slot < 0) {
    gBS->FreePool(B->Text);
    gBS->FreePool(B);
  } else if (Url != NULL && Url[0] != L'\0') {
    BrowserGo(Slot);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// App: Network status
// ---------------------------------------------------------------
//
typedef struct {
  HYNETINFO  Info;
} NETVIEW;

STATIC
VOID
DrawNet(
  INT32       Slot,
  CONST RECT  *C
  )
{
  NETVIEW  *V = (NETVIEW *)gWins[Slot].Data;
  HYNETINFO *N = &V->Info;
  INT32    X = C->X0 + 7 * gS;
  INT32    Y = C->Y0 + 4 * gS;
  CHAR16   T[100];
  CHAR16   Ip[24];

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  DrawText(X, TextY(Y), L"NETWORK", gTheme.Accent);
  Button(C->X1 - 12 * gCW - 4 * gS, C->Y0 + 3 * gS, 12 * gCW, gCH + 4 * gS, L"Refresh", FALSE);
  Y += 2 * gCH;

  if (!N->Present) {
    DrawText(X, TextY(Y), L"No UEFI network adapter found.", C_TEXT);
    Y += gCH + 4 * gS;
    DrawTextN(X, TextY(Y), L"A Wi-Fi card needs a UEFI driver from the laptop maker.", 58, C_DIM);
    Y += gCH;
    DrawTextN(X, TextY(Y), L"Use a wired adapter, or a phone with USB tethering on.", 58, C_DIM);
    return;
  }

  UnicodeSPrint(T, sizeof(T), L"Adapters   %u", (UINT32)N->Count);
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Hardware   %s", N->Name);
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"MAC        ");
  NetMacText(N->Mac, Ip, sizeof(Ip));
  DrawText(X, TextY(Y), T, C_TEXT);
  DrawText(X + 12 * gCW, TextY(Y), Ip, C_DIM);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Link       %s", N->LinkUp ? L"up" : L"down");
  DrawText(X, TextY(Y), T, N->LinkUp ? 0x2FA36B : 0xC04030);
  Y += gCH;

  if (N->HasIp) {
    NetIpText(&N->Ip, Ip, sizeof(Ip));
  } else {
    StrCpyS(Ip, 24, L"not configured");
  }
  UnicodeSPrint(T, sizeof(T), L"IPv4       %s", Ip);
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  if (N->HasIp) {
    NetIpText(&N->Mask, Ip, sizeof(Ip));
  } else {
    StrCpyS(Ip, 24, L"-");
  }
  UnicodeSPrint(T, sizeof(T), L"Mask       %s", Ip);
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Mode       %s", (N->Policy == Ip4Config2PolicyDhcp) ? L"DHCP" : L"Static");
  DrawText(X, TextY(Y), T, C_TEXT);
  Y += gCH;

  if (N->DnsCount > 0) {
    NetIpText(&N->Dns[0], Ip, sizeof(Ip));
    UnicodeSPrint(T, sizeof(T), L"DNS        %s", Ip);
    DrawText(X, TextY(Y), T, C_TEXT);
  } else {
    DrawText(X, TextY(Y), L"DNS        not set by firmware", C_DIM);
  }
  Y += 2 * gCH;

  DrawTextN(X, TextY(Y), L"Names are resolved with the firmware DNS service.", 58, C_DIM);
  Y += gCH;
  DrawTextN(X, TextY(Y), L"HyNIX has no Wi-Fi or WPA driver of its own yet.", 58, C_DIM);
}

STATIC
INT32
OpenNetwork(
  VOID
  )
{
  NETVIEW  *V;
  INT32    Slot = FindWin(W_NET);

  if (Slot >= 0) {
    V = (NETVIEW *)gWins[Slot].Data;
    NetQuery(&V->Info);
    BringToFront(Slot);
    InvalClient(Slot);
    return Slot;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(NETVIEW), (VOID **)&V))) {
    return -1;
  }
  ZeroMem(V, sizeof(*V));
  NetQuery(&V->Info);

  Slot = NewWin(W_NET, 58 * gCW, 20 * gCH, V);
  if (Slot < 0) {
    gBS->FreePool(V);
  }
  return Slot;
}

STATIC
VOID
NetKey(
  INT32         Slot,
  EFI_INPUT_KEY *Key
  )
{
  NETVIEW  *V = (NETVIEW *)gWins[Slot].Data;

  if (Key->ScanCode == SCAN_F5 || Key->UnicodeChar == L'r' || Key->UnicodeChar == L'R') {
    gNetTryDhcp = TRUE;
    NetQuery(&V->Info);
    gNetTryDhcp = FALSE;
    gNetLink = (BOOLEAN)(V->Info.Present && V->Info.LinkUp);
    InvalAll();
    InvalClient(Slot);
  }
}

STATIC
VOID
NetClick(
  INT32       Slot,
  CONST RECT  *C,
  INT32       Px,
  INT32       Py
  )
{
  NETVIEW  *V = (NETVIEW *)gWins[Slot].Data;

  if (Px >= C->X1 - 12 * gCW - 4 * gS && Py <= C->Y0 + gCH + 8 * gS) {
    gNetTryDhcp = TRUE;
    NetQuery(&V->Info);
    gNetTryDhcp = FALSE;
    gNetLink = (BOOLEAN)(V->Info.Present && V->Info.LinkUp);
    InvalAll();
    InvalClient(Slot);
  }
}

//
// ---------------------------------------------------------------
// App: Install HyNIX
// ---------------------------------------------------------------
//
typedef struct {
  INT32    Sel;
  INT32    Top;
  BOOLEAN  Entry;
  BOOLEAN  Armed;
  UINTN    ArmedTick;
  CHAR16   Msg[120];
} INSTALLVIEW;

STATIC
VOID
DrawInstall(
  INT32       Slot,
  CONST RECT  *C
  )
{
  INSTALLVIEW  *V = (INSTALLVIEW *)gWins[Slot].Data;
  INT32        X = C->X0 + 6 * gS;
  INT32        Y = C->Y0 + 3 * gS;
  INT32        RowH = gCH + 6 * gS;
  INT32        Rows;
  UINTN        I;
  CHAR16       T[120];
  CHAR16       Size[24];

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  DrawText(X, TextY(Y), L"INSTALL HYNIX", gTheme.Accent);
  Y += gCH + 4 * gS;

  DrawTextN(X, TextY(Y), L"Files only. HyNIX never formats, repartitions or deletes.", 66, C_TEXT);
  Y += gCH;
  DrawTextN(X, TextY(Y), L"Choose a FAT32 partition or a USB stick.", 66, C_DIM);
  Y += gCH + 6 * gS;

  Rows = (C->Y1 - Y - 10 * gCH) / RowH;
  if (Rows < 2) {
    Rows = 2;
  }

  for (I = (UINTN)V->Top; I < gPartCount && (INT32)(I - (UINTN)V->Top) < Rows; I++) {
    INT32    RowY = Y + (INT32)(I - (UINTN)V->Top) * RowH;
    BOOLEAN  Hot = (BOOLEAN)((INT32)I == V->Sel);

    if (Hot) {
      Fill(C->X0 + 4 * gS, RowY - gS, C->X1 - C->X0 - 8 * gS, RowH, gTheme.SurfaceAlt);
      Fill(C->X0 + 4 * gS, RowY - gS, 2 * gS, RowH, gTheme.Accent);
    }

    FmtSize(gParts[I].Size, Size, sizeof(Size));
    UnicodeSPrint(T, sizeof(T), L"%u.  %s", (UINT32)(I + 1), gParts[I].Label);
    DrawText(C->X0 + 9 * gS, TextY(RowY), T, C_TEXT);

    UnicodeSPrint(T, sizeof(T), L"%s%s%s", Size,
                  gParts[I].Removable ? L"  USB" : L"",
                  gParts[I].ReadOnly ? L"  read only" : L"");
    DrawText(C->X1 - 7 * gS - (INT32)StrLen(T) * gCW, TextY(RowY), T, C_DIM);
  }

  Y = C->Y1 - 8 * gCH;

  if (gPartCount > 0) {
    DrawText(X, TextY(Y), V->Entry ? L"[x] Add a UEFI boot entry" : L"[ ] Add a UEFI boot entry", C_TEXT);
    Y += gCH;
  } else {
    DrawText(X, TextY(Y), L"No install target found.", C_TEXT);
    Y += gCH;
  }

  if (V->Armed) {
    Button(X, Y, 20 * gCW, gCH + 4 * gS, L"Confirm install", FALSE);
  } else {
    Button(X, Y, 20 * gCW, gCH + 4 * gS, L"Install", FALSE);
  }

  if (V->Msg[0] != L'\0') {
    DrawTextN(X + 22 * gCW, TextY(Y + 2 * gS), V->Msg, 60, gTheme.Accent);
  } else {
    DrawTextN(X + 22 * gCW, TextY(Y + 2 * gS), L"Click Install twice to confirm", 50, C_DIM);
  }
}

STATIC
VOID
InstallRun(
  INT32  Slot
  )
{
  INSTALLVIEW  *V = (INSTALLVIEW *)gWins[Slot].Data;
  EFI_STATUS   Status;
  BOOLEAN      Entry = FALSE;

  if (V->Sel < 0 || (UINTN)V->Sel >= gPartCount) {
    StrCpyS(V->Msg, 120, L"No partition selected");
    return;
  }

  Status = InstallToPartition((UINTN)V->Sel, V->Entry, &Entry, V->Msg, sizeof(V->Msg));
  if (!EFI_ERROR(Status)) {
    Notify(V->Msg);
  } else {
    Notify(L"Install failed. Nothing was formatted.");
  }
  V->Armed = FALSE;
  InvalClient(Slot);
}

STATIC
VOID
InstallClick(
  INT32       Slot,
  CONST RECT  *C,
  INT32       Px,
  INT32       Py
  )
{
  INSTALLVIEW  *V = (INSTALLVIEW *)gWins[Slot].Data;
  INT32        Y = C->Y0 + 3 * gS + 2 * gCH + 10 * gS;
  INT32        RowH = gCH + 6 * gS;
  INT32        Rows = (C->Y1 - Y - 10 * gCH) / RowH;
  INT32        ButtonY = C->Y1 - 7 * gCH;
  INT32        I;

  if (Rows < 2) {
    Rows = 2;
  }

  for (I = 0; I < Rows; I++) {
    INT32  RowY = Y + I * RowH;
    if (Py >= RowY - gS && Py < RowY - gS + RowH) {
      if ((INT32)V->Top + I < (INT32)gPartCount) {
        V->Sel = V->Top + I;
        V->Armed = FALSE;
        InvalClient(Slot);
      }
      return;
    }
  }

  if (Py >= C->Y1 - 8 * gCH && Py < C->Y1 - 6 * gCH) {
    V->Entry = (BOOLEAN)!V->Entry;
    V->Armed = FALSE;
    InvalClient(Slot);
    return;
  }

  if (Px >= C->X0 + 6 * gS && Px < C->X0 + 26 * gCW &&
      Py >= ButtonY && Py < ButtonY + gCH + 6 * gS) {
    if (!V->Armed) {
      V->Armed = TRUE;
      V->ArmedTick = gTicks;
      StrCpyS(V->Msg, 120, L"Click again to copy files");
      InvalClient(Slot);
    } else {
      InstallRun(Slot);
    }
  }
}

STATIC
VOID
InstallKey(
  INT32         Slot,
  EFI_INPUT_KEY *Key
  )
{
  INSTALLVIEW  *V = (INSTALLVIEW *)gWins[Slot].Data;

  if (Key->ScanCode == SCAN_UP && V->Sel > 0) {
    V->Sel--;
    if (V->Sel < V->Top) {
      V->Top = V->Sel;
    }
  } else if (Key->ScanCode == SCAN_DOWN && (UINTN)(V->Sel + 1) < gPartCount) {
    V->Sel++;
  } else if (Key->UnicodeChar == L' ') {
    V->Entry = (BOOLEAN)!V->Entry;
  } else if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
    if (V->Armed) {
      InstallRun(Slot);
    } else {
      V->Armed = TRUE;
      V->ArmedTick = gTicks;
      StrCpyS(V->Msg, 120, L"Press Enter again to confirm");
    }
  } else {
    return;
  }

  InvalClient(Slot);
}

STATIC
INT32
OpenInstaller(
  VOID
  )
{
  INSTALLVIEW  *V;
  INT32        Slot = FindWin(W_INSTALL);

  if (Slot >= 0) {
    BringToFront(Slot);
    return Slot;
  }

  InstallScan();

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(INSTALLVIEW), (VOID **)&V))) {
    return -1;
  }
  ZeroMem(V, sizeof(*V));
  V->Entry = TRUE;
  if (gPartCount > 0) {
    V->Entry = gParts[0].Removable ? FALSE : TRUE;
  }

  Slot = NewWin(W_INSTALL, 66 * gCW, 22 * gCH, V);
  if (Slot < 0) {
    gBS->FreePool(V);
  }
  return Slot;
}
