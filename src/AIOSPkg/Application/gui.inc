//
// =====================================================================
//  HyNIX desktop (GUI).  This file is #included from main.c.
//
//  Everything is drawn into a back buffer and sent to the screen with
//  the UEFI Graphics Output Protocol (GOP).  The Terminal window runs
//  the real HyCORE shell: while the desktop is open, the shell console
//  output is redirected into a character grid that the window draws.
//
//  Design: dark chrome, light content, one accent colour. The theme can
//  be switched in Settings (dark/light, wallpaper, accent, clock).
//
//  Keys:  F1 = launcher   F2 = keyboard mouse   F3 = next window
//         F4 = close window   F10 = back to the HyCORE shell
// =====================================================================
//

#define GUI_MAX_WINS  8
#define NOTE_MAX      16384
#define FILES_MAX     200
#define DBL_TICKS     120
#define VC_MAX_COLS   100
#define VC_MAX_ROWS   40

//
// ---- theme and settings ----
//
typedef struct {
  BOOLEAN  Dark;
  INT32    Wall;
  INT32    Accent;
  BOOLEAN  Seconds;
  BOOLEAN  Notif;
  BOOLEAN  FastBoot;
} HYSETTINGS;

STATIC HYSETTINGS  gCfg = { TRUE, 0, 0, TRUE, TRUE, FALSE };
STATIC BOOLEAN     gNetLink = FALSE;

typedef struct {
  UINT32  Desk0;
  UINT32  Desk1;
  UINT32  Desk2;
  UINT32  Face;
  UINT32  Surface;
  UINT32  SurfaceAlt;
  UINT32  Text;
  UINT32  Dim;
  UINT32  Border;
  UINT32  Chrome0;
  UINT32  Chrome1;
  UINT32  ChromeText;
  UINT32  ChromeDim;
  UINT32  Accent;
  UINT32  OnAccent;
  UINT32  Menu;
  UINT32  MenuHot;
} THEME;

STATIC THEME  gTheme;

STATIC CONST UINT32   gAccents[4] = { 0x2FD3C0, 0x4A93FF, 0xA98BFA, 0xF0A24C };
STATIC CONST CHAR16  *gAccentNames[4] = { L"Teal", L"Blue", L"Violet", L"Amber" };
STATIC CONST CHAR16  *gWallNames[3] = { L"Aurora", L"Slate", L"Midnight" };

STATIC
VOID
ApplyTheme(
  VOID
  )
{
  gTheme.Accent = gAccents[gCfg.Accent & 3];
  gTheme.OnAccent = 0xFFFFFF;

  if (gCfg.Dark) {
    gTheme.Desk0 = 0x0A0E18;
    gTheme.Desk1 = 0x141C2E;
    gTheme.Desk2 = 0x080B12;
    gTheme.Face = 0x1B2231;
    gTheme.Surface = 0x141A26;
    gTheme.SurfaceAlt = 0x273144;
    gTheme.Text = 0xE7EDF8;
    gTheme.Dim = 0x93A1BA;
    gTheme.Border = 0x2E394E;
    gTheme.Chrome0 = 0x0C111D;
    gTheme.Chrome1 = 0x18202F;
    gTheme.ChromeText = 0xEEF3FB;
    gTheme.ChromeDim = 0x93A3BE;
    gTheme.Menu = 0x111827;
    gTheme.MenuHot = 0x212D44;
  } else {
    gTheme.Desk0 = 0xE7EEF8;
    gTheme.Desk1 = 0xC5D7EF;
    gTheme.Desk2 = 0xF2F7FD;
    gTheme.Face = 0xF5F8FD;
    gTheme.Surface = 0xFFFFFF;
    gTheme.SurfaceAlt = 0xE4EDF9;
    gTheme.Text = 0x1A2333;
    gTheme.Dim = 0x5D6C85;
    gTheme.Border = 0xC9D5E6;
    gTheme.Chrome0 = 0x1B2334;
    gTheme.Chrome1 = 0x2A3852;
    gTheme.ChromeText = 0xF4F8FE;
    gTheme.ChromeDim = 0xAEBFD8;
    gTheme.Menu = 0xFFFFFF;
    gTheme.MenuHot = 0xE2ECFA;
  }
}

#define C_DESK    (gTheme.Desk0)
#define C_FACE    (gTheme.Face)
#define C_HI      0xFFFFFF
#define C_SH      0x6A7891
#define C_DK      0x2A3242
#define C_BLACK   (gTheme.Text)
#define C_NAVY    (gTheme.Accent)
#define C_WHITE   0xFFFFFF
#define C_TEXT    (gTheme.Text)
#define C_DIM     (gTheme.Dim)
#define C_SURF    (gTheme.Surface)
#define C_BORDER  (gTheme.Border)
#define C_CHROME  (gTheme.Chrome0)
#define C_MENU    (gTheme.Menu)
#define C_TERM    0x0A0C12

//
// 8x8 font for ASCII 32..126 (public-domain font8x8 layout, bit 0 = left pixel)
//
STATIC CONST UINT8  gFont[95][8] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00},
  {0x36,0x36,0x00,0x00,0x00,0x00,0x00,0x00}, {0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00},
  {0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00}, {0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00},
  {0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00}, {0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00},
  {0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00}, {0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00},
  {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, {0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00},
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06}, {0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00},
  {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00}, {0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00},
  {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00},
  {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00},
  {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00},
  {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00},
  {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00},
  {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00}, {0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06},
  {0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00}, {0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00},
  {0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00}, {0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00},
  {0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00}, {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00},
  {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00},
  {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00},
  {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, {0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00},
  {0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00}, {0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00},
  {0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00}, {0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00},
  {0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00}, {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00},
  {0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00}, {0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00},
  {0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00}, {0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00},
  {0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00}, {0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00},
  {0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, {0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00},
  {0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00}, {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00},
  {0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00}, {0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00},
  {0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00}, {0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00},
  {0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00}, {0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00},
  {0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00}, {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF},
  {0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00},
  {0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00}, {0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00},
  {0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00}, {0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00},
  {0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00}, {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F},
  {0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00}, {0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00},
  {0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E}, {0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00},
  {0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00}, {0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00},
  {0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00}, {0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00},
  {0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F}, {0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78},
  {0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00}, {0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00},
  {0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00}, {0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00},
  {0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00}, {0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00},
  {0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00}, {0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F},
  {0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00}, {0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00},
  {0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00}, {0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00},
  {0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00}
};

//
// HyType font data (generated from DejaVu Sans Mono by tools/gen_font.py).
//
#include "hyfont.inc"

STATIC CONST UINT32  gPal16[16] = {
  0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
  0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF
};

STATIC CONST CHAR8 *CONST  gArrow[17] = {
  "X          ",
  "XX         ",
  "X.X        ",
  "X..X       ",
  "X...X      ",
  "X....X     ",
  "X.....X    ",
  "X......X   ",
  "X.......X  ",
  "X........X ",
  "X.....XXXXX",
  "X..X..X    ",
  "X.X X..X   ",
  "XX  X..X   ",
  "X    X..X  ",
  "     X..X  ",
  "      XX   "
};

typedef struct {
  INT32  X0;
  INT32  Y0;
  INT32  X1;
  INT32  Y1;
} RECT;

typedef enum {
  W_TERM = 0,
  W_FILES,
  W_NOTE,
  W_SYSINFO,
  W_ABOUT,
  W_CALC,
  W_SETTINGS,
  W_MONITOR,
  W_BROWSER,
  W_NET,
  W_INSTALL
} WTYPE;

typedef struct {
  CHAR16   Name[48];
  UINT64   Size;
  BOOLEAN  IsDir;
} FENT;

typedef struct {
  UINTN    Vol;
  CHAR16   Path[MAX_PATH];
  FENT     *Ents;
  UINTN    Count;
  UINTN    Sel;
  UINTN    Top;
  CHAR16   Msg[52];        // status line text (empty = show the key hints)
  BOOLEAN  Confirm;        // waiting for y/n before deleting
  CHAR16   Prefix[8];      // type-ahead letters
  UINTN    PrefixTick;
} FILESDATA;

typedef struct {
  CHAR16   *Buf;
  UINTN    Len;
  UINTN    Cur;
  UINTN    Top;
  UINTN    Left;
  UINTN    Vol;
  CHAR16   Path[MAX_PATH];
  BOOLEAN  Dirty;
  CHAR16   Msg[48];
} NOTEDATA;

typedef struct {
  BOOLEAN  Used;
  BOOLEAN  Minimized;
  WTYPE    Type;
  INT32    X;
  INT32    Y;
  INT32    W;
  INT32    H;
  VOID     *Data;
  BOOLEAN  Max;
  INT32    Rx;
  INT32    Ry;
  INT32    Rw;
  INT32    Rh;
} WIN;

typedef struct {
  INT32  TbY;
  INT32  TbH;
  INT32  PathY;
  INT32  ListX;
  INT32  ListY;
  INT32  ListW;
  INT32  ListH;
  INT32  Rows;
  INT32  StatY;
  INT32  ScrollX;
} FLAY;

typedef struct {
  INT32  TbH;
  INT32  TextX;
  INT32  TextY;
  INT32  Cols;
  INT32  Rows;
  INT32  StatY;
} NLAY;

//
// ---- state ----
//
STATIC EFI_GRAPHICS_OUTPUT_PROTOCOL  *gGop = NULL;
STATIC UINT32                        *gScene = NULL;
STATIC UINT32                        *gFrame = NULL;
STATIC INT32                         gSW = 0;
STATIC INT32                         gSH = 0;
STATIC INT32                         gS = 1;
STATIC INT32                         gCW = 8;
STATIC INT32                         gCH = 10;
STATIC INT32                         gB = 2;
STATIC INT32                         gTH = 14;
STATIC INT32                         gTB = 20;

STATIC RECT                          gDirty;
STATIC BOOLEAN                       gHasDirty = FALSE;
STATIC RECT                          gClip;

STATIC WIN                           gWins[GUI_MAX_WINS];
STATIC INT32                         gOrder[GUI_MAX_WINS];
STATIC UINTN                         gWinCount = 0;

STATIC BOOLEAN                       gMenuOpen = FALSE;
STATIC INT32                         gMenuSel = 0;
STATIC BOOLEAN                       gKbMouse = FALSE;
STATIC BOOLEAN                       gPs2Ok = FALSE;
STATIC BOOLEAN                       gNoPs2 = FALSE;
STATIC BOOLEAN                       gKbDrag = FALSE;
STATIC BOOLEAN                       gGuiQuit = FALSE;

STATIC INT32                         gMx = 0;
STATIC INT32                         gMy = 0;
STATIC BOOLEAN                       gBtn = FALSE;
STATIC BOOLEAN                       gPrevBtn = FALSE;
STATIC INT32                         gCurX = -1000;
STATIC INT32                         gCurY = -1000;
STATIC BOOLEAN                       gCursorMoved = FALSE;
STATIC INT32                         gDrag = -1;
STATIC INT32                         gDragDX = 0;
STATIC INT32                         gDragDY = 0;

STATIC UINTN                         gTicks = 0;
STATIC UINTN                         gTicksPerSec = 1000;
STATIC UINTN                         gSecTick = 0;
STATIC UINTN                         gPtrEventsRel = 0;
STATIC UINTN                         gPtrEventsAbs = 0;
STATIC UINTN                         gLastClickTick = 0;
STATIC INT32                         gLastClickX = -1;
STATIC INT32                         gLastClickY = -1;
STATIC UINT8                         gLastSec = 99;

STATIC EFI_SIMPLE_POINTER_PROTOCOL   *gSp[4];
STATIC UINTN                         gSpCount = 0;
STATIC EFI_ABSOLUTE_POINTER_PROTOCOL *gAp[4];
STATIC UINTN                         gApCount = 0;

STATIC CHAR16                        gPending[MAX_PATH];
STATIC CHAR16                        gBootUrl[MAX_PATH];
STATIC BOOLEAN                       gTermDirty = FALSE;

STATIC EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  gVcProto;
STATIC EFI_SIMPLE_TEXT_OUTPUT_MODE      gVcMode;
STATIC CHAR16                           gVcCh[VC_MAX_ROWS][VC_MAX_COLS];
STATIC UINT8                            gVcAt[VC_MAX_ROWS][VC_MAX_COLS];
STATIC UINTN                            gVcCols = 80;
STATIC UINTN                            gVcRows = 25;
STATIC UINTN                            gVcX = 0;
STATIC UINTN                            gVcY = 0;
STATIC UINT8                            gVcAttr = 0x07;
STATIC BOOLEAN                          gVcCursor = TRUE;

#define SB_LINES  200
STATIC CHAR16                           gSbCh[SB_LINES][VC_MAX_COLS];
STATIC UINT8                            gSbAt[SB_LINES][VC_MAX_COLS];
STATIC UINTN                            gSbHead = 0;
STATIC UINTN                            gSbCount = 0;
STATIC UINTN                            gSbOff = 0;

//
// Start-menu entries: a NULL label draws a separator line.
//
typedef struct {
  CONST CHAR16  *Label;
  INT32         Action;
} MENUITEM;

STATIC CONST MENUITEM  gMenu[] = {
  { L"Terminal",       0 },
  { L"Files",          1 },
  { L"Notepad",        2 },
  { L"Calculator",     3 },
  { L"Browser",        7 },
  { NULL,             -1 },
  { L"Settings",       5 },
  { L"System Monitor", 6 },
  { L"Network",        8 },
  { L"System Info",    4 },
  { NULL,             -1 },
  { L"Install HyNIX",  9 },
  { L"About HyNIX",   10 },
  { NULL,             -1 },
  { L"Restart",       11 },
  { L"Shut down",     12 },
  { L"Exit to shell", 13 }
};

#define MENU_COUNT  (sizeof(gMenu) / sizeof(gMenu[0]))

STATIC VOID  GuiPump(VOID);
STATIC BOOLEAN  GuiKeyFilter(EFI_INPUT_KEY *Key);

//
// ---------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------
//
STATIC INT32 Imin(INT32 A, INT32 B) { return (A < B) ? A : B; }
STATIC INT32 Imax(INT32 A, INT32 B) { return (A > B) ? A : B; }

STATIC
VOID
SetRect(RECT *R, INT32 X, INT32 Y, INT32 W, INT32 H)
{
  R->X0 = X;
  R->Y0 = Y;
  R->X1 = X + W;
  R->Y1 = Y + H;
}

STATIC
BOOLEAN
RectHit(CONST RECT *R, INT32 X, INT32 Y)
{
  return (BOOLEAN)(X >= R->X0 && X < R->X1 && Y >= R->Y0 && Y < R->Y1);
}

STATIC
BOOLEAN
RectsTouch(CONST RECT *A, CONST RECT *B)
{
  return (BOOLEAN)(A->X0 < B->X1 && B->X0 < A->X1 && A->Y0 < B->Y1 && B->Y0 < A->Y1);
}

STATIC
VOID
Inval(INT32 X, INT32 Y, INT32 W, INT32 H)
{
  RECT  R;

  SetRect(&R, X, Y, W, H);
  R.X0 = Imax(R.X0, 0);
  R.Y0 = Imax(R.Y0, 0);
  R.X1 = Imin(R.X1, gSW);
  R.Y1 = Imin(R.Y1, gSH);

  if (R.X0 >= R.X1 || R.Y0 >= R.Y1) {
    return;
  }

  if (!gHasDirty) {
    gDirty = R;
    gHasDirty = TRUE;
  } else {
    gDirty.X0 = Imin(gDirty.X0, R.X0);
    gDirty.Y0 = Imin(gDirty.Y0, R.Y0);
    gDirty.X1 = Imax(gDirty.X1, R.X1);
    gDirty.Y1 = Imax(gDirty.Y1, R.Y1);
  }
}

STATIC
VOID
InvalAll(VOID)
{
  Inval(0, 0, gSW, gSH);
}

//
// Sets the clip rectangle to R intersected with the dirty region.
//
STATIC
VOID
ClipTo(INT32 X0, INT32 Y0, INT32 X1, INT32 Y1)
{
  gClip.X0 = Imax(Imax(X0, gDirty.X0), 0);
  gClip.Y0 = Imax(Imax(Y0, gDirty.Y0), 0);
  gClip.X1 = Imin(Imin(X1, gDirty.X1), gSW);
  gClip.Y1 = Imin(Imin(Y1, gDirty.Y1), gSH);
}

STATIC
VOID
Fill(INT32 X, INT32 Y, INT32 W, INT32 H, UINT32 Color)
{
  INT32   X0 = Imax(X, gClip.X0);
  INT32   Y0 = Imax(Y, gClip.Y0);
  INT32   X1 = Imin(X + W, gClip.X1);
  INT32   Y1 = Imin(Y + H, gClip.Y1);
  INT32   I;
  INT32   J;
  UINT32  *P;

  if (X0 >= X1 || Y0 >= Y1) {
    return;
  }

  for (J = Y0; J < Y1; J++) {
    P = gScene + (UINTN)J * (UINTN)gSW + (UINTN)X0;
    for (I = X0; I < X1; I++) {
      *P++ = Color;
    }
  }
}

//
// ---------------------------------------------------------------
// HyType: subpixel text rendering with gamma blending
// ---------------------------------------------------------------
//
// HyType draws each glyph with three horizontal samples per pixel: one
// for the red, one for the green and one for the blue subpixel.  The
// samples are blended in linear light with a 2.2 gamma curve, so text
// edges look smooth and sharp on an LCD panel.
//
// The panel subpixel order is set here.  Change it to HYTYPE_ORDER_BGR
// for a panel with blue, green, red from left to right.
//
#define HYTYPE_ORDER_RGB      0
#define HYTYPE_ORDER_BGR      1
#define HYTYPE_SUBPIXEL_ORDER HYTYPE_ORDER_RGB

STATIC
VOID
HyTypeGlyph(
  UINT32  *Pix,
  INT32   Stride,
  INT32   ClipX0,
  INT32   ClipY0,
  INT32   ClipX1,
  INT32   ClipY1,
  INT32   X,
  INT32   Y,
  CHAR16  Ch,
  UINT32  Color,
  INT32   FontScale,
  INT32   Zoom
  )
{
  CONST UINT8  *Rows;
  INT32        CellW;
  INT32        CellH;
  INT32        SubW;
  INT32        Gx;
  INT32        Gy;
  INT32        Zx;
  INT32        Zy;
  INT32        Px;
  INT32        Py;
  UINT8        FgLin[3];
  UINT8        Cov[3];
  UINT8        BgLin[3];
  UINT32       Bg;
  UINT32       Out;
  UINTN        Index;

  if (Ch < 32 || Ch > 126) {
    Ch = L'?';
  }
  Index = (UINTN)(Ch - 32);

  if (FontScale == 2) {
    CellW = 16;
    CellH = 20;
    SubW = 48;
    Rows = &gHyFont2[Index][0][0];
  } else {
    CellW = 8;
    CellH = 10;
    SubW = 24;
    Rows = &gHyFont1[Index][0][0];
  }

  if (X + CellW * Zoom <= ClipX0 || X >= ClipX1 || Y + CellH * Zoom <= ClipY0 || Y >= ClipY1) {
    return;
  }

  FgLin[0] = gHyGammaToLin[(Color >> 16) & 0xFF];
  FgLin[1] = gHyGammaToLin[(Color >> 8) & 0xFF];
  FgLin[2] = gHyGammaToLin[Color & 0xFF];

  for (Gy = 0; Gy < CellH; Gy++) {
    CONST UINT8  *Row = Rows + (UINTN)Gy * (UINTN)SubW;

    for (Gx = 0; Gx < CellW; Gx++) {
      UINT8  C0 = Row[Gx * 3 + 0];
      UINT8  C1 = Row[Gx * 3 + 1];
      UINT8  C2 = Row[Gx * 3 + 2];

      if ((C0 | C1 | C2) == 0) {
        continue;
      }

#if HYTYPE_SUBPIXEL_ORDER == HYTYPE_ORDER_BGR
      Cov[0] = C2;
      Cov[1] = C1;
      Cov[2] = C0;
#else
      Cov[0] = C0;
      Cov[1] = C1;
      Cov[2] = C2;
#endif

      for (Zy = 0; Zy < Zoom; Zy++) {
        Py = Y + Gy * Zoom + Zy;
        if (Py < ClipY0 || Py >= ClipY1) {
          continue;
        }
        for (Zx = 0; Zx < Zoom; Zx++) {
          Px = X + Gx * Zoom + Zx;
          if (Px < ClipX0 || Px >= ClipX1) {
            continue;
          }
          Bg = Pix[(UINTN)Py * (UINTN)Stride + (UINTN)Px];
          BgLin[0] = gHyGammaToLin[(Bg >> 16) & 0xFF];
          BgLin[1] = gHyGammaToLin[(Bg >> 8) & 0xFF];
          BgLin[2] = gHyGammaToLin[Bg & 0xFF];

          Out = ((UINT32)gHyGammaFromLin[((UINT32)FgLin[0] * Cov[0] + (UINT32)BgLin[0] * (255 - Cov[0])) / 255] << 16) |
                ((UINT32)gHyGammaFromLin[((UINT32)FgLin[1] * Cov[1] + (UINT32)BgLin[1] * (255 - Cov[1])) / 255] << 8) |
                (UINT32)gHyGammaFromLin[((UINT32)FgLin[2] * Cov[2] + (UINT32)BgLin[2] * (255 - Cov[2])) / 255];

          Pix[(UINTN)Py * (UINTN)Stride + (UINTN)Px] = Out;
        }
      }
    }
  }
}

STATIC
INT32
HyChord(INT32 Y, INT32 R2)
{
  INT32  X = 0;

  while ((X + 1) * (X + 1) + Y * Y <= R2) {
    X++;
  }
  return X;
}

//
// The HyNIX logo mark: a ring with an open gap and a stylised H.
// Drawn into any 32-bit pixel buffer, so the splash, desktop and About
// window all show the same mark.
//
STATIC
VOID
HyLogoMark(
  UINT32  *Pix,
  INT32   Stride,
  INT32   W,
  INT32   H,
  INT32   Cx,
  INT32   Cy,
  INT32   R,
  UINT32  Accent,
  UINT32  Ink
  )
{
  INT32  T = Imax(2, R / 8);
  INT32  Y;
  INT32  X;
  INT32  Outer;
  INT32  Inner;
  INT32  Dd;
  INT32  Dp;
  INT32  Bw;
  INT32  Bh;
  INT32  X1;
  INT32  X2;

  if (R < 4) {
    return;
  }

  // Ring, with a gap at the upper right.
  for (Y = -R; Y <= R; Y++) {
    Outer = HyChord(Y, R * R);
    Inner = HyChord(Y, (R - T) * (R - T));
    for (X = -Outer; X <= Outer; X++) {
      if (X >= -Inner && X <= Inner) {
        continue;
      }
      Dd = X * 574 - Y * 819;
      Dp = X * 819 + Y * 574;
      if (Dd > 0 && (Dp < 0 ? -Dp : Dp) * 1000 < 325 * Dd) {
        continue;
      }
      if (Cx + X >= 0 && Cx + X < W && Cy + Y >= 0 && Cy + Y < H) {
        Pix[(UINTN)(Cy + Y) * (UINTN)Stride + (UINTN)(Cx + X)] = Accent;
      }
    }
  }

  // The H: two bars and an accent crossbar.
  Bw = Imax(2, R / 7);
  Bh = R;
  X1 = Cx - R / 3;
  X2 = Cx + R / 3 - Bw;
  for (Y = Cy - Bh / 2; Y < Cy + Bh / 2; Y++) {
    for (X = 0; X < Bw; X++) {
      if (Y >= 0 && Y < H) {
        if (X1 + X >= 0 && X1 + X < W) {
          Pix[(UINTN)Y * (UINTN)Stride + (UINTN)(X1 + X)] = Ink;
        }
        if (X2 + X >= 0 && X2 + X < W) {
          Pix[(UINTN)Y * (UINTN)Stride + (UINTN)(X2 + X)] = Ink;
        }
      }
    }
  }
  for (Y = Cy - Bw / 2; Y < Cy + Bw / 2; Y++) {
    for (X = X1; X < X2 + Bw; X++) {
      if (X >= 0 && X < W && Y >= 0 && Y < H) {
        Pix[(UINTN)Y * (UINTN)Stride + (UINTN)X] = Accent;
      }
    }
  }
}

STATIC
VOID
DrawGlyph(INT32 X, INT32 Y, CHAR16 Ch, UINT32 Color)
{
  HyTypeGlyph(gScene, gSW, gClip.X0, gClip.Y0, gClip.X1, gClip.Y1, X, Y, Ch, Color, gS, 1);
}

STATIC
VOID
DrawTextN(INT32 X, INT32 Y, CONST CHAR16 *S, UINTN Max, UINT32 Color)
{
  UINTN  I;

  for (I = 0; S[I] != L'\0' && I < Max; I++) {
    DrawGlyph(X + (INT32)I * gCW, Y, S[I], Color);
  }
}

STATIC
VOID
DrawText(INT32 X, INT32 Y, CONST CHAR16 *S, UINT32 Color)
{
  DrawTextN(X, Y, S, 1000, Color);
}

//
// Draw text in a fixed width. Longer text ends in two dots, so labels
// never look cut in the middle of a word.
//
STATIC
VOID
DrawTextEllipsis(INT32 X, INT32 Y, CONST CHAR16 *S, UINTN MaxChars, UINT32 Color)
{
  UINTN  Len = StrLen(S);

  if (Len <= MaxChars || MaxChars < 4) {
    DrawTextN(X, Y, S, MaxChars, Color);
    return;
  }

  DrawTextN(X, Y, S, MaxChars - 2, Color);
  DrawText(X + (INT32)(MaxChars - 2) * gCW, Y, L"..", Color);
}

//
// Text vertically centred in a line of height gCH.
//
STATIC
INT32
TextY(INT32 LineTop)
{
  return LineTop + (gCH - 8 * gS) / 2;
}

//
// Flat panel: one pixel border, solid face. This replaces the old
// raised 3D bevel and gives every surface the same modern look.
//
STATIC
VOID
Bevel(INT32 X, INT32 Y, INT32 W, INT32 H, BOOLEAN Raised)
{
  Fill(X, Y, W, H, C_BORDER);
  Fill(X + gS, Y + gS, W - 2 * gS, H - 2 * gS, Raised ? C_FACE : gTheme.SurfaceAlt);
}

STATIC
VOID
Sunken(INT32 X, INT32 Y, INT32 W, INT32 H, UINT32 Inner)
{
  Fill(X, Y, W, H, C_BORDER);
  Fill(X + gS, Y + gS, W - 2 * gS, H - 2 * gS, Inner);
}

STATIC
VOID
Button(INT32 X, INT32 Y, INT32 W, INT32 H, CONST CHAR16 *Label, BOOLEAN Pressed)
{
  UINTN   Len = StrLen(Label);
  INT32   Tx = X + (W - (INT32)Len * gCW) / 2;
  UINT32  Face = Pressed ? gTheme.Accent : gTheme.SurfaceAlt;
  UINT32  Fg = Pressed ? C_WHITE : C_TEXT;

  Fill(X, Y, W, H, C_BORDER);
  Fill(X + gS, Y + gS, W - 2 * gS, H - 2 * gS, Face);
  DrawText(Tx, TextY(Y + (H - gCH) / 2), Label, Fg);
}

STATIC
VOID
FmtSize(UINT64 Bytes, CHAR16 *Out, UINTN OutBytes)
{
  UINT64  Tenths;

  if (Bytes >= 1048576ULL) {
    Tenths = (Bytes * 10) / 1048576ULL;
    UnicodeSPrint(Out, OutBytes, L"%u.%u MB", (UINT32)(Tenths / 10), (UINT32)(Tenths % 10));
  } else if (Bytes >= 1024ULL) {
    UnicodeSPrint(Out, OutBytes, L"%u KB", (UINT32)(Bytes / 1024));
  } else {
    UnicodeSPrint(Out, OutBytes, L"%u B", (UINT32)Bytes);
  }
}

STATIC
INTN
CmpText(CONST CHAR16 *A, CONST CHAR16 *B)
{
  while (*A != L'\0' && *B != L'\0') {
    if (Up(*A) != Up(*B)) {
      return (Up(*A) < Up(*B)) ? -1 : 1;
    }
    A++;
    B++;
  }
  if (*A == *B) {
    return 0;
  }
  return (*A == L'\0') ? -1 : 1;
}

//
// ---------------------------------------------------------------
// Virtual console: the shell prints here while the desktop is open
// ---------------------------------------------------------------
//
STATIC
VOID
VcClearRows(UINTN From, UINTN To)
{
  UINTN  R;
  UINTN  C;

  for (R = From; R < To && R < VC_MAX_ROWS; R++) {
    for (C = 0; C < VC_MAX_COLS; C++) {
      gVcCh[R][C] = L' ';
    }
    SetMem(gVcAt[R], VC_MAX_COLS, gVcAttr);     // explicit call: keeps the compiler from inventing memset
  }
}

STATIC
VOID
VcScroll(VOID)
{
  UINTN  R;

  CopyMem(gSbCh[gSbHead % SB_LINES], gVcCh[0], sizeof(gVcCh[0]));
  CopyMem(gSbAt[gSbHead % SB_LINES], gVcAt[0], sizeof(gVcAt[0]));
  gSbHead++;
  if (gSbCount < SB_LINES) {
    gSbCount++;
  }

  for (R = 1; R < gVcRows; R++) {
    CopyMem(gVcCh[R - 1], gVcCh[R], sizeof(gVcCh[0]));
    CopyMem(gVcAt[R - 1], gVcAt[R], sizeof(gVcAt[0]));
  }
  VcClearRows(gVcRows - 1, gVcRows);
}

STATIC
VOID
VcSyncMode(VOID)
{
  gVcMode.CursorColumn = (INT32)gVcX;
  gVcMode.CursorRow = (INT32)gVcY;
  gVcMode.Attribute = (INT32)gVcAttr;
  gVcMode.CursorVisible = gVcCursor;
}

STATIC
VOID
VcPutChar(CHAR16 Ch)
{
  UINTN  N;

  if (Ch == L'\r') {
    gVcX = 0;
    return;
  }
  if (Ch == L'\n') {
    gVcY++;
    if (gVcY >= gVcRows) {
      VcScroll();
      gVcY = gVcRows - 1;
    }
    return;
  }
  if (Ch == L'\b') {
    if (gVcX > 0) {
      gVcX--;
    }
    return;
  }
  if (Ch == L'\t') {
    N = 8 - (gVcX % 8);
    while (N > 0) {
      VcPutChar(L' ');
      N--;
    }
    return;
  }
  if (Ch < L' ') {
    return;
  }

  gVcCh[gVcY][gVcX] = Ch;
  gVcAt[gVcY][gVcX] = gVcAttr;
  gVcX++;
  if (gVcX >= gVcCols) {
    gVcX = 0;
    gVcY++;
    if (gVcY >= gVcRows) {
      VcScroll();
      gVcY = gVcRows - 1;
    }
  }
}

STATIC
EFI_STATUS
EFIAPI
VcReset(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN BOOLEAN Ext)
{
  UNREFERENCED_PARAMETER(This);
  UNREFERENCED_PARAMETER(Ext);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcOutputString(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN CHAR16 *String)
{
  UNREFERENCED_PARAMETER(This);

  gSbOff = 0;
  while (*String != L'\0') {
    VcPutChar(*String);
    String++;
  }
  VcSyncMode();
  gTermDirty = TRUE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcTestString(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN CHAR16 *String)
{
  UNREFERENCED_PARAMETER(This);
  UNREFERENCED_PARAMETER(String);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcQueryMode(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN UINTN Mode, OUT UINTN *Columns, OUT UINTN *Rows)
{
  UNREFERENCED_PARAMETER(This);

  if (Mode != 0) {
    return EFI_UNSUPPORTED;
  }
  *Columns = gVcCols;
  *Rows = gVcRows;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcSetMode(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN UINTN Mode)
{
  UNREFERENCED_PARAMETER(This);
  return (Mode == 0) ? EFI_SUCCESS : EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
VcSetAttribute(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN UINTN Attribute)
{
  UNREFERENCED_PARAMETER(This);
  gVcAttr = (UINT8)(Attribute & 0x7F);
  VcSyncMode();
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcClearScreen(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This)
{
  UNREFERENCED_PARAMETER(This);
  VcClearRows(0, gVcRows);
  gVcX = 0;
  gVcY = 0;
  VcSyncMode();
  gTermDirty = TRUE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcSetCursorPosition(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN UINTN Column, IN UINTN Row)
{
  UNREFERENCED_PARAMETER(This);

  if (Column >= gVcCols || Row >= gVcRows) {
    return EFI_UNSUPPORTED;
  }
  gVcX = Column;
  gVcY = Row;
  VcSyncMode();
  gTermDirty = TRUE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
VcEnableCursor(IN EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, IN BOOLEAN Visible)
{
  UNREFERENCED_PARAMETER(This);
  gVcCursor = Visible;
  VcSyncMode();
  return EFI_SUCCESS;
}

STATIC
VOID
VconInit(UINTN Cols, UINTN Rows)
{
  gVcCols = (Cols > VC_MAX_COLS) ? VC_MAX_COLS : Cols;
  gVcRows = (Rows > VC_MAX_ROWS) ? VC_MAX_ROWS : Rows;
  gVcAttr = 0x07;
  gVcCursor = TRUE;
  gSbHead = 0;
  gSbCount = 0;
  gSbOff = 0;
  VcClearRows(0, VC_MAX_ROWS);
  gVcX = 0;
  gVcY = 0;

  gVcMode.MaxMode = 1;
  gVcMode.Mode = 0;

  gVcProto.Reset = VcReset;
  gVcProto.OutputString = VcOutputString;
  gVcProto.TestString = VcTestString;
  gVcProto.QueryMode = VcQueryMode;
  gVcProto.SetMode = VcSetMode;
  gVcProto.SetAttribute = VcSetAttribute;
  gVcProto.ClearScreen = VcClearScreen;
  gVcProto.SetCursorPosition = VcSetCursorPosition;
  gVcProto.EnableCursor = VcEnableCursor;
  gVcProto.Mode = &gVcMode;

  VcSyncMode();
}

//
// ---------------------------------------------------------------
// Windows
// ---------------------------------------------------------------
//
STATIC
VOID
WinRect(INT32 Slot, RECT *R)
{
  SetRect(R, gWins[Slot].X, gWins[Slot].Y, gWins[Slot].W, gWins[Slot].H);
}

STATIC
VOID
WinClient(INT32 Slot, RECT *R)
{
  R->X0 = gWins[Slot].X + gB;
  R->Y0 = gWins[Slot].Y + gB + gTH;
  R->X1 = gWins[Slot].X + gWins[Slot].W - gB;
  R->Y1 = gWins[Slot].Y + gWins[Slot].H - gB;
}

STATIC
VOID
InvalWin(INT32 Slot)
{
  Inval(gWins[Slot].X, gWins[Slot].Y, gWins[Slot].W, gWins[Slot].H);
}

STATIC
VOID
InvalClient(INT32 Slot)
{
  RECT  C;

  WinClient(Slot, &C);
  Inval(C.X0, C.Y0, C.X1 - C.X0, C.Y1 - C.Y0);
}

STATIC
INT32
FocusSlot(VOID)
{
  INTN  I;

  for (I = (INTN)gWinCount - 1; I >= 0; I--) {
    INT32  S = gOrder[I];
    if (gWins[S].Used && !gWins[S].Minimized) {
      return S;
    }
  }
  return -1;
}

STATIC
VOID
InvalFocus(VOID)
{
  INT32  F = FocusSlot();

  if (F >= 0) {
    InvalWin(F);
  }
}

STATIC
INT32
FindWin(WTYPE Type)
{
  INT32  I;

  for (I = 0; I < GUI_MAX_WINS; I++) {
    if (gWins[I].Used && gWins[I].Type == Type) {
      return I;
    }
  }
  return -1;
}

STATIC
VOID
OrderRemove(INT32 Slot)
{
  UINTN  I;
  UINTN  J = 0;

  for (I = 0; I < gWinCount; I++) {
    if (gOrder[I] != Slot) {
      gOrder[J++] = gOrder[I];
    }
  }
  gWinCount = J;
}

STATIC
VOID
BringToFront(INT32 Slot)
{
  INT32  OldFocus = FocusSlot();

  OrderRemove(Slot);
  gOrder[gWinCount++] = Slot;
  gWins[Slot].Minimized = FALSE;
  InvalWin(Slot);
  if (OldFocus >= 0 && OldFocus != Slot) {
    InvalWin(OldFocus);
  }
}

STATIC VOID BrowserFree(INT32 Slot);

STATIC
VOID
CloseWin(INT32 Slot)
{
  InvalWin(Slot);

  if (gWins[Slot].Type == W_FILES) {
    FILESDATA  *D = (FILESDATA *)gWins[Slot].Data;
    if (D != NULL && D->Ents != NULL) {
      gBS->FreePool(D->Ents);
    }
  } else if (gWins[Slot].Type == W_NOTE) {
    NOTEDATA  *N = (NOTEDATA *)gWins[Slot].Data;
    if (N != NULL && N->Buf != NULL) {
      gBS->FreePool(N->Buf);
    }
  } else if (gWins[Slot].Type == W_TERM) {
    gAbortRead = TRUE;
  } else if (gWins[Slot].Type == W_BROWSER) {
    BrowserFree(Slot);
  }

  if (gWins[Slot].Data != NULL) {
    gBS->FreePool(gWins[Slot].Data);
  }

  gWins[Slot].Used = FALSE;
  gWins[Slot].Data = NULL;
  OrderRemove(Slot);
  Inval(0, gSH - gTB, gSW, gTB);
  InvalFocus();

  if (gDrag == Slot) {
    gDrag = -1;
  }
}

STATIC
INT32
NewWin(WTYPE Type, INT32 ClientW, INT32 ClientH, VOID *Data)
{
  INT32  I;
  INT32  Slot = -1;
  INT32  N;
  WIN    *W;

  for (I = 0; I < GUI_MAX_WINS; I++) {
    if (!gWins[I].Used) {
      Slot = I;
      break;
    }
  }
  if (Slot < 0) {
    return -1;
  }

  W = &gWins[Slot];
  ZeroMem(W, sizeof(*W));
  W->Used = TRUE;
  W->Type = Type;
  W->Data = Data;
  W->W = Imin(ClientW + 2 * gB, gSW - 8);
  W->H = Imin(ClientH + 2 * gB + gTH, gSH - gTB - 8);

  N = (INT32)gWinCount;
  W->X = 12 * gS + N * 12 * gS;
  W->Y = 12 * gS + N * 12 * gS;
  if (W->X + W->W > gSW) {
    W->X = Imax(0, gSW - W->W);
  }
  if (W->Y + W->H > gSH - gTB) {
    W->Y = Imax(0, gSH - gTB - W->H);
  }

  gOrder[gWinCount++] = Slot;
  InvalWin(Slot);
  Inval(0, gSH - gTB, gSW, gTB);
  return Slot;
}

STATIC
CONST CHAR16 *
WinTitle(INT32 Slot, CHAR16 *Tmp, UINTN TmpBytes)
{
  NOTEDATA  *N;

  switch (gWins[Slot].Type) {
    case W_TERM:
      return L"Terminal";
    case W_FILES:
      return L"Files";
    case W_SYSINFO:
      return L"System Info";
    case W_ABOUT:
      return L"About HyNIX";
    case W_CALC:
      return L"Calculator";
    case W_SETTINGS:
      return L"Settings";
    case W_MONITOR:
      return L"System Monitor";
    case W_BROWSER:
      return L"Browser";
    case W_NET:
      return L"Network";
    case W_INSTALL:
      return L"Install HyNIX";
    case W_NOTE:
      N = (NOTEDATA *)gWins[Slot].Data;
      UnicodeSPrint(Tmp, TmpBytes, L"Notepad - %c:%s%s", DriveLetter(N->Vol), N->Path, N->Dirty ? L" *" : L"");
      return Tmp;
    default:
      return L"";
  }
}

//
// Title-bar button rectangles. Which: 0 = close, 1 = minimize.
//
STATIC
BOOLEAN
HasMax(WTYPE T)
{
  return (BOOLEAN)(T != W_TERM && T != W_ABOUT);
}

//
// Title-bar button rectangles. Which: 0 = close, 1 = maximize, 2 = minimize.
//
STATIC
VOID
TitleBtn(INT32 Slot, INT32 Which, RECT *R)
{
  INT32  Sz = gTH - 2 * gS;
  INT32  Right = gWins[Slot].X + gWins[Slot].W - gB - gS;
  INT32  Y = gWins[Slot].Y + gB + gS;
  INT32  Idx;

  if (Which == 0) {
    Idx = 0;
  } else if (Which == 1) {
    Idx = 1;
  } else {
    Idx = HasMax(gWins[Slot].Type) ? 2 : 1;
  }

  SetRect(R, Right - Sz - Idx * (Sz + gS), Y, Sz, Sz);
}

//
// Title bar with a left-to-right colour gradient.
//
STATIC
VOID
DrawTitleBar(INT32 X, INT32 Y, INT32 W, INT32 H, BOOLEAN Focused)
{
  UINT32  C0 = Focused ? gTheme.Chrome1 : gTheme.Chrome0;
  UINT32  C1 = Focused ? gTheme.Chrome0 : 0x0B0F18;
  INT32   Step = 4 * gS;
  INT32   N = (W + Step - 1) / Step;
  INT32   Den = (N > 1) ? N - 1 : 1;
  INT32   I;
  UINT32  R;
  UINT32  G;
  UINT32  B;

  for (I = 0; I < N; I++) {
    R = (((C0 >> 16) & 0xFF) * (UINT32)(Den - I) + ((C1 >> 16) & 0xFF) * (UINT32)I) / (UINT32)Den;
    G = (((C0 >> 8) & 0xFF) * (UINT32)(Den - I) + ((C1 >> 8) & 0xFF) * (UINT32)I) / (UINT32)Den;
    B = ((C0 & 0xFF) * (UINT32)(Den - I) + (C1 & 0xFF) * (UINT32)I) / (UINT32)Den;
    Fill(X + I * Step, Y, Step, H, (R << 16) | (G << 8) | B);
  }

  //
  // A thin accent line under the title bar marks the focused window.
  //
  if (Focused) {
    Fill(X, Y + H - gS, W, gS, gTheme.Accent);
  }
}

//
// ---------------------------------------------------------------
// App: Terminal
// ---------------------------------------------------------------
//
STATIC
VOID
DrawTerm(INT32 Slot, CONST RECT *C, BOOLEAN Focused)
{
  UINTN   R;
  UINTN   Col;
  UINT8   At;
  UINT32  Fg;
  UINT32  Bg;
  INT32   X;
  INT32   Y;
  CONST CHAR16  *RowCh;
  CONST UINT8   *RowAt;
  UINTN   Back;
  UINTN   Idx;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_TERM);
  UNREFERENCED_PARAMETER(Slot);

  for (R = 0; R < gVcRows; R++) {
    Y = C->Y0 + (INT32)R * gCH;
    if (Y >= gClip.Y1 || Y + gCH <= gClip.Y0) {
      continue;
    }
    if (R < gSbOff) {
      Back = gSbOff - 1 - R;
      Idx = (gSbHead + SB_LINES - 1 - Back) % SB_LINES;
      RowCh = gSbCh[Idx];
      RowAt = gSbAt[Idx];
    } else {
      RowCh = gVcCh[R - gSbOff];
      RowAt = gVcAt[R - gSbOff];
    }

    for (Col = 0; Col < gVcCols; Col++) {
      X = C->X0 + (INT32)Col * gCW;
      At = RowAt[Col];
      Fg = gPal16[At & 0x0F];
      Bg = gPal16[(At >> 4) & 0x07];

      if (Bg != C_TERM) {
        Fill(X, Y, gCW, gCH, Bg);
      }

      if (Focused && gVcCursor && gSbOff == 0 && R == gVcY && Col == gVcX) {
        Fill(X, Y, gCW, gCH, 0xAAAAAA);
        DrawGlyph(X, TextY(Y), RowCh[Col], C_TERM);
      } else if (RowCh[Col] > L' ') {
        DrawGlyph(X, TextY(Y), RowCh[Col], Fg);
      }
    }
  }
}

STATIC
INT32
OpenTerm(VOID)
{
  INT32  Slot = FindWin(W_TERM);

  if (Slot >= 0) {
    BringToFront(Slot);
    return Slot;
  }

  Slot = NewWin(W_TERM, (INT32)gVcCols * gCW, (INT32)gVcRows * gCH, NULL);
  if (Slot >= 0) {
    gWins[Slot].X = Imin(10 * gCW + 20, Imax(0, gSW - gWins[Slot].W));
    gWins[Slot].Y = 8 * gS;
    InvalWin(Slot);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// App: Files
// ---------------------------------------------------------------
//
STATIC
VOID
FilesLayout(CONST RECT *R, FLAY *L)
{
  INT32  H = R->Y1 - R->Y0;
  INT32  W = R->X1 - R->X0;
  INT32  PathH = gCH + 2 * gS;
  INT32  StatH = gCH + 2 * gS;

  L->TbY = R->Y0;
  L->TbH = gCH + 4 * gS;
  L->PathY = R->Y0 + L->TbH;
  L->ListX = R->X0 + gS * 2;
  L->ListY = L->PathY + PathH;
  L->ListW = W - gS * 4;
  L->ListH = H - L->TbH - PathH - StatH - gS * 2;
  L->Rows = Imax(1, (L->ListH - 2 * gS) / gCH);
  L->StatY = R->Y1 - StatH;
  L->ScrollX = L->ListX + L->ListW - 2 * gCW - gS;
}

STATIC
VOID
FilesLoad(FILESDATA *D)
{
  EFI_FILE_PROTOCOL  *Dir;
  UINT64             Buf[128];
  EFI_FILE_INFO      *I = (EFI_FILE_INFO *)Buf;
  UINTN              Size;
  UINTN              K;
  UINTN              J;
  FENT               Tmp;

  D->Count = 0;
  D->Sel = 0;
  D->Top = 0;

  if (D->Vol >= gVolCount) {
    return;
  }

  if (StrCmp(D->Path, L"\\") != 0) {
    StrCpyS(D->Ents[0].Name, 48, L"..");
    D->Ents[0].IsDir = TRUE;
    D->Ents[0].Size = 0;
    D->Count = 1;
  }

  if (EFI_ERROR(gVols[D->Vol].Root->Open(gVols[D->Vol].Root, &Dir, D->Path, EFI_FILE_MODE_READ, 0))) {
    return;
  }

  for (;;) {
    Size = sizeof(Buf);
    if (EFI_ERROR(Dir->Read(Dir, &Size, Buf)) || Size == 0) {
      break;
    }
    if (StrCmp(I->FileName, L".") == 0 || StrCmp(I->FileName, L"..") == 0) {
      continue;
    }
    if (D->Count >= FILES_MAX) {
      break;
    }

    for (K = 0; K < 47 && I->FileName[K] != L'\0'; K++) {
      D->Ents[D->Count].Name[K] = I->FileName[K];
    }
    D->Ents[D->Count].Name[K] = L'\0';
    D->Ents[D->Count].IsDir = (BOOLEAN)((I->Attribute & EFI_FILE_DIRECTORY) != 0);
    D->Ents[D->Count].Size = D->Ents[D->Count].IsDir ? 0 : I->FileSize;
    D->Count++;
  }

  Dir->Close(Dir);

  // Directories first, then by name ("..", if present, stays on top).
  for (K = 1; K < D->Count; K++) {
    Tmp = D->Ents[K];
    J = K;
    while (J > 0) {
      FENT  *P = &D->Ents[J - 1];
      BOOLEAN  PIsUp = (BOOLEAN)(StrCmp(P->Name, L"..") == 0);
      BOOLEAN  Swap;

      if (PIsUp) {
        break;
      }
      if (Tmp.IsDir != P->IsDir) {
        Swap = Tmp.IsDir;
      } else {
        Swap = (BOOLEAN)(CmpText(Tmp.Name, P->Name) < 0);
      }
      if (!Swap) {
        break;
      }
      D->Ents[J] = D->Ents[J - 1];
      J--;
    }
    D->Ents[J] = Tmp;
  }
}

STATIC
VOID
FilesEnsureVisible(FILESDATA *D, INT32 Rows)
{
  if (D->Sel < D->Top) {
    D->Top = D->Sel;
  }
  if (D->Sel >= D->Top + (UINTN)Rows) {
    D->Top = D->Sel - (UINTN)Rows + 1;
  }
}

STATIC
VOID
DrawFiles(INT32 Slot, CONST RECT *C)
{
  FILESDATA  *D = (FILESDATA *)gWins[Slot].Data;
  FLAY       L;
  INT32      I;
  INT32      X;
  INT32      Bw = 5 * gCW;
  CHAR16     Tmp[80];
  UINTN      Idx;
  UINT32     Fg;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);
  FilesLayout(C, &L);

  // Toolbar: drive buttons and Up
  for (I = 0; I < (INT32)gVolCount && I < 8; I++) {
    UnicodeSPrint(Tmp, sizeof(Tmp), L"%c:", DriveLetter((UINTN)I));
    X = C->X0 + 2 * gS + I * (Bw + 2 * gS);
    Button(X, L.TbY + gS, Bw, L.TbH - 2 * gS, Tmp, (BOOLEAN)((UINTN)I == D->Vol));
  }
  Button(C->X1 - 2 * gS - Bw, L.TbY + gS, Bw, L.TbH - 2 * gS, L"Up", FALSE);

  // Path line
  UnicodeSPrint(Tmp, sizeof(Tmp), L"%c:%s", DriveLetter(D->Vol), D->Path);
  DrawTextN(C->X0 + 4 * gS, TextY(L.PathY + gS), Tmp, (UINTN)((C->X1 - C->X0) / gCW) - 1, C_BLACK);

  // List
  Sunken(L.ListX, L.ListY, L.ListW, L.ListH, C_SURF);
  for (I = 0; I < L.Rows; I++) {
    Idx = D->Top + (UINTN)I;
    if (Idx >= D->Count) {
      break;
    }
    INT32  Y = L.ListY + gS + I * gCH;
    Fg = D->Ents[Idx].IsDir ? C_NAVY : C_BLACK;

    if (Idx == D->Sel) {
      Fill(L.ListX + gS, Y, L.ListW - 2 * gS - 2 * gCW - 2 * gS, gCH, C_NAVY);
      Fg = C_WHITE;
    }

    if (D->Ents[Idx].IsDir) {
      Fill(L.ListX + 3 * gS, Y + gS, 4 * gS, gS, 0xC0A020);
      Fill(L.ListX + 3 * gS, Y + 2 * gS, 9 * gS, 6 * gS, 0xFFD040);
      Fill(L.ListX + 3 * gS, Y + 2 * gS, 9 * gS, gS, 0xFFE890);
    } else {
      Fill(L.ListX + 4 * gS, Y + gS, 7 * gS, 8 * gS, C_WHITE);
      Fill(L.ListX + 4 * gS, Y + gS, 7 * gS, gS, C_SH);
      Fill(L.ListX + 4 * gS, Y + 8 * gS, 7 * gS, gS, C_SH);
      Fill(L.ListX + 4 * gS, Y + gS, gS, 8 * gS, C_SH);
      Fill(L.ListX + 10 * gS, Y + gS, gS, 8 * gS, C_SH);
      Fill(L.ListX + 6 * gS, Y + 3 * gS, 3 * gS, gS, 0x4040C0);
      Fill(L.ListX + 6 * gS, Y + 5 * gS, 3 * gS, gS, 0x4040C0);
    }
    DrawTextN(L.ListX + 14 * gS, TextY(Y), D->Ents[Idx].Name, 28, Fg);

    if (D->Ents[Idx].IsDir) {
      DrawText(L.ScrollX - 7 * gCW, TextY(Y), L"<DIR>", Fg);
    } else {
      FmtSize(D->Ents[Idx].Size, Tmp, sizeof(Tmp));
      DrawText(L.ScrollX - ((INT32)StrLen(Tmp) + 1) * gCW, TextY(Y), Tmp, Fg);
    }
  }

  // Scroll buttons
  Button(L.ScrollX, L.ListY + gS, 2 * gCW, gCH + gS, L"^", FALSE);
  Button(L.ScrollX, L.ListY + L.ListH - gCH - 2 * gS, 2 * gCW, gCH + gS, L"v", FALSE);

  // Status: a message (delete prompt, "Created ...") or the key hints
  if (D->Msg[0] != L'\0') {
    DrawTextN(C->X0 + 4 * gS, TextY(L.StatY + gS), D->Msg,
              (UINTN)((C->X1 - C->X0) / gCW) - 1, D->Confirm ? 0x800000 : C_NAVY);
  } else {
    UnicodeSPrint(Tmp, sizeof(Tmp), L"%u item(s)  Enter=open Del=delete F7=new folder F5=reload",
                  (UINT32)D->Count);
    DrawTextN(C->X0 + 4 * gS, TextY(L.StatY + gS), Tmp, (UINTN)((C->X1 - C->X0) / gCW) - 1, C_BLACK);
  }
}

STATIC
INT32
OpenNote(UINTN Vol, CONST CHAR16 *Path);

STATIC
VOID
JoinPath(CHAR16 *Out, CONST CHAR16 *Dir, CONST CHAR16 *Name)
{
  StrCpyS(Out, MAX_PATH, Dir);
  if (StrCmp(Dir, L"\\") != 0) {
    StrCatS(Out, MAX_PATH, L"\\");
  }
  StrCatS(Out, MAX_PATH, Name);
}

STATIC
VOID
ParentPath(CHAR16 *Path)
{
  UINTN  N = StrLen(Path);

  while (N > 1 && Path[N - 1] != L'\\') {
    N--;
  }
  if (N <= 1) {
    StrCpyS(Path, MAX_PATH, L"\\");
  } else {
    Path[N - 1] = L'\0';
    if (Path[0] == L'\0') {
      StrCpyS(Path, MAX_PATH, L"\\");
    }
  }
}

//
// Creates "New Folder", "New Folder 2", ... in the current directory.
//
STATIC
VOID
FilesNewFolder(FILESDATA *D, INT32 Slot, INT32 Rows)
{
  CHAR16             Name[40];
  CHAR16             Full[MAX_PATH];
  EFI_FILE_PROTOCOL  *F;
  UINTN              N;
  UINTN              I;

  if (D->Vol >= gVolCount) {
    return;
  }

  for (N = 1; N < 100; N++) {
    if (N == 1) {
      StrCpyS(Name, 40, L"New Folder");
    } else {
      UnicodeSPrint(Name, sizeof(Name), L"New Folder %u", (UINT32)N);
    }

    JoinPath(Full, D->Path, Name);
    if (!EFI_ERROR(gVols[D->Vol].Root->Open(gVols[D->Vol].Root, &F, Full,
                                          EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                                          EFI_FILE_DIRECTORY))) {
      F->Close(F);
      FilesLoad(D);
      for (I = 0; I < D->Count; I++) {
        if (SameText(D->Ents[I].Name, Name)) {
          D->Sel = I;
          break;
        }
      }
      FilesEnsureVisible(D, Rows);
      UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Created %s", Name);
      InvalClient(Slot);
      return;
    }
  }

  StrCpyS(D->Msg, 52, L"Could not create a folder here");
  InvalClient(Slot);
}

STATIC
VOID
FilesDelete(FILESDATA *D, INT32 Slot, INT32 Rows)
{
  CHAR16             Full[MAX_PATH];
  CHAR16             Name[48];
  EFI_FILE_PROTOCOL  *F;
  EFI_STATUS         Status;
  UINTN              Old = D->Sel;

  D->Confirm = FALSE;
  D->Msg[0] = L'\0';

  if (D->Vol >= gVolCount || D->Sel >= D->Count) {
    return;
  }
  if (StrCmp(D->Ents[D->Sel].Name, L"..") == 0) {
    return;
  }

  StrCpyS(Name, 48, D->Ents[D->Sel].Name);
  JoinPath(Full, D->Path, Name);

  Status = gVols[D->Vol].Root->Open(gVols[D->Vol].Root, &F, Full,
                                    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
  if (EFI_ERROR(Status)) {
    UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Could not open %s", Name);
    InvalClient(Slot);
    return;
  }

  Status = F->Delete(F);
  if (Status == EFI_WARN_DELETE_FAILURE || EFI_ERROR(Status)) {
    F->Close(F);
    UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Could not delete %s (protected or not empty)", Name);
  } else {
    UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Deleted %s", Name);
  }

  FilesLoad(D);
  if (D->Count == 0) {
    D->Sel = 0;
  } else if (Old < D->Count) {
    D->Sel = Old;
  } else {
    D->Sel = D->Count - 1;
  }
  FilesEnsureVisible(D, Rows);
  InvalClient(Slot);
}

//
// Jump to the next entry starting with the letters typed so far.
//
STATIC
VOID
FilesTypeAhead(FILESDATA *D, CHAR16 Ch)
{
  UINTN  Len;
  UINTN  I;
  UINTN  N;

  if (D->Count == 0) {
    return;
  }

  Len = ((gTicks - D->PrefixTick) < gTicksPerSec / 2) ? StrLen(D->Prefix) : 0;
  if (Len + 1 >= sizeof(D->Prefix) / sizeof(D->Prefix[0])) {
    Len = 0;
  }
  D->Prefix[Len++] = Ch;
  D->Prefix[Len] = L'\0';
  D->PrefixTick = gTicks;

  for (I = 1; I <= D->Count; I++) {
    N = (D->Sel + I) % D->Count;
    if (PrefixMatch(D->Ents[N].Name, D->Prefix)) {
      D->Sel = N;
      return;
    }
  }
}

STATIC
VOID
GuiQueueCommand(CONST CHAR16 *Cmd)
{
  StrCpyS(gPending, MAX_PATH, Cmd);
  gAbortRead = TRUE;
}

STATIC
VOID
FilesOpenSelected(INT32 Slot)
{
  FILESDATA  *D = (FILESDATA *)gWins[Slot].Data;
  CHAR16     Full[MAX_PATH];
  CHAR16     Cmd[MAX_PATH + 8];
  FENT       *E;
  INT32      Term;

  if (D->Sel >= D->Count) {
    return;
  }
  E = &D->Ents[D->Sel];

  if (StrCmp(E->Name, L"..") == 0) {
    ParentPath(D->Path);
    FilesLoad(D);
    InvalClient(Slot);
    return;
  }

  JoinPath(Full, D->Path, E->Name);

  if (E->IsDir) {
    StrCpyS(D->Path, MAX_PATH, Full);
    FilesLoad(D);
    InvalClient(Slot);
    return;
  }

  if (HasExtension(E->Name, L".EFI")) {
    if (HasSpace(Full)) {
      return;
    }
    UnicodeSPrint(Cmd, sizeof(Cmd), L"%c:%s", DriveLetter(D->Vol), Full);
    Term = OpenTerm();
    if (Term >= 0) {
      GuiQueueCommand(Cmd);
    }
    return;
  }

  OpenNote(D->Vol, Full);
}

STATIC
VOID
FilesClick(INT32 Slot, CONST RECT *C, INT32 Px, INT32 Py, BOOLEAN Dbl)
{
  FILESDATA  *D = (FILESDATA *)gWins[Slot].Data;
  FLAY       L;
  INT32      I;
  INT32      X;
  INT32      Bw = 5 * gCW;
  UINTN      Idx;

  FilesLayout(C, &L);

  // any click dismisses a pending delete prompt
  D->Confirm = FALSE;
  D->Msg[0] = L'\0';

  // toolbar
  if (Py >= L.TbY && Py < L.TbY + L.TbH) {
    for (I = 0; I < (INT32)gVolCount && I < 8; I++) {
      X = C->X0 + 2 * gS + I * (Bw + 2 * gS);
      if (Px >= X && Px < X + Bw) {
        D->Vol = (UINTN)I;
        StrCpyS(D->Path, MAX_PATH, L"\\");
        FilesLoad(D);
        InvalClient(Slot);
        return;
      }
    }
    if (Px >= C->X1 - 2 * gS - Bw) {
      ParentPath(D->Path);
      FilesLoad(D);
      InvalClient(Slot);
    }
    return;
  }

  // scroll buttons
  if (Px >= L.ScrollX && Px < L.ScrollX + 2 * gCW) {
    if (Py < L.ListY + gCH + 2 * gS && D->Top > 0) {
      D->Top--;
      InvalClient(Slot);
    } else if (Py >= L.ListY + L.ListH - gCH - 2 * gS && D->Top + (UINTN)L.Rows < D->Count) {
      D->Top++;
      InvalClient(Slot);
    }
    return;
  }

  // list rows
  if (Px >= L.ListX && Px < L.ListX + L.ListW && Py >= L.ListY + gS && Py < L.ListY + gS + L.Rows * gCH) {
    Idx = D->Top + (UINTN)((Py - L.ListY - gS) / gCH);
    if (Idx < D->Count) {
      D->Sel = Idx;
      InvalClient(Slot);
      if (Dbl) {
        FilesOpenSelected(Slot);
      }
    }
  }
}

STATIC
VOID
FilesKey(INT32 Slot, CONST RECT *C, EFI_INPUT_KEY *Key)
{
  FILESDATA  *D = (FILESDATA *)gWins[Slot].Data;
  FLAY       L;

  FilesLayout(C, &L);

  if (D->Confirm) {
    if (Key->UnicodeChar == L'y' || Key->UnicodeChar == L'Y') {
      FilesDelete(D, Slot, L.Rows);
    } else {
      D->Confirm = FALSE;
      D->Msg[0] = L'\0';
      InvalClient(Slot);
    }
    return;
  }

  if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
    D->Msg[0] = L'\0';
    FilesOpenSelected(Slot);
    return;
  }
  if (Key->UnicodeChar == CHAR_BACKSPACE) {
    D->Msg[0] = L'\0';
    ParentPath(D->Path);
    FilesLoad(D);
    InvalClient(Slot);
    return;
  }

  if (Key->ScanCode == SCAN_DELETE) {
    if (D->Sel < D->Count && StrCmp(D->Ents[D->Sel].Name, L"..") != 0) {
      D->Confirm = TRUE;
      UnicodeSPrint(D->Msg, sizeof(D->Msg), L"Delete %s?  Y = yes, any key = no", D->Ents[D->Sel].Name);
      InvalClient(Slot);
    }
    return;
  }

  if (Key->ScanCode == SCAN_F7) {
    FilesNewFolder(D, Slot, L.Rows);
    return;
  }

  if (Key->UnicodeChar >= L'!' && Key->UnicodeChar <= L'~') {
    D->Msg[0] = L'\0';
    D->Confirm = FALSE;
    FilesTypeAhead(D, Key->UnicodeChar);
    FilesEnsureVisible(D, L.Rows);
    InvalClient(Slot);
    return;
  }

  D->Msg[0] = L'\0';

  switch (Key->ScanCode) {
    case SCAN_UP:
      if (D->Sel > 0) {
        D->Sel--;
      }
      break;
    case SCAN_DOWN:
      if (D->Sel + 1 < D->Count) {
        D->Sel++;
      }
      break;
    case SCAN_PAGE_UP:
      D->Sel = (D->Sel > (UINTN)L.Rows) ? D->Sel - (UINTN)L.Rows : 0;
      break;
    case SCAN_PAGE_DOWN:
      D->Sel += (UINTN)L.Rows;
      if (D->Count == 0) {
        D->Sel = 0;
      } else if (D->Sel >= D->Count) {
        D->Sel = D->Count - 1;
      }
      break;
    case SCAN_HOME:
      D->Sel = 0;
      break;
    case SCAN_END:
      D->Sel = (D->Count > 0) ? D->Count - 1 : 0;
      break;
    case SCAN_F5:
      FilesLoad(D);
      break;
    default:
      return;
  }

  FilesEnsureVisible(D, L.Rows);
  InvalClient(Slot);
}

STATIC
INT32
OpenFiles(VOID)
{
  FILESDATA  *D = NULL;
  INT32      Slot;

  if (gVolCount == 0) {
    return -1;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(FILESDATA), (VOID **)&D))) {
    return -1;
  }
  ZeroMem(D, sizeof(*D));

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(FENT) * FILES_MAX, (VOID **)&D->Ents))) {
    gBS->FreePool(D);
    return -1;
  }

  D->Vol = gCur;
  StrCpyS(D->Path, MAX_PATH, gCwd);
  FilesLoad(D);

  Slot = NewWin(W_FILES, 46 * gCW, 17 * gCH, D);
  if (Slot < 0) {
    gBS->FreePool(D->Ents);
    gBS->FreePool(D);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// App: Notepad
// ---------------------------------------------------------------
//
STATIC
VOID
NoteLayout(CONST RECT *R, NLAY *L)
{
  INT32  W = R->X1 - R->X0;
  INT32  H = R->Y1 - R->Y0;
  INT32  StatH = gCH + 2 * gS;

  L->TbH = gCH + 4 * gS;
  L->TextX = R->X0 + 3 * gS;
  L->TextY = R->Y0 + L->TbH + 2 * gS;
  L->Cols = Imax(1, (W - 6 * gS) / gCW);
  L->Rows = Imax(1, (H - L->TbH - StatH - 4 * gS) / gCH);
  L->StatY = R->Y1 - StatH;
}

STATIC
UINTN
NLineStart(NOTEDATA *N, UINTN Pos)
{
  while (Pos > 0 && N->Buf[Pos - 1] != L'\n') {
    Pos--;
  }
  return Pos;
}

STATIC
UINTN
NLineEnd(NOTEDATA *N, UINTN Pos)
{
  while (Pos < N->Len && N->Buf[Pos] != L'\n') {
    Pos++;
  }
  return Pos;
}

STATIC
UINTN
NLineNo(NOTEDATA *N, UINTN Pos)
{
  UINTN  I;
  UINTN  Line = 0;

  for (I = 0; I < Pos && I < N->Len; I++) {
    if (N->Buf[I] == L'\n') {
      Line++;
    }
  }
  return Line;
}

STATIC
UINTN
NLinePos(NOTEDATA *N, UINTN Line)
{
  UINTN  Pos = 0;
  UINTN  E;

  while (Line > 0) {
    E = NLineEnd(N, Pos);
    if (E >= N->Len) {
      return N->Len;
    }
    Pos = E + 1;
    Line--;
  }
  return Pos;
}

STATIC
VOID
NoteVisible(NOTEDATA *N, INT32 Cols, INT32 Rows)
{
  UINTN  Line = NLineNo(N, N->Cur);
  UINTN  Col = N->Cur - NLineStart(N, N->Cur);

  if (Line < N->Top) {
    N->Top = Line;
  }
  if (Line >= N->Top + (UINTN)Rows) {
    N->Top = Line - (UINTN)Rows + 1;
  }
  if (Col < N->Left) {
    N->Left = Col;
  }
  if (Col >= N->Left + (UINTN)Cols) {
    N->Left = Col - (UINTN)Cols + 1;
  }
}

STATIC
VOID
DrawNote(INT32 Slot, CONST RECT *C, BOOLEAN Focused)
{
  NOTEDATA  *N = (NOTEDATA *)gWins[Slot].Data;
  NLAY      L;
  UINTN     Pos;
  UINTN     End;
  UINTN     I;
  INT32     Row;
  INT32     Y;
  UINTN     Col;
  CHAR16    Tmp[96];
  UINTN     CurLine;
  UINTN     CurCol;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);
  NoteLayout(C, &L);

  Button(C->X0 + 2 * gS, C->Y0 + gS, 6 * gCW, L.TbH - 2 * gS, L"Save", FALSE);
  DrawTextN(C->X0 + 6 * gCW + 6 * gS + gCW, TextY(C->Y0 + 2 * gS), N->Msg, 30, N->Dirty ? 0x800000 : 0x006000);

  Sunken(C->X0 + gS, L.TextY - 2 * gS, C->X1 - C->X0 - 2 * gS, L.StatY - L.TextY + 2 * gS - gS, C_SURF);

  Pos = NLinePos(N, N->Top);
  for (Row = 0; Row < L.Rows; Row++) {
    Y = L.TextY + Row * gCH;
    End = NLineEnd(N, Pos);
    for (I = Pos + N->Left, Col = 0; I < End && Col < (UINTN)L.Cols; I++, Col++) {
      DrawGlyph(L.TextX + (INT32)Col * gCW, TextY(Y), N->Buf[I], C_BLACK);
    }
    if (End >= N->Len) {
      break;
    }
    Pos = End + 1;
  }

  CurLine = NLineNo(N, N->Cur);
  CurCol = N->Cur - NLineStart(N, N->Cur);
  if (Focused && CurLine >= N->Top && CurLine < N->Top + (UINTN)L.Rows &&
      CurCol >= N->Left && CurCol < N->Left + (UINTN)L.Cols) {
    Fill(L.TextX + (INT32)(CurCol - N->Left) * gCW, L.TextY + (INT32)(CurLine - N->Top) * gCH,
         Imax(2, gS), gCH, C_TEXT);
  }

  UnicodeSPrint(Tmp, sizeof(Tmp), L"Ln %u, Col %u   %u chars   Ctrl+S = save",
                (UINT32)(CurLine + 1), (UINT32)(CurCol + 1), (UINT32)N->Len);
  DrawTextN(C->X0 + 4 * gS, TextY(L.StatY + gS), Tmp, (UINTN)((C->X1 - C->X0) / gCW) - 1, C_BLACK);
}

STATIC
VOID
NoteSave(NOTEDATA *N)
{
  EFI_FILE_PROTOCOL  *F = NULL;
  CHAR8              *Out = NULL;
  UINTN              I;
  UINTN              O = 0;
  UINTN              Size;
  EFI_STATUS         Status;

  if (N->Vol >= gVolCount) {
    StrCpyS(N->Msg, 48, L"No drive");
    return;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, N->Len * 2 + 2, (VOID **)&Out))) {
    StrCpyS(N->Msg, 48, L"Out of memory");
    return;
  }

  for (I = 0; I < N->Len; I++) {
    if (N->Buf[I] == L'\n') {
      Out[O++] = '\r';
      Out[O++] = '\n';
    } else {
      Out[O++] = (CHAR8)N->Buf[I];
    }
  }

  if (!EFI_ERROR(gVols[N->Vol].Root->Open(gVols[N->Vol].Root, &F, N->Path,
                                          EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0))) {
    F->Delete(F);
  }

  Status = gVols[N->Vol].Root->Open(gVols[N->Vol].Root, &F, N->Path,
                                    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
  if (!EFI_ERROR(Status)) {
    Size = O;
    Status = F->Write(F, &Size, Out);
    F->Close(F);
  }

  gBS->FreePool(Out);

  if (EFI_ERROR(Status)) {
    StrCpyS(N->Msg, 48, L"Save failed");
  } else {
    StrCpyS(N->Msg, 48, L"Saved");
    N->Dirty = FALSE;
  }
}

STATIC
VOID
NoteLoad(NOTEDATA *N)
{
  EFI_FILE_PROTOCOL  *F;
  EFI_FILE_INFO      *Info;
  CHAR8              *Raw = NULL;
  UINTN              Size;
  UINTN              I;

  if (N->Vol >= gVolCount) {
    return;
  }
  if (EFI_ERROR(gVols[N->Vol].Root->Open(gVols[N->Vol].Root, &F, N->Path, EFI_FILE_MODE_READ, 0))) {
    StrCpyS(N->Msg, 48, L"New file");
    return;
  }

  Info = GetFileInfo(F);
  if (Info == NULL || (Info->Attribute & EFI_FILE_DIRECTORY) != 0) {
    if (Info != NULL) {
      gBS->FreePool(Info);
    }
    F->Close(F);
    return;
  }

  Size = (Info->FileSize > NOTE_MAX - 2) ? (UINTN)(NOTE_MAX - 2) : (UINTN)Info->FileSize;
  gBS->FreePool(Info);

  if (Size > 0 && !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, Size, (VOID **)&Raw))) {
    if (!EFI_ERROR(F->Read(F, &Size, Raw))) {
      for (I = 0; I < Size && N->Len < NOTE_MAX - 2; I++) {
        if (Raw[I] == '\r') {
          continue;
        }
        if (Raw[I] == '\t') {
          N->Buf[N->Len++] = L' ';
          continue;
        }
        if (Raw[I] == '\n' || (Raw[I] >= ' ' && Raw[I] <= '~')) {
          N->Buf[N->Len++] = (CHAR16)Raw[I];
        }
      }
    }
    gBS->FreePool(Raw);
  }

  N->Buf[N->Len] = L'\0';
  F->Close(F);
  StrCpyS(N->Msg, 48, L"Loaded");
}

STATIC
INT32
OpenNote(UINTN Vol, CONST CHAR16 *Path)
{
  NOTEDATA  *N = NULL;
  INT32     Slot;

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(NOTEDATA), (VOID **)&N))) {
    return -1;
  }
  ZeroMem(N, sizeof(*N));

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, NOTE_MAX * sizeof(CHAR16), (VOID **)&N->Buf))) {
    gBS->FreePool(N);
    return -1;
  }
  N->Buf[0] = L'\0';
  N->Vol = Vol;
  StrCpyS(N->Path, MAX_PATH, Path);
  NoteLoad(N);

  Slot = NewWin(W_NOTE, 52 * gCW, 18 * gCH, N);
  if (Slot < 0) {
    gBS->FreePool(N->Buf);
    gBS->FreePool(N);
  }
  return Slot;
}

STATIC
VOID
NoteInsert(NOTEDATA *N, CHAR16 Ch)
{
  if (N->Len + 2 >= NOTE_MAX) {
    return;
  }
  CopyMem(&N->Buf[N->Cur + 1], &N->Buf[N->Cur], (N->Len - N->Cur + 1) * sizeof(CHAR16));
  N->Buf[N->Cur] = Ch;
  N->Cur++;
  N->Len++;
  N->Dirty = TRUE;
  N->Msg[0] = L'\0';
}

STATIC
VOID
NoteKey(INT32 Slot, CONST RECT *C, EFI_INPUT_KEY *Key)
{
  NOTEDATA  *N = (NOTEDATA *)gWins[Slot].Data;
  NLAY      L;
  UINTN     Start;
  UINTN     Col;
  UINTN     End;
  UINTN     PrevStart;
  UINTN     PrevEnd;
  UINTN     I;

  NoteLayout(C, &L);

  if (Key->UnicodeChar == 0x13 || Key->ScanCode == SCAN_F2) {
    NoteSave(N);
  } else if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
    NoteInsert(N, L'\n');
  } else if (Key->UnicodeChar == CHAR_BACKSPACE) {
    if (N->Cur > 0) {
      CopyMem(&N->Buf[N->Cur - 1], &N->Buf[N->Cur], (N->Len - N->Cur + 1) * sizeof(CHAR16));
      N->Cur--;
      N->Len--;
      N->Dirty = TRUE;
      N->Msg[0] = L'\0';
    }
  } else if (Key->UnicodeChar == CHAR_TAB) {
    for (I = 0; I < 4; I++) {
      NoteInsert(N, L' ');
    }
  } else if (Key->UnicodeChar >= L' ' && Key->UnicodeChar <= L'~') {
    NoteInsert(N, Key->UnicodeChar);
  } else {
    Start = NLineStart(N, N->Cur);
    Col = N->Cur - Start;

    switch (Key->ScanCode) {
      case SCAN_LEFT:
        if (N->Cur > 0) {
          N->Cur--;
        }
        break;
      case SCAN_RIGHT:
        if (N->Cur < N->Len) {
          N->Cur++;
        }
        break;
      case SCAN_HOME:
        N->Cur = Start;
        break;
      case SCAN_END:
        N->Cur = NLineEnd(N, N->Cur);
        break;
      case SCAN_DELETE:
        if (N->Cur < N->Len) {
          CopyMem(&N->Buf[N->Cur], &N->Buf[N->Cur + 1], (N->Len - N->Cur) * sizeof(CHAR16));
          N->Len--;
          N->Dirty = TRUE;
        }
        break;
      case SCAN_UP:
      case SCAN_PAGE_UP:
        for (I = 0; I < ((Key->ScanCode == SCAN_PAGE_UP) ? (UINTN)L.Rows : 1); I++) {
          Start = NLineStart(N, N->Cur);
          if (Start == 0) {
            break;
          }
          PrevEnd = Start - 1;
          PrevStart = NLineStart(N, PrevEnd);
          N->Cur = PrevStart + ((Col < PrevEnd - PrevStart) ? Col : PrevEnd - PrevStart);
        }
        break;
      case SCAN_DOWN:
      case SCAN_PAGE_DOWN:
        for (I = 0; I < ((Key->ScanCode == SCAN_PAGE_DOWN) ? (UINTN)L.Rows : 1); I++) {
          End = NLineEnd(N, N->Cur);
          if (End >= N->Len) {
            break;
          }
          PrevStart = End + 1;
          PrevEnd = NLineEnd(N, PrevStart);
          N->Cur = PrevStart + ((Col < PrevEnd - PrevStart) ? Col : PrevEnd - PrevStart);
        }
        break;
      default:
        return;
    }
  }

  NoteVisible(N, L.Cols, L.Rows);
  InvalWin(Slot);
}

STATIC
VOID
NoteClick(INT32 Slot, CONST RECT *C, INT32 Px, INT32 Py)
{
  NOTEDATA  *N = (NOTEDATA *)gWins[Slot].Data;
  NLAY      L;
  UINTN     Line;
  UINTN     Pos;
  UINTN     End;
  UINTN     Col;

  NoteLayout(C, &L);

  if (Py < C->Y0 + L.TbH) {
    if (Px >= C->X0 + 2 * gS && Px < C->X0 + 2 * gS + 6 * gCW) {
      NoteSave(N);
      InvalWin(Slot);
    }
    return;
  }

  if (Py >= L.TextY && Py < L.TextY + L.Rows * gCH && Px >= L.TextX) {
    Line = N->Top + (UINTN)((Py - L.TextY) / gCH);
    Pos = NLinePos(N, Line);
    End = NLineEnd(N, Pos);
    Col = N->Left + (UINTN)((Px - L.TextX) / gCW);
    N->Cur = Pos + ((Col < End - Pos) ? Col : End - Pos);
    InvalClient(Slot);
  }
}

//
// ---------------------------------------------------------------
// App: System Info and About
// ---------------------------------------------------------------
//
STATIC
VOID
GuiMemTotals(UINT64 *FreeMb, UINT64 *TotalMb)
{
  UINTN                  MapSize = 0;
  UINTN                  MapKey;
  UINTN                  DescSize;
  UINT32                 DescVer;
  EFI_MEMORY_DESCRIPTOR  *Map = NULL;
  EFI_MEMORY_DESCRIPTOR  *D;
  UINT64                 Pages = 0;
  UINT64                 FreePages = 0;

  *FreeMb = 0;
  *TotalMb = 0;

  if (gBS->GetMemoryMap(&MapSize, NULL, &MapKey, &DescSize, &DescVer) != EFI_BUFFER_TOO_SMALL) {
    return;
  }
  MapSize += 2 * DescSize;
  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, MapSize, (VOID **)&Map))) {
    return;
  }
  if (!EFI_ERROR(gBS->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &DescVer))) {
    for (D = Map;
         (UINT8 *)D < (UINT8 *)Map + MapSize;
         D = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)D + DescSize)) {
      Pages += D->NumberOfPages;
      if (D->Type == EfiConventionalMemory) {
        FreePages += D->NumberOfPages;
      }
    }
    *FreeMb = FreePages / 256;
    *TotalMb = Pages / 256;
  }
  gBS->FreePool(Map);
}

STATIC
VOID
DrawSysInfo(CONST RECT *C)
{
  CHAR16     T[100];
  EFI_TIME   Tm;
  UINT64     Free;
  UINT64     Total;
  INT32      Y = C->Y0 + 4 * gS;
  INT32      X = C->X0 + 6 * gS;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);
  GuiMemTotals(&Free, &Total);

  DrawText(X, TextY(Y), L"HyNIX " HYNIX_VERSION L"   HyCORE " HYCORE_VERSION, C_NAVY);
  Y += gCH + 2 * gS;

  UnicodeSPrint(T, sizeof(T), L"Firmware:  %s", gST->FirmwareVendor);
  DrawTextN(X, TextY(Y), T, 40, C_BLACK);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"UEFI:      %u.%u", (UINT32)(gST->Hdr.Revision >> 16),
                (UINT32)((gST->Hdr.Revision & 0xFFFF) / 10));
  DrawText(X, TextY(Y), T, C_BLACK);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Screen:    %ux%u", (UINT32)gSW, (UINT32)gSH);
  DrawText(X, TextY(Y), T, C_BLACK);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Memory:    %lu MB free of %lu MB", Free, Total);
  DrawText(X, TextY(Y), T, C_BLACK);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Drives:    %u    Pointers: %u rel, %u abs", (UINT32)gVolCount,
                (UINT32)gSpCount, (UINT32)gApCount);
  DrawText(X, TextY(Y), T, C_BLACK);
  Y += gCH;

  UnicodeSPrint(T, sizeof(T), L"Mouse:     %d,%d  ps2=%s  events %u", gMx, gMy,
                gPs2Ok ? L"yes" : L"no", (UINT32)(gPtrEventsRel + gPtrEventsAbs));
  DrawTextN(X, TextY(Y), T, 46, C_BLACK);
  Y += gCH;

  if (!EFI_ERROR(gRT->GetTime(&Tm, NULL))) {
    UnicodeSPrint(T, sizeof(T), L"Date/time: %04u-%02u-%02u  %02u:%02u:%02u", (UINT32)Tm.Year,
                  (UINT32)Tm.Month, (UINT32)Tm.Day, (UINT32)Tm.Hour, (UINT32)Tm.Minute, (UINT32)Tm.Second);
    DrawText(X, TextY(Y), T, C_BLACK);
  }
}

//
// Word-wrapped paragraph in the About window.
//
STATIC
VOID
DrawWrap(CONST CHAR16 *Text, INT32 X, INT32 *Y, UINTN Cols, UINT32 Color)
{
  CHAR16  Line[100];
  UINTN   Len = 0;
  UINTN   I = 0;
  UINTN   K;
  UINTN   WordLen;
  UINTN   Start;

  if (Cols > 98) {
    Cols = 98;
  }

  while (Text[I] != L'\0') {
    while (Text[I] == L' ') {
      I++;
    }
    if (Text[I] == L'\0') {
      break;
    }

    Start = I;
    while (Text[I] != L'\0' && Text[I] != L' ') {
      I++;
    }
    WordLen = I - Start;

    if (Len > 0 && Len + 1 + WordLen > Cols) {
      Line[Len] = L'\0';
      DrawText(X, TextY(*Y), Line, Color);
      *Y += gCH;
      Len = 0;
    }

    if (Len > 0 && Len + 1 < Cols) {
      Line[Len++] = L' ';
    }
    for (K = 0; K < WordLen && Len + 1 < Cols; K++) {
      Line[Len++] = Text[Start + K];
    }

    if (Len + 1 >= Cols) {
      Line[Len] = L'\0';
      DrawText(X, TextY(*Y), Line, Color);
      *Y += gCH;
      Len = 0;
    }
  }

  if (Len > 0) {
    Line[Len] = L'\0';
    DrawText(X, TextY(*Y), Line, Color);
    *Y += gCH;
  }
  *Y += gS * 2;
}

STATIC
VOID
DrawAbout(CONST RECT *C)
{
  INT32  Y = C->Y0 + 6 * gS;
  INT32  X = C->X0 + 8 * gS;
  UINTN  Cols = (UINTN)((C->X1 - C->X0 - 16 * gS) / gCW) - 1;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);

  HyLogoMark(gScene, gSW, gSW, gSH, C->X1 - 40 * gS, C->Y0 + 40 * gS, 24 * gS, gTheme.Accent, C_TEXT);

  DrawText(X, TextY(Y), L"HyNIX " HYNIX_VERSION, gTheme.Accent);
  Y += gCH;
  DrawText(X, TextY(Y), L"HyCORE shell " HYCORE_VERSION, C_TEXT);
  Y += gCH + 2 * gS;
  DrawText(X, TextY(Y), L"The HyperTract operating system.", C_TEXT);
  Y += gCH;
  DrawText(X, TextY(Y), L"Formerly known as AIOS.", C_DIM);
  Y += gCH * 2;

  DrawWrap(L"Copyright (C) 2026 HyperTract. All rights reserved.", X, &Y, Cols, C_TEXT);
  DrawWrap(
    L"HyNIX is a software product developed by HyperTract. The HyNIX name, branding, "
    L"interface and associated original materials are the property of HyperTract, "
    L"except for third-party components, which remain subject to their respective licenses.",
    X, &Y, Cols, C_BLACK);
  DrawWrap(L"HyperTract(TM) is a trademark of HyperTract. All rights reserved.", X, &Y, Cols, C_BLACK);
  DrawWrap(L"(C) 2026 HyperTract. All rights reserved.", X, &Y, Cols, C_DIM);

  DrawText(X, TextY(Y), L"F1 launcher   F3 next   F4 close   F10 shell", C_DIM);
}

//
// ---------------------------------------------------------------
// App: Calculator
//
// Values are kept as integers scaled by 100 (two decimal places), so
// the arithmetic stays exact and no floating point is needed.
// ---------------------------------------------------------------
//
#define CALC_MAX_ENTRY  14
#define CALC_SCALE      100
#define CALC_LIMIT      9999999999LL     // 99,999,999.99

typedef struct {
  CHAR16   Entry[CALC_MAX_ENTRY + 1];
  INT64    Acc;
  CHAR16   Op;
  BOOLEAN  Typing;            // Entry is being typed (next digit starts fresh if not)
  BOOLEAN  Error;
} CALCDATA;

typedef struct {
  INT32  Dx;
  INT32  Dy;
  INT32  Dw;
  INT32  Dh;
  INT32  Gx;
  INT32  Gy;
  INT32  Bw;
  INT32  Bh;
  INT32  Gap;
} CALCLAY;

STATIC CONST CHAR16 *CONST  gCalcKeys[5][4] = {
  { L"C",  L"CE", L"Del", L"/" },
  { L"7",  L"8",  L"9",   L"*" },
  { L"4",  L"5",  L"6",   L"-" },
  { L"1",  L"2",  L"3",   L"+" },
  { L"0",  L".",  L"+/-", L"=" }
};

STATIC
VOID
CalcLayout(CONST RECT *C, CALCLAY *L)
{
  INT32  W = C->X1 - C->X0;
  INT32  H = C->Y1 - C->Y0;
  INT32  M = 4 * gS;

  L->Gap = 3 * gS;
  L->Dx = C->X0 + M;
  L->Dy = C->Y0 + M;
  L->Dw = Imax(8 * gCW, W - 2 * M);
  L->Dh = 4 * gCH;
  L->Gx = L->Dx;
  L->Gy = L->Dy + L->Dh + L->Gap;
  L->Bw = Imax(4 * gCW, (L->Dw - 3 * L->Gap) / 4);
  L->Bh = Imax(gCH, (H - 2 * M - L->Dh - L->Gap - 4 * L->Gap) / 5);
}

//
// Fixed-point value -> text, with trailing zeros trimmed.
//
STATIC
VOID
CalcFormat(INT64 Value, CHAR16 *Out, UINTN OutChars)
{
  CHAR16   Digits[24];
  CHAR16   Tmp[40];
  UINTN    N = 0;
  UINTN    O = 0;
  BOOLEAN  Neg = (BOOLEAN)(Value < 0);
  UINT64   Abs = Neg ? (UINT64)(-Value) : (UINT64)Value;
  UINT64   Whole = Abs / CALC_SCALE;
  UINT32   Frac = (UINT32)(Abs % CALC_SCALE);

  do {
    Digits[N++] = (CHAR16)(L'0' + (CHAR16)(Whole % 10));
    Whole /= 10;
  } while (Whole != 0 && N < sizeof(Digits) / sizeof(Digits[0]));

  if (Neg) {
    Tmp[O++] = L'-';
  }
  while (N > 0) {
    Tmp[O++] = Digits[--N];
  }
  if (Frac != 0) {
    Tmp[O++] = L'.';
    Tmp[O++] = (CHAR16)(L'0' + (Frac / 10));
    if ((Frac % 10) != 0) {
      Tmp[O++] = (CHAR16)(L'0' + (Frac % 10));
    }
  }
  Tmp[O] = L'\0';

  StrCpyS(Out, OutChars, Tmp);
}

STATIC
INT64
CalcParse(CONST CHAR16 *S)
{
  INT64    V = 0;
  UINTN    Frac = 0;
  BOOLEAN  Neg = FALSE;
  BOOLEAN  Dot = FALSE;

  if (*S == L'-') {
    Neg = TRUE;
    S++;
  }

  for (; *S != L'\0'; S++) {
    if (*S == L'.') {
      Dot = TRUE;
      continue;
    }
    if (*S < L'0' || *S > L'9') {
      continue;
    }
    if (Dot) {
      if (Frac < 2) {
        V = V * 10 + (INT64)(*S - L'0');
        Frac++;
      }
    } else if (V < 1000000000000LL) {
      V = V * 10 + (INT64)(*S - L'0');
    }
  }

  while (Frac < 2) {
    V *= 10;
    Frac++;
  }

  return Neg ? -V : V;
}

STATIC
BOOLEAN
CalcApply(INT64 A, INT64 B, CHAR16 Op, INT64 *Out)
{
  INT64  R;
  INT64  AbsA;
  INT64  AbsB;

  switch (Op) {
    case L'+':
    case L'-':
      R = (Op == L'+') ? (A + B) : (A - B);
      // Overflow: both operands had the same sign but the result flipped.
      if (Op == L'+' && ((A > 0 && B > 0 && R < 0) || (A < 0 && B < 0 && R > 0))) {
        return FALSE;
      }
      if (Op == L'-' && ((A > 0 && B < 0 && R < 0) || (A < 0 && B > 0 && R > 0))) {
        return FALSE;
      }
      break;
    case L'*':
      AbsA = (A < 0) ? -A : A;
      AbsB = (B < 0) ? -B : B;
      if (AbsA != 0 && AbsB > MAX_INT64 / AbsA) {
        return FALSE;
      }
      R = (A * B) / CALC_SCALE;
      break;
    case L'/':
      if (B == 0) {
        return FALSE;
      }
      AbsA = (A < 0) ? -A : A;
      if (AbsA > MAX_INT64 / CALC_SCALE) {
        return FALSE;
      }
      R = (A * CALC_SCALE) / B;
      break;
    default:
      *Out = B;
      return TRUE;
  }

  if (R > CALC_LIMIT || R < -CALC_LIMIT) {
    return FALSE;
  }

  *Out = R;
  return TRUE;
}

STATIC
VOID
CalcReset(CALCDATA *D)
{
  D->Acc = 0;
  D->Op = 0;
  D->Typing = FALSE;
  D->Error = FALSE;
  StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"0");
}

STATIC
VOID
CalcError(CALCDATA *D)
{
  D->Error = TRUE;
  D->Op = 0;
  D->Typing = FALSE;
  StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"Error");
}

STATIC
VOID
CalcDigit(CALCDATA *D, CHAR16 Digit)
{
  UINTN  Len;

  if (D->Error) {
    CalcReset(D);
  }
  if (!D->Typing) {
    D->Entry[0] = L'\0';
    D->Typing = TRUE;
  }

  Len = StrLen(D->Entry);
  if (Len >= CALC_MAX_ENTRY) {
    return;
  }
  if (Len == 0) {
    D->Entry[0] = Digit;
    D->Entry[1] = L'\0';
    return;
  }
  if (Len == 1 && D->Entry[0] == L'0') {          // replace a leading zero
    D->Entry[0] = Digit;
    return;
  }
  if (Len == 2 && D->Entry[0] == L'-' && D->Entry[1] == L'0') {
    D->Entry[1] = Digit;
    return;
  }

  D->Entry[Len] = Digit;
  D->Entry[Len + 1] = L'\0';
}

STATIC
VOID
CalcDot(CALCDATA *D)
{
  UINTN  Len;

  if (D->Error) {
    CalcReset(D);
  }
  if (!D->Typing) {
    StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"0.");
    D->Typing = TRUE;
    return;
  }

  for (Len = 0; D->Entry[Len] != L'\0'; Len++) {
    if (D->Entry[Len] == L'.') {
      return;
    }
  }
  if (Len + 1 >= CALC_MAX_ENTRY) {
    return;
  }
  D->Entry[Len] = L'.';
  D->Entry[Len + 1] = L'\0';
}

STATIC
VOID
CalcBack(CALCDATA *D)
{
  UINTN  Len;

  if (D->Error) {
    CalcReset(D);
    return;
  }
  if (!D->Typing) {
    return;
  }

  Len = StrLen(D->Entry);
  if (Len > 1) {
    D->Entry[Len - 1] = L'\0';
  }
  if (StrLen(D->Entry) == 0 || StrCmp(D->Entry, L"-") == 0) {
    StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"0");
    D->Typing = FALSE;
  }
}

STATIC
VOID
CalcSign(CALCDATA *D)
{
  CHAR16  Tmp[CALC_MAX_ENTRY + 2];

  if (D->Error) {
    CalcReset(D);
    return;
  }
  if (!D->Typing) {
    StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"0");
    D->Typing = TRUE;
  }

  if (D->Entry[0] == L'-') {
    StrCpyS(Tmp, CALC_MAX_ENTRY + 2, D->Entry + 1);
    StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, Tmp);
  } else {
    Tmp[0] = L'-';
    StrCpyS(Tmp + 1, CALC_MAX_ENTRY + 1, D->Entry);
    StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, Tmp);
  }
}

STATIC
VOID
CalcOperator(CALCDATA *D, CHAR16 Op)
{
  INT64  V;
  INT64  R;

  if (D->Error) {
    return;
  }

  V = CalcParse(D->Entry);
  if (D->Typing) {
    if (D->Op != 0) {
      if (!CalcApply(D->Acc, V, D->Op, &R)) {
        CalcError(D);
        return;
      }
      D->Acc = R;
    } else {
      D->Acc = V;
    }
    D->Typing = FALSE;
  }

  D->Op = Op;
  CalcFormat(D->Acc, D->Entry, CALC_MAX_ENTRY + 1);
}

STATIC
VOID
CalcEquals(CALCDATA *D)
{
  INT64  V;
  INT64  R;

  if (D->Error) {
    return;
  }

  V = CalcParse(D->Entry);
  if (D->Op != 0) {
    if (!CalcApply(D->Acc, V, D->Op, &R)) {
      CalcError(D);
      return;
    }
    D->Acc = R;
    D->Op = 0;
  } else {
    D->Acc = V;
  }

  D->Typing = FALSE;
  CalcFormat(D->Acc, D->Entry, CALC_MAX_ENTRY + 1);
}

STATIC
VOID
CalcLabel(CALCDATA *D, CONST CHAR16 *Label)
{
  if (Label[1] != L'\0') {
    if (StrCmp(Label, L"CE") == 0) {
      D->Error = FALSE;
      D->Typing = FALSE;
      StrCpyS(D->Entry, CALC_MAX_ENTRY + 1, L"0");
    } else if (StrCmp(Label, L"Del") == 0) {
      CalcBack(D);
    } else if (StrCmp(Label, L"+/-") == 0) {
      CalcSign(D);
    }
    return;
  }

  if (Label[0] >= L'0' && Label[0] <= L'9') {
    CalcDigit(D, Label[0]);
  } else if (Label[0] == L'.') {
    CalcDot(D);
  } else if (Label[0] == L'C') {
    CalcReset(D);
  } else if (Label[0] == L'=') {
    CalcEquals(D);
  } else {
    CalcOperator(D, Label[0]);
  }
}

STATIC
VOID
DrawCalc(INT32 Slot, CONST RECT *C, BOOLEAN Focused)
{
  CALCDATA  *D = (CALCDATA *)gWins[Slot].Data;
  CALCLAY   L;
  INT32     R;
  INT32     K;
  INT32     X;
  INT32     Y;
  CHAR16    Tmp[48];
  CHAR16    Pending[64];
  UINTN     Len;

  Fill(C->X0, C->Y0, C->X1 - C->X0, C->Y1 - C->Y0, C_FACE);
  CalcLayout(C, &L);

  Sunken(L.Dx, L.Dy, L.Dw, L.Dh, Focused ? 0xE8F4E8 : 0xE4E4E4);

  if (D->Error) {
    DrawText(L.Dx + 4 * gS, TextY(L.Dy + gS), L"Error - press C", 0x800000);
  } else if (D->Op != 0) {
    CalcFormat(D->Acc, Tmp, sizeof(Tmp) / sizeof(Tmp[0]));
    UnicodeSPrint(Pending, sizeof(Pending), L"%s %c", Tmp, D->Op);
    DrawText(L.Dx + 4 * gS, TextY(L.Dy + gS), Pending, C_DK);
  }

  Len = StrLen(D->Entry);
  X = L.Dx + L.Dw - 4 * gS - (INT32)Len * gCW;
  DrawTextN(X, TextY(L.Dy + 2 * gCH), D->Entry, 20, D->Error ? 0x800000 : C_BLACK);

  for (R = 0; R < 5; R++) {
    for (K = 0; K < 4; K++) {
      X = L.Gx + K * (L.Bw + L.Gap);
      Y = L.Gy + R * (L.Bh + L.Gap);
      Button(X, Y, L.Bw, L.Bh, gCalcKeys[R][K], FALSE);
    }
  }
}

STATIC
VOID
CalcClick(INT32 Slot, CONST RECT *C, INT32 Px, INT32 Py)
{
  CALCDATA  *D = (CALCDATA *)gWins[Slot].Data;
  CALCLAY   L;
  INT32     R;
  INT32     K;
  INT32     X;
  INT32     Y;

  CalcLayout(C, &L);

  for (R = 0; R < 5; R++) {
    for (K = 0; K < 4; K++) {
      X = L.Gx + K * (L.Bw + L.Gap);
      Y = L.Gy + R * (L.Bh + L.Gap);
      if (Px >= X && Px < X + L.Bw && Py >= Y && Py < Y + L.Bh) {
        CalcLabel(D, gCalcKeys[R][K]);
        InvalClient(Slot);
        return;
      }
    }
  }
}

STATIC
VOID
CalcKey(INT32 Slot, CONST RECT *C, EFI_INPUT_KEY *Key)
{
  CALCDATA  *D = (CALCDATA *)gWins[Slot].Data;
  CHAR16    Ch = Key->UnicodeChar;

  UNREFERENCED_PARAMETER(C);

  if (D->Error && Ch != L'c' && Ch != L'C' && Key->ScanCode != SCAN_ESC) {
    return;
  }

  if (Ch >= L'0' && Ch <= L'9') {
    CalcDigit(D, Ch);
  } else if (Ch == L'.') {
    CalcDot(D);
  } else if (Ch == L'+' || Ch == L'-' || Ch == L'*' || Ch == L'/') {
    CalcOperator(D, Ch);
  } else if (Ch == L'=' || Ch == CHAR_CARRIAGE_RETURN) {
    CalcEquals(D);
  } else if (Ch == L'c' || Ch == L'C' || Ch == 0x03 || Key->ScanCode == SCAN_ESC) {
    CalcReset(D);
  } else if (Ch == CHAR_BACKSPACE || Key->ScanCode == SCAN_DELETE) {
    CalcBack(D);
  } else if (Ch == L'x' || Ch == L'X') {
    CalcOperator(D, L'*');
  } else {
    return;
  }

  InvalClient(Slot);
}

STATIC
INT32
OpenCalc(VOID)
{
  CALCDATA  *D;
  INT32     Slot;

  Slot = FindWin(W_CALC);
  if (Slot >= 0) {
    BringToFront(Slot);
    return Slot;
  }

  if (EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, sizeof(CALCDATA), (VOID **)&D))) {
    return -1;
  }
  ZeroMem(D, sizeof(*D));
  CalcReset(D);

  Slot = NewWin(W_CALC, 34 * gCW, 21 * gCH, D);
  if (Slot < 0) {
    gBS->FreePool(D);
  }
  return Slot;
}

//
// ---------------------------------------------------------------
// Window drawing, taskbar, launcher
// ---------------------------------------------------------------
//
// Defined further down with the pointer code; Settings toggles it.
STATIC VOID Ps2MouseInit(VOID);

#include "apps.inc"

STATIC
VOID
DrawWindow(INT32 Slot, BOOLEAN Focused)
{
  RECT     R;
  RECT     C;
  RECT     B;
  CHAR16   Tmp[MAX_PATH + 24];
  CONST CHAR16  *Title;

  WinRect(Slot, &R);
  if (!RectsTouch(&R, &gDirty)) {
    return;
  }

  ClipTo(R.X0, R.Y0, R.X1, R.Y1);

  // A soft drop shadow makes the focused window stand out on the desktop.
  if (Focused) {
    Fill(R.X0 + 3 * gS, R.Y0 + 3 * gS, R.X1 - R.X0, R.Y1 - R.Y0, 0x05070C);
  }
  Fill(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0, Focused ? 0x3A4761 : C_BORDER);
  Fill(R.X0 + gS, R.Y0 + gS, R.X1 - R.X0 - 2 * gS, R.Y1 - R.Y0 - 2 * gS, C_FACE);

  // title bar
  DrawTitleBar(R.X0 + gB, R.Y0 + gB, R.X1 - R.X0 - 2 * gB, gTH, Focused);
  Title = WinTitle(Slot, Tmp, sizeof(Tmp));
  DrawTextN(R.X0 + gB + 4 * gS, TextY(R.Y0 + gB + (gTH - gCH) / 2), Title,
            (UINTN)((R.X1 - R.X0 - 2 * gB - 3 * (gTH)) / gCW), Focused ? gTheme.ChromeText : gTheme.ChromeDim);

  TitleBtn(Slot, 0, &B);
  Button(B.X0, B.Y0, B.X1 - B.X0, B.Y1 - B.Y0, L"x", FALSE);
  if (HasMax(gWins[Slot].Type)) {
    TitleBtn(Slot, 1, &B);
    Button(B.X0, B.Y0, B.X1 - B.X0, B.Y1 - B.Y0, gWins[Slot].Max ? L"=" : L"+", FALSE);
  }
  TitleBtn(Slot, 2, &B);
  Button(B.X0, B.Y0, B.X1 - B.X0, B.Y1 - B.Y0, L"_", FALSE);

  // client
  WinClient(Slot, &C);
  ClipTo(C.X0, C.Y0, C.X1, C.Y1);

  switch (gWins[Slot].Type) {
    case W_TERM:
      DrawTerm(Slot, &C, Focused);
      break;
    case W_FILES:
      DrawFiles(Slot, &C);
      break;
    case W_NOTE:
      DrawNote(Slot, &C, Focused);
      break;
    case W_SYSINFO:
      DrawSysInfo(&C);
      break;
    case W_ABOUT:
      DrawAbout(&C);
      break;
    case W_CALC:
      DrawCalc(Slot, &C, Focused);
      break;
    case W_SETTINGS:
      DrawSettings(Slot, &C);
      break;
    case W_MONITOR:
      DrawMonitor(Slot, &C);
      break;
    case W_BROWSER:
      DrawBrowser(Slot, &C, Focused);
      break;
    case W_NET:
      DrawNet(Slot, &C);
      break;
    case W_INSTALL:
      DrawInstall(Slot, &C);
      break;
    default:
      break;
  }
}

STATIC
INT32
TaskBtnWidth(VOID)
{
  INT32  Avail = gSW - (13 * gCW + 10 * gS) - (26 * gCW + 14 * gS);
  INT32  W = 15 * gCW;

  if (gWinCount > 0 && Avail / (INT32)gWinCount < W) {
    W = Avail / (INT32)gWinCount;
  }
  return Imax(W, 5 * gCW);
}

STATIC INT32 TaskClockW(VOID) { return (gCfg.Seconds ? 10 : 7) * gCW; }
STATIC INT32 TaskBellX(VOID)  { return gSW - TaskClockW() - 9 * gCW - 8 * gS; }

STATIC CHAR16  gMenuQuery[24];
STATIC UINTN   gMenuQueryLen = 0;

STATIC VOID DrawIconPic(INT32 Kind, INT32 X, INT32 Y);

STATIC
BOOLEAN
MenuIsSep(INT32 I)
{
  return (BOOLEAN)(gMenu[I].Label == NULL);
}

//
// Case-insensitive substring test, so "mon" finds "System Monitor".
//
STATIC
BOOLEAN
TextContains(
  CONST CHAR16  *Text,
  CONST CHAR16  *Needle
  )
{
  UINTN  I;

  if (Needle[0] == L'\0') {
    return TRUE;
  }

  for (; *Text != L'\0'; Text++) {
    for (I = 0; Needle[I] != L'\0'; I++) {
      if (Text[I] == L'\0' || Up(Text[I]) != Up(Needle[I])) {
        break;
      }
    }
    if (Needle[I] == L'\0') {
      return TRUE;
    }
  }
  return FALSE;
}

STATIC
BOOLEAN
MenuShown(INT32 I)
{
  return (BOOLEAN)(I >= 0 && I < (INT32)MENU_COUNT && !MenuIsSep(I) && TextContains(gMenu[I].Label, gMenuQuery));
}

STATIC
INT32
MenuItemH(INT32 I)
{
  return MenuIsSep(I) ? 3 * gS : gCH + 8 * gS;
}

//
// Where the first app entry starts, below the header and the search box.
//
STATIC
INT32
MenuItemsTop(VOID)
{
  return 56 * gS;
}

//
// Distance from the top of the menu to item I.
//
STATIC
INT32
MenuTop(INT32 Index)
{
  INT32  I;
  INT32  Y = 0;

  for (I = 0; I < Index && I < (INT32)MENU_COUNT; I++) {
    Y += MenuItemH(I);
  }
  return Y;
}

STATIC
INT32
MenuFind(INT32 Py, CONST RECT *R)
{
  INT32  I;
  INT32  Y;

  for (I = 0; I < (INT32)MENU_COUNT; I++) {
    Y = R->Y0 + MenuItemsTop() + MenuTop(I);
    if (MenuShown(I) && Py >= Y && Py < Y + MenuItemH(I)) {
      return I;
    }
  }
  return -1;
}

//
// Moves the highlight one entry up or down, skipping separators.
//
STATIC
INT32
MenuMove(INT32 From, INT32 Dir)
{
  INT32  I = From;

  for (;;) {
    I += Dir;
    if (I < 0 || I >= (INT32)MENU_COUNT) {
      return From;
    }
    if (MenuShown(I)) {
      return I;
    }
  }
}

STATIC
VOID
MenuRect(RECT *R)
{
  INT32  W = Imax(25 * gCW, 240);
  INT32  H = MenuItemsTop() + MenuTop((INT32)MENU_COUNT) + 26 * gS;

  if (H > gSH - gTB - 8) {
    H = gSH - gTB - 8;
  }
  SetRect(R, 4 * gS, gSH - gTB - H - 4 * gS, W, H);
}

STATIC
VOID
DrawTaskbar(VOID)
{
  INT32     Y = gSH - gTB;
  INT32     X;
  INT32     Bw = TaskBtnWidth();
  UINTN     I;
  INT32     Focus = FocusSlot();
  CHAR16    T[40];
  CHAR16    Tmp[MAX_PATH + 24];
  EFI_TIME  Tm;
  INT32     Slot;
  INT32     StartW = 11 * gCW;
  INT32     BellX = TaskBellX();
  CONST CHAR16  *Title;

  ClipTo(0, Y, gSW, gSH);

  Fill(0, Y, gSW, gTB, gTheme.Chrome0);
  Fill(0, Y, gSW, gS, gTheme.Border);
  Fill(0, Y, StartW + 10 * gS, gS, gTheme.Accent);

  // Start button
  Fill(4 * gS, Y + 4 * gS, StartW, gTB - 8 * gS, gMenuOpen ? gTheme.Accent : gTheme.Chrome1);
  DrawText(4 * gS + 5 * gS, TextY(Y + (gTB - gCH) / 2), L"HyNIX", gMenuOpen ? C_WHITE : gTheme.ChromeText);

  // Window buttons
  X = 4 * gS + StartW + 8 * gS;
  for (I = 0; I < gWinCount; I++) {
    BOOLEAN  Active;

    Slot = gOrder[I];
    Title = WinTitle(Slot, Tmp, sizeof(Tmp));
    Active = (BOOLEAN)(Slot == Focus && !gWins[Slot].Minimized);

    if (X + Bw > BellX - 2 * gS) {
      break;
    }

    Fill(X, Y + 4 * gS, Bw - 4 * gS, gTB - 8 * gS, Active ? gTheme.Chrome1 : gTheme.Chrome0);
    if (Active) {
      Fill(X, Y + gTB - 2 * gS, Bw - 4 * gS, 2 * gS, gTheme.Accent);
    }
    DrawTextEllipsis(X + 3 * gS, TextY(Y + (gTB - gCH) / 2), Title, (UINTN)((Bw - 8 * gS) / gCW),
                     Active ? gTheme.ChromeText : gTheme.ChromeDim);
    X += Bw;
  }

  // Network dot
  Fill(BellX - 6 * gCW, Y + (gTB - 3 * gS) / 2, 3 * gS, 3 * gS,
       gNetLink ? 0x35C08C : 0x6B7488);

  // Notification bell with unread badge
  if (gNotifyOpen) {
    Fill(BellX, Y + 4 * gS, 5 * gCW, gTB - 8 * gS, gTheme.Accent);
  }
  {
    UINT32  BellColor = gNotifyOpen ? C_WHITE : gTheme.ChromeDim;
    INT32   Bx = BellX + 4 * gS;
    INT32   By = Y + gTB / 2 - 6 * gS;

    Fill(Bx + 3 * gS, By, 4 * gS, 6 * gS, BellColor);      // dome
    Fill(Bx + 2 * gS, By + 3 * gS, 6 * gS, 3 * gS, BellColor);
    Fill(Bx + 5 * gS, By + 6 * gS, 2 * gS, 2 * gS, BellColor);
    Fill(Bx, By + 8 * gS, 10 * gS, gS, BellColor);          // rim
  }
  if (gNotifyUnread > 0) {
    UnicodeSPrint(T, sizeof(T), L"%u", (UINT32)gNotifyUnread);
    Fill(BellX + 4 * gCW, Y + 4 * gS, 2 * gS + (INT32)StrLen(T) * gCW, gCH, gTheme.Accent);
    DrawText(BellX + 4 * gCW + 1 * gS, TextY(Y + 4 * gS), T, C_WHITE);
  }

  // Clock and date
  if (!EFI_ERROR(gRT->GetTime(&Tm, NULL))) {
    if (gCfg.Seconds) {
      UnicodeSPrint(T, sizeof(T), L"%02u:%02u:%02u", (UINT32)Tm.Hour, (UINT32)Tm.Minute, (UINT32)Tm.Second);
    } else {
      UnicodeSPrint(T, sizeof(T), L"%02u:%02u", (UINT32)Tm.Hour, (UINT32)Tm.Minute);
    }
    DrawText(gSW - 6 * gS - (INT32)StrLen(T) * gCW, TextY(Y + 3 * gS), T, gTheme.ChromeText);

    UnicodeSPrint(T, sizeof(T), L"%04u-%02u-%02u", (UINT32)Tm.Year, (UINT32)Tm.Month, (UINT32)Tm.Day);
    DrawText(gSW - 6 * gS - (INT32)StrLen(T) * gCW, TextY(Y + 3 * gS + gCH), T, gTheme.ChromeDim);
  }

  if (gKbMouse) {
    DrawText(BellX - 16 * gCW, TextY(Y + (gTB - gCH) / 2), L"KEY-MOUSE", gTheme.Accent);
  }
}

//
// Map a launcher action to an icon picture.
//
STATIC
INT32
MenuIconKind(
  INT32  Action
  )
{
  switch (Action) {
    case 0:  return 0;          // terminal
    case 1:  return 1;          // folder
    case 2:  return 2;          // note
    case 3:  return 3;          // calculator
    case 4:  return 4;          // info
    case 5:  return 5;          // settings
    case 6:  return 6;          // monitor
    case 7:  return 7;          // browser
    case 8:  return 8;          // network
    case 9:  return 9;          // installer
    case 10: return 4;          // about
    case 11: return 10;         // restart
    case 12: return 11;         // shut down
    default: return 12;         // exit
  }
}

STATIC
VOID
DrawMenu(VOID)
{
  RECT     R;
  INT32    I;
  INT32    Y;
  CHAR16   T[80];
  INT32    TextX;

  MenuRect(&R);
  if (!RectsTouch(&R, &gDirty)) {
    return;
  }

  ClipTo(R.X0, R.Y0, R.X1, R.Y1);

  // Panel with a shadow and an accent strip.
  Fill(R.X0 + 3 * gS, R.Y0 + 3 * gS, R.X1 - R.X0, R.Y1 - R.Y0, 0x05070C);
  Fill(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0, C_MENU);
  Fill(R.X0, R.Y0, R.X1 - R.X0, gS, C_BORDER);
  Fill(R.X0, R.Y0, R.X1 - R.X0, 3 * gS, gTheme.Accent);

  // Header
  DrawText(R.X0 + 6 * gS, TextY(R.Y0 + 7 * gS), L"HyNIX", gTheme.Accent);
  DrawText(R.X1 - 6 * gS - 7 * gCW, TextY(R.Y0 + 7 * gS), L"LAUNCHER", C_DIM);

  // Search box
  Sunken(R.X0 + 6 * gS, R.Y0 + 22 * gS, R.X1 - R.X0 - 12 * gS, 20 * gS, C_SURF);
  TextX = R.X0 + 9 * gS;
  if (gMenuQueryLen == 0) {
    DrawText(TextX, TextY(R.Y0 + 27 * gS), L"Type to search apps", C_DIM);
  } else {
    DrawTextN(TextX, TextY(R.Y0 + 27 * gS), gMenuQuery, 18, C_TEXT);
  }

  for (I = 0; I < (INT32)MENU_COUNT; I++) {
    Y = R.Y0 + MenuItemsTop() + MenuTop(I);

    if (MenuIsSep(I)) {
      Fill(R.X0 + 8 * gS, Y + gS, R.X1 - R.X0 - 16 * gS, gS, C_BORDER);
      continue;
    }
    if (!MenuShown(I)) {
      continue;
    }

    if (I == gMenuSel) {
      Fill(R.X0 + 4 * gS, Y, R.X1 - R.X0 - 8 * gS, MenuItemH(I), gTheme.MenuHot);
      Fill(R.X0 + 4 * gS, Y, 2 * gS, MenuItemH(I), gTheme.Accent);
    }

    DrawIconPic(MenuIconKind(gMenu[I].Action), R.X0 + 10 * gS, Y + 4 * gS);
    DrawText(R.X0 + 32 * gS, TextY(Y + 4 * gS), gMenu[I].Label, C_TEXT);
  }

  UnicodeSPrint(T, sizeof(T), L"F1 close   Enter open");
  DrawText(R.X0 + 6 * gS, TextY(R.Y1 - 10 * gS), T, C_DIM);
}

//
// Desktop icons (double-click to open)
//
#define ICON_COUNT  6

STATIC CONST CHAR16  *gIconNames[ICON_COUNT] = {
  L"Terminal", L"Files", L"Notepad", L"Settings", L"Browser", L"Monitor"
};
STATIC CONST INT32   gIconActions[ICON_COUNT] = { 0, 1, 2, 5, 7, 6 };   // launcher actions
STATIC INT32         gIconSel = -1;

STATIC
VOID
IconRect(INT32 I, RECT *R)
{
  INT32  CellW = 10 * gCW;
  INT32  CellH = 32 + gCH + 14;

  SetRect(R, 10, 28 + I * (CellH + 8), CellW, CellH);
}

//
// A filled circle, one row at a time. Used by the icon set so all app
// symbols share the same rounded look.
//
STATIC
VOID
DrawDisc(INT32 Cx, INT32 Cy, INT32 R, UINT32 Color)
{
  INT32  Dy;
  INT32  Dx;

  for (Dy = -R; Dy <= R; Dy++) {
    for (Dx = R; Dx >= 0; Dx--) {
      if (Dx * Dx + Dy * Dy <= R * R) {
        break;
      }
    }
    Fill(Cx - Dx, Cy + Dy, 2 * Dx + 1, 1, Color);
  }
}

STATIC
VOID
DrawIconPic(INT32 Kind, INT32 X, INT32 Y)
{
  INT32  I;

  switch (Kind) {
    case 0:                                         // terminal
      Fill(X + 2, Y + 5, 28, 23, gTheme.Chrome1);
      Fill(X + 4, Y + 7, 24, 19, 0x08101A);
      Fill(X + 2, Y + 5, 28, 2, gTheme.Accent);
      DrawGlyph(X + 8, Y + 11, L'>', 0x8FE3C0);
      Fill(X + 16, Y + 19, 8, 2, 0x8FE3C0);
      break;
    case 1:                                         // folder
      Fill(X + 2, Y + 8, 13, 5, gTheme.Accent);
      Fill(X + 2, Y + 12, 28, 17, gTheme.Accent);
      Fill(X + 4, Y + 14, 24, 13, 0x24304A);
      Fill(X + 2, Y + 12, 28, 1, C_WHITE);
      break;
    case 2:                                         // notepad
      Fill(X + 8, Y + 3, 16, 26, C_SH);
      Fill(X + 9, Y + 4, 14, 24, C_WHITE);
      Fill(X + 9, Y + 4, 14, 4, gTheme.Accent);
      for (I = 0; I < 5; I++) {
        Fill(X + 12, Y + 11 + I * 4, 8, 2, 0x8A94A8);
      }
      break;
    case 3:                                         // calculator
      Fill(X + 7, Y + 3, 18, 26, gTheme.Chrome1);
      Fill(X + 9, Y + 5, 14, 5, 0x08101A);
      {
        INT32  R;
        INT32  C;
        for (R = 0; R < 4; R++) {
          for (C = 0; C < 3; C++) {
            Fill(X + 9 + C * 5, Y + 13 + R * 4, 3, 3, gTheme.Accent);
          }
        }
      }
      break;
    case 5:                                         // settings gear
      DrawDisc(X + 16, Y + 16, 12, gTheme.Accent);
      Fill(X + 13, Y + 1, 6, 5, gTheme.Accent);
      Fill(X + 13, Y + 26, 6, 5, gTheme.Accent);
      Fill(X + 1, Y + 13, 5, 6, gTheme.Accent);
      Fill(X + 26, Y + 13, 5, 6, gTheme.Accent);
      DrawDisc(X + 16, Y + 16, 5, gTheme.Chrome0);
      break;
    case 6:                                         // monitor
      Fill(X + 2, Y + 4, 28, 18, gTheme.Accent);
      Fill(X + 4, Y + 6, 24, 14, 0x08101A);
      Fill(X + 7, Y + 15, 3, 4, C_WHITE);
      Fill(X + 12, Y + 12, 3, 7, C_WHITE);
      Fill(X + 17, Y + 9, 3, 10, C_WHITE);
      Fill(X + 22, Y + 6, 3, 13, 0x59D2A8);
      Fill(X + 14, Y + 22, 4, 6, gTheme.Chrome1);
      Fill(X + 8, Y + 28, 16, 3, gTheme.Chrome1);
      break;
    case 7:                                         // browser globe
      DrawDisc(X + 16, Y + 16, 13, gTheme.Accent);
      DrawDisc(X + 16, Y + 16, 11, 0x18324E);
      Fill(X + 15, Y + 5, 2, 22, C_WHITE);
      Fill(X + 5, Y + 15, 22, 2, C_WHITE);
      Fill(X + 8, Y + 9, 16, 1, 0x8FB6E0);
      Fill(X + 8, Y + 22, 16, 1, 0x8FB6E0);
      break;
    case 8:                                         // network
      Fill(X + 4, Y + 5, 8, 8, gTheme.Accent);
      Fill(X + 20, Y + 5, 8, 8, gTheme.Accent);
      Fill(X + 12, Y + 19, 8, 8, gTheme.Accent);
      Fill(X + 11, Y + 8, 10, 2, 0x8FB6E0);
      Fill(X + 15, Y + 12, 2, 8, 0x8FB6E0);
      break;
    case 9:                                         // installer / box
      Fill(X + 3, Y + 14, 26, 15, gTheme.Accent);
      Fill(X + 14, Y + 3, 4, 9, C_WHITE);
      Fill(X + 10, Y + 11, 12, 2, C_WHITE);
      Fill(X + 13, Y + 13, 6, 2, C_WHITE);
      Fill(X + 15, Y + 15, 2, 2, C_WHITE);
      break;
    case 10:                                        // restart arrow
      DrawDisc(X + 16, Y + 16, 13, gTheme.Accent);
      DrawDisc(X + 16, Y + 16, 9, gTheme.Chrome0);
      Fill(X + 12, Y + 2, 9, 8, gTheme.Chrome0);
      Fill(X + 12, Y + 3, 3, 7, gTheme.Accent);
      break;
    case 11:                                        // power
      DrawDisc(X + 16, Y + 16, 13, gTheme.Accent);
      DrawDisc(X + 16, Y + 16, 9, gTheme.Chrome0);
      Fill(X + 15, Y + 2, 3, 13, gTheme.Accent);
      break;
    case 12:                                        // exit
      Fill(X + 5, Y + 4, 13, 24, gTheme.Accent);
      Fill(X + 7, Y + 6, 9, 20, 0x08101A);
      Fill(X + 19, Y + 14, 9, 4, C_WHITE);
      Fill(X + 22, Y + 11, 2, 2, C_WHITE);
      break;
    default:                                        // system info
      DrawDisc(X + 16, Y + 16, 13, gTheme.Accent);
      Fill(X + 14, Y + 9, 4, 4, C_WHITE);
      Fill(X + 14, Y + 15, 4, 10, C_WHITE);
      break;
  }
}

STATIC
VOID
DrawDesktopIcons(VOID)
{
  INT32  I;
  RECT   R;
  INT32  Tw;
  INT32  X;

  for (I = 0; I < ICON_COUNT; I++) {
    IconRect(I, &R);
    if (!RectsTouch(&R, &gDirty)) {
      continue;
    }
    ClipTo(R.X0, R.Y0, R.X1, R.Y1);
    DrawIconPic(MenuIconKind(gIconActions[I]), R.X0 + (R.X1 - R.X0 - 32) / 2, R.Y0 + 2);

    Tw = (INT32)StrLen(gIconNames[I]) * gCW;
    if (Tw > R.X1 - R.X0) {
      Tw = R.X1 - R.X0;
    }
    X = R.X0 + (R.X1 - R.X0 - Tw) / 2;

    // A small plate keeps every label readable on any wallpaper.
    Fill(X - 2 * gS, TextY(R.Y0 + 36) - gS, Tw + 4 * gS, 8 * gS + 2 * gS,
         (I == gIconSel) ? gTheme.Accent : 0x0D1524);
    DrawTextEllipsis(X, TextY(R.Y0 + 36), gIconNames[I], (UINTN)(Tw / gCW), C_WHITE);
  }
}

STATIC
VOID
ToggleMax(INT32 Slot)
{
  WIN        *W = &gWins[Slot];
  RECT       C;
  FLAY       Lf;
  NLAY       Ln;

  InvalWin(Slot);
  if (!W->Max) {
    W->Rx = W->X;
    W->Ry = W->Y;
    W->Rw = W->W;
    W->Rh = W->H;
    W->X = 0;
    W->Y = 0;
    W->W = gSW;
    W->H = gSH - gTB;
    W->Max = TRUE;
  } else {
    W->X = W->Rx;
    W->Y = W->Ry;
    W->W = W->Rw;
    W->H = W->Rh;
    W->Max = FALSE;
  }
  InvalWin(Slot);

  WinClient(Slot, &C);
  if (W->Type == W_FILES) {
    FilesLayout(&C, &Lf);
    FilesEnsureVisible((FILESDATA *)W->Data, Lf.Rows);
  } else if (W->Type == W_NOTE) {
    NoteLayout(&C, &Ln);
    NoteVisible((NOTEDATA *)W->Data, Ln.Cols, Ln.Rows);
  }
}

//
// Desktop wallpaper. Three styles: Aurora, Slate and Midnight.
//
STATIC
VOID
DrawWallpaper(VOID)
{
  INT32   Step = 4 * gS;
  INT32   H = gSH - gTB;
  INT32   N = (H + Step - 1) / Step;
  INT32   Den = (N > 1) ? N - 1 : 1;
  INT32   I;
  UINT32  R;
  UINT32  G;
  UINT32  B;
  INT32   X;
  INT32   Y;

  for (I = 0; I < N; I++) {
    R = (((gTheme.Desk0 >> 16) & 0xFF) * (UINT32)(Den - I) + ((gTheme.Desk1 >> 16) & 0xFF) * (UINT32)I) / (UINT32)Den;
    G = (((gTheme.Desk0 >> 8) & 0xFF) * (UINT32)(Den - I) + ((gTheme.Desk1 >> 8) & 0xFF) * (UINT32)I) / (UINT32)Den;
    B = ((gTheme.Desk0 & 0xFF) * (UINT32)(Den - I) + (gTheme.Desk1 & 0xFF) * (UINT32)I) / (UINT32)Den;
    Fill(0, I * Step, gSW, Step, (R << 16) | (G << 8) | B);
  }

  if (gCfg.Wall == 0) {
    // Aurora: a few soft diagonal streaks of accent colour.
    UINT32  Mix = ((((gTheme.Accent >> 16) & 0xFF) + ((gTheme.Desk1 >> 16) & 0xFF) * 11) / 12 << 16) |
                  ((((gTheme.Accent >> 8) & 0xFF) + ((gTheme.Desk1 >> 8) & 0xFF) * 11) / 12 << 8) |
                  (((gTheme.Accent & 0xFF) + (gTheme.Desk1 & 0xFF) * 11) / 12);

    for (I = 0; I < 5; I++) {
      for (Y = 0; Y < H; Y += 3 * gS) {
        X = ((Y / 3) + I * (gSW / 5)) % (gSW + 40 * gS) - 20 * gS;
        Fill(X, Y, 9 * gS, 3 * gS, Mix);
      }
    }
  } else if (gCfg.Wall == 1) {
    // Slate: a quiet grid.
    for (X = 0; X < gSW; X += 32 * gS) {
      Fill(X, 0, gS, H, gTheme.Desk2);
    }
    for (Y = 0; Y < H; Y += 32 * gS) {
      Fill(0, Y, gSW, gS, gTheme.Desk2);
    }
  } else {
    // Midnight: a few fixed stars.
    UINT32  Seed = 12345;

    for (I = 0; I < 90; I++) {
      Seed = Seed * 1103515245 + 12345;
      X = (INT32)((Seed >> 16) % (UINT32)gSW);
      Seed = Seed * 1103515245 + 12345;
      Y = (INT32)((Seed >> 16) % (UINT32)H);
      Fill(X, Y, gS, gS, (I % 7 == 0) ? gTheme.Accent : 0x6C7A96);
    }
  }

  // A subtle accent glow in the lower right corner.
  for (I = 1; I < 6; I++) {
    INT32  W = gSW / 3 - I * 10 * gS;
    if (W > 0) {
      Fill(gSW - W, H - W / 3, W, W / 3, gTheme.Desk2);
    }
  }
}

STATIC
VOID
GuiCompose(VOID)
{
  UINTN  I;
  INT32  Slot;
  INT32  Focus = FocusSlot();

  ClipTo(0, 0, gSW, gSH);
  DrawWallpaper();
  HyLogoMark(gScene, gSW, gSW, gSH, gSW - 34 * gS, gSH - gTB - 34 * gS, 20 * gS, 0x1E6E66, 0x2A3446);
  DrawDesktopIcons();
  ClipTo(0, 0, gSW, gSH);

  for (I = 0; I < gWinCount; I++) {
    Slot = gOrder[I];
    if (gWins[Slot].Used && !gWins[Slot].Minimized) {
      DrawWindow(Slot, (BOOLEAN)(Slot == Focus));
    }
  }

  if (gNotifyOpen) {
    DrawNotifyPanel();
  }

  DrawTaskbar();
  if (gMenuOpen) {
    DrawMenu();
  }

  DrawToast();
}

//
// ---------------------------------------------------------------
// Presenting to the screen (with the mouse cursor on top)
// ---------------------------------------------------------------
//
STATIC
VOID
Blit(INT32 X0, INT32 Y0, INT32 X1, INT32 Y1)
{
  X0 = Imax(X0, 0);
  Y0 = Imax(Y0, 0);
  X1 = Imin(X1, gSW);
  Y1 = Imin(Y1, gSH);

  if (X0 >= X1 || Y0 >= Y1) {
    return;
  }

  gGop->Blt(gGop, (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)gFrame, EfiBltBufferToVideo,
            (UINTN)X0, (UINTN)Y0, (UINTN)X0, (UINTN)Y0,
            (UINTN)(X1 - X0), (UINTN)(Y1 - Y0), (UINTN)gSW * 4);
}

STATIC
VOID
CopySceneToFrame(INT32 X0, INT32 Y0, INT32 X1, INT32 Y1)
{
  INT32  Y;

  X0 = Imax(X0, 0);
  Y0 = Imax(Y0, 0);
  X1 = Imin(X1, gSW);
  Y1 = Imin(Y1, gSH);

  if (X0 >= X1 || Y0 >= Y1) {
    return;
  }

  for (Y = Y0; Y < Y1; Y++) {
    CopyMem(gFrame + (UINTN)Y * (UINTN)gSW + (UINTN)X0,
            gScene + (UINTN)Y * (UINTN)gSW + (UINTN)X0,
            (UINTN)(X1 - X0) * 4);
  }
}

STATIC
VOID
CursorSize(INT32 *W, INT32 *H)
{
  *W = 11 * gS;
  *H = 17 * gS;
}

STATIC
VOID
DrawCursorToFrame(INT32 Mx, INT32 My)
{
  INT32   Row;
  INT32   Col;
  INT32   Sy;
  INT32   Sx;
  INT32   Px;
  INT32   Py;
  CHAR8   Ch;
  UINT32  Color;

  for (Row = 0; Row < 17; Row++) {
    for (Col = 0; Col < 11; Col++) {
      Ch = gArrow[Row][Col];
      if (Ch != 'X' && Ch != '.') {
        continue;
      }
      Color = (Ch == 'X') ? C_BLACK : C_WHITE;
      for (Sy = 0; Sy < gS; Sy++) {
        for (Sx = 0; Sx < gS; Sx++) {
          Px = Mx + Col * gS + Sx;
          Py = My + Row * gS + Sy;
          if (Px >= 0 && Px < gSW && Py >= 0 && Py < gSH) {
            gFrame[(UINTN)Py * (UINTN)gSW + (UINTN)Px] = Color;
          }
        }
      }
    }
  }
}

STATIC
VOID
PresentDirty(VOID)
{
  INT32  Cw;
  INT32  Ch;
  RECT   Cr;

  CopySceneToFrame(gDirty.X0, gDirty.Y0, gDirty.X1, gDirty.Y1);

  CursorSize(&Cw, &Ch);
  SetRect(&Cr, gMx, gMy, Cw, Ch);
  if (RectsTouch(&Cr, &gDirty)) {
    DrawCursorToFrame(gMx, gMy);
  }

  Blit(gDirty.X0, gDirty.Y0, gDirty.X1, gDirty.Y1);
  if (RectsTouch(&Cr, &gDirty)) {
    gCurX = gMx;
    gCurY = gMy;
  }
}

STATIC
VOID
CursorOnlyUpdate(VOID)
{
  INT32  Cw;
  INT32  Ch;

  if (gCurX == gMx && gCurY == gMy) {
    return;
  }

  CursorSize(&Cw, &Ch);

  CopySceneToFrame(gCurX, gCurY, gCurX + Cw, gCurY + Ch);
  DrawCursorToFrame(gMx, gMy);
  Blit(gCurX, gCurY, gCurX + Cw, gCurY + Ch);
  Blit(gMx, gMy, gMx + Cw, gMy + Ch);

  gCurX = gMx;
  gCurY = gMy;
}

STATIC
VOID
GuiRender(VOID)
{
  INT32  Cw;
  INT32  Ch;

  CursorSize(&Cw, &Ch);

  if (gHasDirty) {
    // Erase the old cursor first: its pixels may lie outside the dirty area.
    if (gCurX > -500) {
      CopySceneToFrame(gCurX, gCurY, gCurX + Cw, gCurY + Ch);
      Blit(gCurX, gCurY, gCurX + Cw, gCurY + Ch);
      gCurX = -1000;
      gCurY = -1000;
    }

    GuiCompose();
    PresentDirty();
    gHasDirty = FALSE;

    if (gCurX != gMx || gCurY != gMy) {
      DrawCursorToFrame(gMx, gMy);
      Blit(gMx, gMy, gMx + Cw, gMy + Ch);
      gCurX = gMx;
      gCurY = gMy;
    }
  } else if (gCursorMoved) {
    CursorOnlyUpdate();
  }
  gCursorMoved = FALSE;
}

//
// ---------------------------------------------------------------
// Pointer input
// ---------------------------------------------------------------
//
//
// Firmware often has no mouse driver at all (QEMU/OVMF is one example),
// so HyNIX also talks to the PS/2 mouse hardware directly through the
// keyboard controller (ports 60h/64h). This works in QEMU, VMware and
// on laptops with a PS/2 touchpad.
//
STATIC EFI_CPU_IO2_PROTOCOL  *gCpuIo = NULL;
STATIC UINT8                 gPs2Pkt[4];
STATIC UINTN                 gPs2N = 0;
STATIC UINTN                 gPs2Bytes = 3;      // 3 = standard mouse, 4 = IntelliMouse / touchpad
STATIC UINT8                 gPs2Id = 0;
STATIC INT32                 gPs2AccX = 0;       // half-step remainder, smooths slow touchpad moves
STATIC INT32                 gPs2AccY = 0;

STATIC
UINT8
KbcIn(UINT16 Port)
{
  UINT8  V = 0xFF;

  if (gCpuIo != NULL) {
    gCpuIo->Io.Read(gCpuIo, EfiCpuIoWidthUint8, Port, 1, &V);
  }
  return V;
}

STATIC
VOID
KbcOut(UINT16 Port, UINT8 V)
{
  if (gCpuIo != NULL) {
    gCpuIo->Io.Write(gCpuIo, EfiCpuIoWidthUint8, Port, 1, &V);
  }
}

STATIC
BOOLEAN
KbcWaitIn(VOID)
{
  UINTN  I;

  for (I = 0; I < 2000; I++) {
    if ((KbcIn(0x64) & 0x02) == 0) {
      return TRUE;
    }
    gBS->Stall(10);
  }
  return FALSE;
}

STATIC
BOOLEAN
KbcWaitOut(VOID)
{
  UINTN  I;

  for (I = 0; I < 2000; I++) {
    if ((KbcIn(0x64) & 0x01) != 0) {
      return TRUE;
    }
    gBS->Stall(10);
  }
  return FALSE;
}

STATIC
VOID
KbcFlush(VOID)
{
  UINTN  I;

  for (I = 0; I < 64 && (KbcIn(0x64) & 0x01) != 0; I++) {
    KbcIn(0x60);
  }
}

STATIC
BOOLEAN
MouseCmd(UINT8 Cmd)
{
  if (!KbcWaitIn()) {
    return FALSE;
  }
  KbcOut(0x64, 0xD4);
  if (!KbcWaitIn()) {
    return FALSE;
  }
  KbcOut(0x60, Cmd);
  if (!KbcWaitOut()) {
    return FALSE;
  }
  return (BOOLEAN)(KbcIn(0x60) == 0xFA);
}

STATIC
BOOLEAN
MouseCmdArg(UINT8 Cmd, UINT8 Arg)
{
  if (!MouseCmd(Cmd)) {
    return FALSE;
  }
  if (!KbcWaitIn()) {
    return FALSE;
  }
  KbcOut(0x64, 0xD4);
  if (!KbcWaitIn()) {
    return FALSE;
  }
  KbcOut(0x60, Arg);
  if (!KbcWaitOut()) {
    return FALSE;
  }
  return (BOOLEAN)(KbcIn(0x60) == 0xFA);
}

STATIC
UINT8
MouseReadId(VOID)
{
  if (!MouseCmd(0xF2)) {
    return 0;
  }
  if (!KbcWaitOut()) {
    return 0;
  }
  return KbcIn(0x60);
}

STATIC
VOID
Ps2MouseInit(VOID)
{
  UINT8  Cmd;
  UINTN  I;

  gPs2Ok = FALSE;
  gPs2N = 0;
  gPs2Bytes = 3;
  gPs2Id = 0;

  if (gNoPs2) {
    return;
  }

  if (gCpuIo == NULL &&
      EFI_ERROR(gBS->LocateProtocol(&gEfiCpuIo2ProtocolGuid, NULL, (VOID **)&gCpuIo))) {
    return;
  }
  if (KbcIn(0x64) == 0xFF) {                      // no keyboard controller
    return;
  }

  KbcFlush();

  if (!KbcWaitIn()) {
    return;
  }
  KbcOut(0x64, 0xA8);                             // enable the mouse port

  if (!KbcWaitIn()) {
    return;
  }
  KbcOut(0x64, 0x20);                             // read controller configuration
  if (!KbcWaitOut()) {
    return;
  }
  Cmd = KbcIn(0x60);
  Cmd = (UINT8)((Cmd | 0x02) & ~0x20);            // mouse IRQ on, mouse clock on

  if (!KbcWaitIn()) {
    return;
  }
  KbcOut(0x64, 0x60);
  if (!KbcWaitIn()) {
    return;
  }
  KbcOut(0x60, Cmd);

  KbcFlush();
  MouseCmd(0xFF);                                 // reset the mouse
  for (I = 0; I < 3; I++) {                       // drain ACK, self-test and id
    if (KbcWaitOut()) {
      KbcIn(0x60);
    }
  }
  MouseCmd(0xF6);                                 // set defaults (3-byte packets)

  //
  // Ask for IntelliMouse 4-byte packets.  Many touchpads send 4-byte
  // packets in this mode; reading them as 3-byte packets is what made
  // the cursor jump around.  If the device does not support it, stay
  // with the standard 3-byte packets.
  //
  if (MouseCmdArg(0xF3, 200) && MouseCmdArg(0xF3, 100) && MouseCmdArg(0xF3, 80)) {
    gPs2Id = MouseReadId();
    if (gPs2Id >= 3) {
      gPs2Bytes = 4;
    }
  }
  if (gPs2Bytes == 3) {
    MouseCmd(0xF6);
  }

  // Report at 100 Hz so small movements arrive in small, even steps.
  MouseCmdArg(0xF3, 100);

  gPs2Ok = MouseCmd(0xF4);                        // enable data reporting
  gPs2N = 0;
  gPs2AccX = 0;
  gPs2AccY = 0;
  KbcFlush();
}

//
// Feed one byte into the packet parser.  Byte 0 must have the sync bit
// (bit 3) set and the two overflow bits clear.  Anything else is a
// stray byte and is dropped, so the parser always finds the packet
// boundary again.
//
STATIC
VOID
Ps2Feed(UINT8 B)
{
  INT32  Dx;
  INT32  Dy;

  if (gPs2N == 0 && (B & 0xC8) != 0x08) {
    return;
  }

  gPs2Pkt[gPs2N++] = B;
  if (gPs2N < gPs2Bytes) {
    return;
  }
  gPs2N = 0;

  if ((gPs2Pkt[0] & 0xC0) != 0) {                 // overflow: drop the packet
    return;
  }

  Dx = (INT32)gPs2Pkt[1] - ((gPs2Pkt[0] & 0x10) ? 256 : 0);
  Dy = (INT32)gPs2Pkt[2] - ((gPs2Pkt[0] & 0x20) ? 256 : 0);

  // Clamp one packet so a single bad report cannot throw the cursor.
  if (Dx > 24) {
    Dx = 24;
  } else if (Dx < -24) {
    Dx = -24;
  }
  if (Dy > 24) {
    Dy = 24;
  } else if (Dy < -24) {
    Dy = -24;
  }

  // Half-speed with a remainder: one count moves half a pixel, so slow
  // touchpad strokes give small, even cursor steps instead of jumps.
  gPs2AccX += Dx;
  gPs2AccY += Dy;
  if (gPs2AccX > 48) {
    gPs2AccX = 48;
  } else if (gPs2AccX < -48) {
    gPs2AccX = -48;
  }
  if (gPs2AccY > 48) {
    gPs2AccY = 48;
  } else if (gPs2AccY < -48) {
    gPs2AccY = -48;
  }
  Dx = gPs2AccX / 2;
  Dy = gPs2AccY / 2;
  gPs2AccX -= Dx * 2;
  gPs2AccY -= Dy * 2;

  gMx = Imax(0, Imin(gSW - 1, gMx + Dx));
  gMy = Imax(0, Imin(gSH - 1, gMy - Dy));
  gBtn = (BOOLEAN)((gPs2Pkt[0] & 0x01) != 0);
  gPtrEventsRel++;
}

STATIC
VOID
Ps2Poll(VOID)
{
  UINTN  N;
  UINT8  St;
  UINT8  B;

  if (!gPs2Ok) {
    return;
  }

  for (N = 0; N < 32; N++) {
    St = KbcIn(0x64);
    if ((St & 0x01) == 0) {                       // no data ready
      break;
    }
    if ((St & 0x20) == 0) {                       // keyboard byte: leave it for the firmware
      break;
    }
    B = KbcIn(0x60);
    Ps2Feed(B);
  }
}

STATIC
VOID
ConnectAllControllers(VOID)
{
  EFI_HANDLE  *All = NULL;
  UINTN       N = 0;
  UINTN       I;

  if (!EFI_ERROR(gBS->LocateHandleBuffer(AllHandles, NULL, NULL, &N, &All))) {
    for (I = 0; I < N; I++) {
      gBS->ConnectController(All[I], NULL, NULL, TRUE);
    }
    gBS->FreePool(All);
  }
}

STATIC
VOID
InitPointers(VOID)
{
  EFI_HANDLE  *H = NULL;
  UINTN       N = 0;
  UINTN       I;

  gSpCount = 0;
  gApCount = 0;

  ConnectAllControllers();

  if (!EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiSimplePointerProtocolGuid, NULL, &N, &H))) {
    for (I = 0; I < N && gSpCount < 4; I++) {
      EFI_SIMPLE_POINTER_PROTOCOL  *P = NULL;
      if (!EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiSimplePointerProtocolGuid, (VOID **)&P)) && P != NULL) {
        P->Reset(P, TRUE);
        gSp[gSpCount++] = P;
      }
    }
    gBS->FreePool(H);
  }

  H = NULL;
  N = 0;
  if (!EFI_ERROR(gBS->LocateHandleBuffer(ByProtocol, &gEfiAbsolutePointerProtocolGuid, NULL, &N, &H))) {
    for (I = 0; I < N && gApCount < 4; I++) {
      EFI_ABSOLUTE_POINTER_PROTOCOL  *P = NULL;
      if (!EFI_ERROR(gBS->HandleProtocol(H[I], &gEfiAbsolutePointerProtocolGuid, (VOID **)&P)) && P != NULL) {
        P->Reset(P, TRUE);
        gAp[gApCount++] = P;
      }
    }
    gBS->FreePool(H);
  }

  //
  // Only talk to the PS/2 port when the firmware has no pointer of its
  // own.  Many laptops expose the touchpad through both paths; using
  // both at once made the cursor jump and double its movement.
  //
  if (gSpCount == 0 && gApCount == 0) {
    Ps2MouseInit();
  }
}

STATIC
VOID
PollPointers(VOID)
{
  UINTN                         I;
  EFI_SIMPLE_POINTER_STATE      Ss;
  EFI_ABSOLUTE_POINTER_STATE    As;
  INT32                         Dx;
  INT32                         Dy;
  UINT64                        Range;
  INT32                         OldX = gMx;
  INT32                         OldY = gMy;

  for (I = 0; I < gSpCount; I++) {
    if (EFI_ERROR(gSp[I]->GetState(gSp[I], &Ss))) {
      continue;
    }
    gPtrEventsRel++;
    Dx = (INT32)Ss.RelativeMovementX;
    Dy = (INT32)Ss.RelativeMovementY;
    if (Dx > 32) {
      Dx = 32;
    } else if (Dx < -32) {
      Dx = -32;
    }
    if (Dy > 32) {
      Dy = 32;
    } else if (Dy < -32) {
      Dy = -32;
    }
    gMx = Imax(0, Imin(gSW - 1, gMx + Dx));
    gMy = Imax(0, Imin(gSH - 1, gMy + Dy));
    gBtn = Ss.LeftButton;
  }

  for (I = 0; I < gApCount; I++) {
    if (EFI_ERROR(gAp[I]->GetState(gAp[I], &As))) {
      continue;
    }
    gPtrEventsAbs++;
    Range = gAp[I]->Mode->AbsoluteMaxX - gAp[I]->Mode->AbsoluteMinX;
    if (Range > 0) {
      gMx = (INT32)(((As.CurrentX - gAp[I]->Mode->AbsoluteMinX) * (UINT64)(gSW - 1)) / Range);
    }
    Range = gAp[I]->Mode->AbsoluteMaxY - gAp[I]->Mode->AbsoluteMinY;
    if (Range > 0) {
      gMy = (INT32)(((As.CurrentY - gAp[I]->Mode->AbsoluteMinY) * (UINT64)(gSH - 1)) / Range);
    }
    gMx = Imax(0, Imin(gSW - 1, gMx));
    gMy = Imax(0, Imin(gSH - 1, gMy));
    gBtn = (BOOLEAN)((As.ActiveButtons & 1) != 0);
  }

  Ps2Poll();

  if (gMx != OldX || gMy != OldY) {
    gCursorMoved = TRUE;
  }
}

//
// ---------------------------------------------------------------
// Mouse actions
// ---------------------------------------------------------------
//
STATIC
VOID
MenuAction(INT32 Item)
{
  INT32  Slot;

  switch (Item) {
    case 0:
      OpenTerm();
      break;
    case 1:
      OpenFiles();
      break;
    case 2:
      OpenNote(0, L"\\NOTE.TXT");
      break;
    case 3:
      OpenCalc();
      break;
    case 4:
      Slot = FindWin(W_SYSINFO);
      if (Slot >= 0) {
        BringToFront(Slot);
      } else {
        NewWin(W_SYSINFO, 50 * gCW, 12 * gCH, NULL);
      }
      break;
    case 5:
      OpenSettings();
      break;
    case 6:
      OpenMonitor();
      break;
    case 7:
      OpenBrowser(NULL);
      break;
    case 8:
      OpenNetwork();
      break;
    case 9:
      OpenInstaller();
      break;
    case 10:
      Slot = FindWin(W_ABOUT);
      if (Slot >= 0) {
        BringToFront(Slot);
      } else {
        NewWin(W_ABOUT, 72 * gCW, 24 * gCH, NULL);
      }
      break;
    case 11:
      Notify(L"Restarting HyNIX...");
      gBS->Stall(400 * 1000);
      gRT->ResetSystem(EfiResetWarm, EFI_SUCCESS, 0, NULL);
      break;
    case 12:
      Notify(L"Shutting down...");
      gBS->Stall(400 * 1000);
      gRT->ResetSystem(EfiResetShutdown, EFI_SUCCESS, 0, NULL);
      break;
    case 13:
      gGuiQuit = TRUE;
      gAbortRead = TRUE;
      break;
    default:
      break;
  }
}

STATIC
VOID
HandlePress(VOID)
{
  RECT    M;
  RECT    R;
  RECT    C;
  RECT    B;
  INT32   I;
  INT32   Slot;
  INT32   X;
  INT32   Bw;
  BOOLEAN Dbl;

  Dbl = (BOOLEAN)(gTicks - gLastClickTick < (gTicksPerSec * 6) / 10 &&
                  Imax(gMx - gLastClickX, gLastClickX - gMx) < 6 * gS &&
                  Imax(gMy - gLastClickY, gLastClickY - gMy) < 6 * gS);
  gLastClickTick = gTicks;
  gLastClickX = gMx;
  gLastClickY = gMy;

  // notification panel
  if (gNotifyOpen) {
    RECT  N;

    NotifyPanelRect(&N);
    if (RectHit(&N, gMx, gMy)) {
      return;
    }
    gNotifyOpen = FALSE;
    Inval(N.X0, N.Y0, N.X1 - N.X0, N.Y1 - N.Y0);
    Inval(0, gSH - gTB, gSW, gTB);
  }

  // start menu
  if (gMenuOpen) {
    MenuRect(&M);
    if (RectHit(&M, gMx, gMy)) {
      I = MenuFind(gMy, &M);
      gMenuOpen = FALSE;
      Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
      InvalAll();
      if (I >= 0 && MenuShown(I)) {
        MenuAction(gMenu[I].Action);
      }
      return;
    }
    gMenuOpen = FALSE;
    Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
    InvalAll();
  }

  // taskbar
  if (gMy >= gSH - gTB) {
    if (gMx < 11 * gCW + 12 * gS) {
      gMenuOpen = TRUE;
      gMenuSel = 0;
      gMenuQueryLen = 0;
      gMenuQuery[0] = L'\0';
      MenuRect(&M);
      Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
      Inval(0, gSH - gTB, 14 * gCW, gTB);
      return;
    }

    if (gMx >= gSW - TaskClockW() - 8 * gS) {
      OpenMonitor();
      Inval(0, gSH - gTB, gSW, gTB);
      return;
    }
    if (gMx >= TaskBellX() && gMx < TaskBellX() + 5 * gCW) {
      gNotifyOpen = (BOOLEAN)!gNotifyOpen;
      if (gNotifyOpen) {
        gNotifyUnread = 0;
        NotifyPanelRect(&R);
        Inval(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0);
      }
      Inval(0, gSH - gTB, gSW, gTB);
      return;
    }
    if (gMx >= TaskBellX() - 6 * gCW && gMx < TaskBellX()) {
      OpenNetwork();
      Inval(0, gSH - gTB, gSW, gTB);
      return;
    }

    Bw = TaskBtnWidth();
    X = 11 * gCW + 20 * gS;
    for (I = 0; I < (INT32)gWinCount; I++) {
      Slot = gOrder[I];
      if (gMx >= X && gMx < X + Bw) {
        if (gWins[Slot].Minimized) {
          BringToFront(Slot);
        } else if (Slot == FocusSlot()) {
          gWins[Slot].Minimized = TRUE;
          InvalWin(Slot);
          InvalFocus();
          Inval(0, gSH - gTB, gSW, gTB);
        } else {
          BringToFront(Slot);
        }
        Inval(0, gSH - gTB, gSW, gTB);
        return;
      }
      X += Bw;
    }
    return;
  }

  // windows, top first
  for (I = (INT32)gWinCount - 1; I >= 0; I--) {
    Slot = gOrder[I];
    if (!gWins[Slot].Used || gWins[Slot].Minimized) {
      continue;
    }
    WinRect(Slot, &R);
    if (!RectHit(&R, gMx, gMy)) {
      continue;
    }

    if (Slot != FocusSlot()) {
      BringToFront(Slot);
      Inval(0, gSH - gTB, gSW, gTB);
    }

    TitleBtn(Slot, 0, &B);
    if (RectHit(&B, gMx, gMy)) {
      CloseWin(Slot);
      Inval(0, gSH - gTB, gSW, gTB);
      return;
    }
    if (HasMax(gWins[Slot].Type)) {
      TitleBtn(Slot, 1, &B);
      if (RectHit(&B, gMx, gMy)) {
        ToggleMax(Slot);
        return;
      }
    }
    TitleBtn(Slot, 2, &B);
    if (RectHit(&B, gMx, gMy)) {
      gWins[Slot].Minimized = TRUE;
      InvalWin(Slot);
      InvalFocus();
      Inval(0, gSH - gTB, gSW, gTB);
      return;
    }

    WinClient(Slot, &C);
    if (gMy < C.Y0) {
      if (HasMax(gWins[Slot].Type) && Dbl) {
        ToggleMax(Slot);
        return;
      }
      if (!gWins[Slot].Max) {
        gDrag = Slot;
        gDragDX = gMx - gWins[Slot].X;
        gDragDY = gMy - gWins[Slot].Y;
      }
      return;
    }

    switch (gWins[Slot].Type) {
      case W_FILES:
        FilesClick(Slot, &C, gMx, gMy, Dbl);
        break;
      case W_NOTE:
        NoteClick(Slot, &C, gMx, gMy);
        break;
      case W_CALC:
        CalcClick(Slot, &C, gMx, gMy);
        break;
      case W_SETTINGS:
        SettingsClick(Slot, &C, gMx, gMy);
        break;
      case W_BROWSER:
        BrowserClick(Slot, &C, gMx, gMy);
        break;
      case W_NET:
        NetClick(Slot, &C, gMx, gMy);
        break;
      case W_INSTALL:
        InstallClick(Slot, &C, gMx, gMy);
        break;
      default:
        break;
    }
    return;
  }

  // desktop icons
  {
    INT32  Hit = -1;
    INT32  Old = gIconSel;

    for (I = 0; I < ICON_COUNT; I++) {
      IconRect(I, &R);
      if (RectHit(&R, gMx, gMy)) {
        Hit = I;
        break;
      }
    }

    gIconSel = Hit;
    if (Old >= 0 && Old != Hit) {
      IconRect(Old, &R);
      Inval(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0);
    }
    if (Hit >= 0) {
      IconRect(Hit, &R);
      Inval(R.X0, R.Y0, R.X1 - R.X0, R.Y1 - R.Y0);
      if (Dbl) {
        gIconSel = -1;
        MenuAction(gIconActions[Hit]);
      }
    }
  }
}

STATIC
VOID
HandleDrag(VOID)
{
  INT32  Nx;
  INT32  Ny;

  if (gDrag < 0 || !gWins[gDrag].Used) {
    return;
  }

  Nx = gMx - gDragDX;
  Ny = gMy - gDragDY;
  Ny = Imax(0, Imin(Ny, gSH - gTB - gTH - 2 * gB));
  Nx = Imax(-(gWins[gDrag].W - 4 * gCW), Imin(Nx, gSW - 4 * gCW));

  if (Nx != gWins[gDrag].X || Ny != gWins[gDrag].Y) {
    InvalWin(gDrag);
    gWins[gDrag].X = Nx;
    gWins[gDrag].Y = Ny;
    InvalWin(gDrag);
  }
}

//
// ---------------------------------------------------------------
// Keyboard routing
// ---------------------------------------------------------------
//
STATIC
BOOLEAN
GuiKeyFilter(EFI_INPUT_KEY *Key)
{
  INT32  Slot;
  RECT   C;

  if (Key->ScanCode == SCAN_F10) {
    gGuiQuit = TRUE;
    gAbortRead = TRUE;
    return TRUE;
  }

  if (Key->ScanCode == SCAN_F1) {
    RECT  M;

    gMenuOpen = (BOOLEAN)!gMenuOpen;
    gMenuSel = 0;
    gMenuQueryLen = 0;
    gMenuQuery[0] = L'\0';
    if (gMenuOpen) {
      gNotifyOpen = FALSE;
    }
    MenuRect(&M);
    Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
    Inval(0, gSH - gTB, gSW, gTB);
    InvalAll();
    return TRUE;
  }

  if (gNotifyOpen && Key->ScanCode == SCAN_ESC) {
    RECT  N;

    gNotifyOpen = FALSE;
    NotifyPanelRect(&N);
    Inval(N.X0, N.Y0, N.X1 - N.X0, N.Y1 - N.Y0);
    Inval(0, gSH - gTB, gSW, gTB);
    return TRUE;
  }

  if (Key->ScanCode == SCAN_F3) {                 // next window
    UINTN  K;
    INT32  Focus = FocusSlot();

    for (K = 0; K < gWinCount; K++) {
      if (gWins[gOrder[K]].Used && !gWins[gOrder[K]].Minimized && gOrder[K] != Focus) {
        BringToFront(gOrder[K]);
        Inval(0, gSH - gTB, gSW, gTB);
        break;
      }
    }
    return TRUE;
  }

  if (Key->ScanCode == SCAN_F4) {                 // close the focused window
    Slot = FocusSlot();
    if (Slot >= 0) {
      CloseWin(Slot);
    }
    return TRUE;
  }

  if (Key->ScanCode == SCAN_F2) {
    gKbMouse = (BOOLEAN)!gKbMouse;
    gKbDrag = FALSE;
    gDrag = -1;
    Inval(0, gSH - gTB, gSW, gTB);
    return TRUE;
  }

  if (gMenuOpen && !gKbMouse) {
    RECT  M;
    INT32 I;

    MenuRect(&M);

    if (Key->ScanCode == SCAN_UP) {
      gMenuSel = MenuMove(gMenuSel, -1);
    } else if (Key->ScanCode == SCAN_DOWN) {
      gMenuSel = MenuMove(gMenuSel, 1);
    } else if (Key->ScanCode == SCAN_ESC) {
      gMenuOpen = FALSE;
    } else if (Key->UnicodeChar == CHAR_BACKSPACE) {
      if (gMenuQueryLen > 0) {
        gMenuQueryLen--;
        gMenuQuery[gMenuQueryLen] = L'\0';
      }
    } else if (Key->UnicodeChar >= L' ' && Key->UnicodeChar <= L'~') {
      if (gMenuQueryLen < sizeof(gMenuQuery) / sizeof(gMenuQuery[0]) - 1) {
        gMenuQuery[gMenuQueryLen++] = Key->UnicodeChar;
        gMenuQuery[gMenuQueryLen] = L'\0';
      }
    } else if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {
      gMenuOpen = FALSE;
      if (MenuShown(gMenuSel)) {
        MenuAction(gMenu[gMenuSel].Action);
      }
    }

    // Keep the highlight on a visible entry after filtering.
    if (!MenuShown(gMenuSel)) {
      for (I = 0; I < (INT32)MENU_COUNT; I++) {
        if (MenuShown(I)) {
          gMenuSel = I;
          break;
        }
      }
    }

    Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
    Inval(0, gSH - gTB, gSW, gTB);
    return TRUE;
  }

  if (gKbMouse) {
    INT32  Step = 8 * gS;
    INT32  Ox = gMx;
    INT32  Oy = gMy;

    switch (Key->ScanCode) {
      case SCAN_UP:
        gMy -= Step;
        break;
      case SCAN_DOWN:
        gMy += Step;
        break;
      case SCAN_LEFT:
        gMx -= Step;
        break;
      case SCAN_RIGHT:
        gMx += Step;
        break;
      case SCAN_PAGE_UP:
        gMy -= Step * 4;
        break;
      case SCAN_PAGE_DOWN:
        gMy += Step * 4;
        break;
      case SCAN_HOME:
        gMx -= Step * 4;
        break;
      case SCAN_END:
        gMx += Step * 4;
        break;
      default:
        break;
    }

    gMx = Imax(0, Imin(gSW - 1, gMx));
    gMy = Imax(0, Imin(gSH - 1, gMy));
    if (gMx != Ox || gMy != Oy) {
      gCursorMoved = TRUE;
      if (gKbDrag) {
        HandleDrag();
      }
    }

    if (Key->ScanCode == SCAN_ESC && gMenuOpen) {
      RECT  M;
      gMenuOpen = FALSE;
      MenuRect(&M);
      Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
      Inval(0, gSH - gTB, 10 * gCW, gTB);
      return TRUE;
    }

    if (Key->UnicodeChar == CHAR_CARRIAGE_RETURN) {          // click
      HandlePress();
      if (!gKbDrag) {
        gDrag = -1;
      }
    } else if (Key->UnicodeChar == CHAR_TAB) {               // double-click
      HandlePress();
      HandlePress();
      gDrag = -1;
    } else if (Key->UnicodeChar == L' ') {                   // hold / release (drag)
      if (!gKbDrag) {
        gKbDrag = TRUE;
        HandlePress();
      } else {
        gKbDrag = FALSE;
        gDrag = -1;
      }
    }
    return TRUE;
  }

  Slot = FocusSlot();
  if (Slot < 0) {
    return TRUE;
  }

  if (gWins[Slot].Type == W_TERM) {
    if (Key->ScanCode == SCAN_PAGE_UP || Key->ScanCode == SCAN_PAGE_DOWN) {
      UINTN  Step = (gVcRows > 2) ? gVcRows - 2 : 1;

      if (Key->ScanCode == SCAN_PAGE_UP) {
        gSbOff = (gSbOff + Step > gSbCount) ? gSbCount : gSbOff + Step;
      } else {
        gSbOff = (gSbOff > Step) ? gSbOff - Step : 0;
      }
      InvalClient(Slot);
      return TRUE;
    }
    if (gSbOff != 0) {
      gSbOff = 0;
      InvalClient(Slot);
    }
    return FALSE;                 // the shell takes it
  }

  WinClient(Slot, &C);
  switch (gWins[Slot].Type) {
    case W_FILES:
      FilesKey(Slot, &C, Key);
      break;
    case W_NOTE:
      NoteKey(Slot, &C, Key);
      break;
    case W_CALC:
      CalcKey(Slot, &C, Key);
      break;
    case W_SETTINGS:
      SettingsKey(Slot, Key);
      break;
    case W_BROWSER:
      BrowserKey(Slot, Key);
      break;
    case W_NET:
      NetKey(Slot, Key);
      break;
    case W_INSTALL:
      InstallKey(Slot, Key);
      break;
    default:
      break;
  }
  return TRUE;
}

//
// ---------------------------------------------------------------
// Main pump: called whenever the shell is waiting for a key
// ---------------------------------------------------------------
//
STATIC
VOID
GuiPump(VOID)
{
  EFI_TIME  Tm;
  INT32     Slot;
  BOOLEAN   WasDown = gPrevBtn;

  gTicks++;

  if (gTermDirty) {
    gTermDirty = FALSE;
    Slot = FindWin(W_TERM);
    if (Slot >= 0 && !gWins[Slot].Minimized) {
      InvalClient(Slot);
    }
  }

  PollPointers();

  if (gBtn && !WasDown) {
    HandlePress();
  } else if (gBtn && gDrag >= 0) {
    HandleDrag();
  } else if (!gBtn && !gKbDrag) {
    gDrag = -1;
  }
  gPrevBtn = gBtn;

  if (gMenuOpen && gCursorMoved) {
    RECT   M;
    INT32  Item;

    MenuRect(&M);
    if (RectHit(&M, gMx, gMy)) {
      Item = MenuFind(gMy, &M);
      if (Item >= 0 && !MenuIsSep(Item) && Item != gMenuSel) {
        gMenuSel = Item;
        Inval(M.X0, M.Y0, M.X1 - M.X0, M.Y1 - M.Y0);
      }
    }
  }

  if (gToastOn && gTicks - gToastTick > gTicksPerSec * 3) {
    gToastOn = FALSE;
    Inval(gSW - 40 * gCW, gSH - gTB - 8 * gCH, 40 * gCW, 8 * gCH);
  }

  if (!EFI_ERROR(gRT->GetTime(&Tm, NULL)) && Tm.Second != gLastSec) {
    if (gLastSec != 99 && gTicks - gSecTick > 50) {
      gTicksPerSec = gTicks - gSecTick;           // how many loop passes make one real second
    }
    gSecTick = gTicks;
    gLastSec = Tm.Second;
    Inval(gSW - TaskClockW() - 8 * gS, gSH - gTB, TaskClockW() + 8 * gS, gTB);

    Slot = FindWin(W_SYSINFO);
    if (Slot >= 0 && !gWins[Slot].Minimized) {
      InvalClient(Slot);
    }
    Slot = FindWin(W_MONITOR);
    if (Slot >= 0 && !gWins[Slot].Minimized) {
      InvalClient(Slot);
    }
  }

  GuiRender();
}

//
// ---------------------------------------------------------------
// Start / stop
// ---------------------------------------------------------------
//
STATIC
BOOLEAN
GuiInit(INT32 ForceScale)
{
  EFI_STATUS  Status;
  UINTN       Bytes;

  if (EFI_ERROR(gBS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&gGop)) || gGop == NULL) {
    return FALSE;
  }

  gSW = (INT32)gGop->Mode->Info->HorizontalResolution;
  gSH = (INT32)gGop->Mode->Info->VerticalResolution;
  if (gSW < 640 || gSH < 400) {
    return FALSE;
  }

  gS = (ForceScale == 1 || ForceScale == 2) ? ForceScale : ((gSW >= 1024) ? 2 : 1);
  gCW = 8 * gS;
  gCH = 10 * gS;
  gB = 2 * gS;
  gTH = gCH + 3 * gS;
  gTB = gCH + 13 * gS;

  ApplyTheme();

  Bytes = (UINTN)gSW * (UINTN)gSH * 4;
  Status = gBS->AllocatePool(EfiBootServicesData, Bytes, (VOID **)&gScene);
  if (EFI_ERROR(Status)) {
    return FALSE;
  }
  Status = gBS->AllocatePool(EfiBootServicesData, Bytes, (VOID **)&gFrame);
  if (EFI_ERROR(Status)) {
    gBS->FreePool(gScene);
    gScene = NULL;
    return FALSE;
  }
  SetMem(gScene, Bytes, 0);
  SetMem(gFrame, Bytes, 0);

  ZeroMem(gWins, sizeof(gWins));
  gWinCount = 0;
  gMenuOpen = FALSE;
  gGuiQuit = FALSE;
  gDrag = -1;
  gMx = gSW / 2;
  gMy = gSH / 2;
  gBtn = FALSE;
  gPrevBtn = FALSE;
  gCurX = -1000;
  gCurY = -1000;
  gLastSec = 99;
  gPending[0] = L'\0';
  gTermDirty = FALSE;
  gHasDirty = FALSE;
  gNotifyOpen = FALSE;
  gMenuQueryLen = 0;
  gMenuQuery[0] = L'\0';

  InitPointers();

  //
  // Load the saved look, and greet the user on the very first boot.
  //
  {
    BOOLEAN  HadSettings = SettingsLoad();
    HYNETINFO  Ni;

    ApplyTheme();

    NetQuery(&Ni);
    gNetLink = (BOOLEAN)(Ni.Present && Ni.LinkUp);

    if (!HadSettings) {
      Notify(L"Welcome to HyNIX. Press F1 for the launcher.");
      Notify(L"Settings has the theme, network and install tools.");
    } else {
      Notify(L"HyNIX " HYNIX_VERSION L" is ready.");
    }
  }

  return TRUE;
}

STATIC
VOID
GuiShutdown(VOID)
{
  INT32  I;

  for (I = 0; I < GUI_MAX_WINS; I++) {
    if (gWins[I].Used) {
      BOOLEAN  Saved = gAbortRead;
      CloseWin(I);
      gAbortRead = Saved;
    }
  }
  if (gScene != NULL) {
    gBS->FreePool(gScene);
    gScene = NULL;
  }
  if (gFrame != NULL) {
    gBS->FreePool(gFrame);
    gFrame = NULL;
  }
}

STATIC
VOID
GuiPollKeysIdle(VOID)
{
  EFI_INPUT_KEY  Key;

  if (gBS->CheckEvent(gST->ConIn->WaitForKey) == EFI_SUCCESS) {
    if (!EFI_ERROR(gST->ConIn->ReadKeyStroke(gST->ConIn, &Key))) {
      GuiKeyFilter(&Key);
    }
  }
}

STATIC
VOID
GuiRun(INT32 ForceScale)
{
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *OrigOut = gST->ConOut;
  CHAR16                           Input[INPUT_SIZE];
  UINTN                            Cols;
  UINTN                            Rows;

  if (!GuiInit(ForceScale)) {
    Print(L"GUI: no usable graphics output (need at least 640x400).\r\n");
    return;
  }

  Cols = (UINTN)((gSW * 3 / 4 - 2 * gB) / gCW);
  Rows = (UINTN)((gSH * 3 / 4 - 2 * gB - gTH) / gCH);
  if (Cols > 80) {
    Cols = 80;
  }
  if (Rows > 30) {
    Rows = 30;
  }

  VconInit(Cols, Rows);
  OrigOut->EnableCursor(OrigOut, FALSE);
  gST->ConOut = &gVcProto;

  gIdleHook = GuiPump;
  gKeyFilter = GuiKeyFilter;
  gAbortRead = FALSE;

  OpenTerm();
  PrintBanner();
  Print(L"Desktop: F1 launcher  F2 key-mouse  F3 next  F4 close  F10 shell\r\n");

  if (gBootUrl[0] != L'\0') {
    CHAR16  Url[MAX_PATH];

    StrCpyS(Url, MAX_PATH, gBootUrl);
    gBootUrl[0] = L'\0';
    OpenBrowser(Url);
  }

  InvalAll();

  while (!gGuiQuit) {
    if (gPending[0] != L'\0') {
      StrCpyS(Input, INPUT_SIZE, gPending);
      gPending[0] = L'\0';
      gAbortRead = FALSE;
      Print(L"\r\n%s\r\n", Input);
      RunCommand(Input);
      gExit = FALSE;
      continue;
    }

    if (FindWin(W_TERM) >= 0) {
      gAbortRead = FALSE;
      PrintPrompt();
      ReadCommandLine(Input, INPUT_SIZE);

      if (gAbortRead) {
        gAbortRead = FALSE;
        continue;
      }

      AddHistory(Input);
      RunCommand(Input);

      if (gExit) {
        gExit = FALSE;
        CloseWin(FindWin(W_TERM));
        gAbortRead = FALSE;
      }
    } else {
      GuiPump();
      GuiPollKeysIdle();
      gBS->Stall(1000);
    }
  }

  gIdleHook = NULL;
  gKeyFilter = NULL;
  gAbortRead = FALSE;
  gST->ConOut = OrigOut;
  GuiShutdown();

  OrigOut->EnableCursor(OrigOut, TRUE);
  OrigOut->SetAttribute(OrigOut, gAttr);
  OrigOut->ClearScreen(OrigOut);
}

STATIC
VOID
CmdBrowse(
  CHAR16  *Args
  )
{
  CHAR16  Url[MAX_PATH];
  CHAR16  *C = Args;

  if (!NextToken(&C, Url, MAX_PATH)) {
    Print(L"Usage: BROWSE <http://address>\r\n");
    Print(L"Example: BROWSE http://example.com/\r\n");
    return;
  }

  if (gIdleHook == NULL) {
    StrCpyS(gBootUrl, MAX_PATH, Url);
    Print(L"Opening the desktop and loading %s...\r\n", Url);
    GuiRun(0);
    return;
  }

  OpenBrowser(Url);
}

STATIC
VOID
CmdNet(
  CHAR16  *Args
  )
{
  HYNETINFO  N;
  CHAR16     Ip[24];

  UNREFERENCED_PARAMETER(Args);

  ConnectAllControllers();
  gNetTryDhcp = TRUE;
  NetQuery(&N);
  gNetTryDhcp = FALSE;

  Print(L"\r\nNetwork\r\n-------\r\n");
  if (!N.Present) {
    Print(L"  No UEFI network adapter found.\r\n");
    Print(L"  USB net  : %u driver(s) ready\r\n", (UINT32)gUsbNetLoaded);
    Print(L"  Drivers  : %u of 4 found in %s\r\n", (UINT32)gUsbNetLoaded, gUsbDrvDir);
    Print(L"  Type USBINFO to list the USB devices the firmware sees.\r\n");
    Print(L"  A Wi-Fi card needs a UEFI driver from the laptop maker.\r\n");
    Print(L"  Connect a wired adapter, a USB Ethernet adapter, or a phone\r\n");
    Print(L"  with USB tethering turned on.\r\n\r\n");
    return;
  }

  NetMacText(N.Mac, Ip, sizeof(Ip));
  Print(L"  Adapters : %u\r\n", (UINT32)N.Count);
  Print(L"  USB net  : %u driver(s) ready\r\n", (UINT32)gUsbNetLoaded);
  Print(L"  MAC      : %s\r\n", Ip);
  Print(L"  Link     : %s\r\n", N.LinkUp ? L"up" : L"down");

  if (N.HasIp) {
    NetIpText(&N.Ip, Ip, sizeof(Ip));
    Print(L"  IPv4     : %s\r\n", Ip);
  } else {
    Print(L"  IPv4     : not configured by the firmware\r\n");
  }

  Print(L"  Mode     : %s\r\n", (N.Policy == Ip4Config2PolicyDhcp) ? L"DHCP" : L"Static");

  if (N.DnsCount > 0) {
    NetIpText(&N.Dns[0], Ip, sizeof(Ip));
    Print(L"  DNS      : %s\r\n", Ip);
  } else {
    Print(L"  DNS      : not set by the firmware (BROWSE uses 8.8.8.8)\r\n");
  }

  Print(L"\r\n  The desktop Network app shows the same data.\r\n");
  Print(L"  BROWSE <url> opens the browser.\r\n\r\n");
}

STATIC
VOID
CmdUsbInfo(
  CHAR16  *Args
  )
{
  UNREFERENCED_PARAMETER(Args);

  ConnectAllControllers();
  NetUsbInfo();
  Print(L"  Type NET to see the network state.\r\n\r\n");
}

STATIC
VOID
CmdSettings(
  CHAR16  *Args
  )
{
  UNREFERENCED_PARAMETER(Args);

  if (gIdleHook == NULL) {
    Print(L"Start the desktop first: type GUI, then F1 > Settings.\r\n");
    return;
  }
  OpenSettings();
}

STATIC
VOID
CmdMonitor(
  CHAR16  *Args
  )
{
  UNREFERENCED_PARAMETER(Args);

  if (gIdleHook == NULL) {
    Print(L"Start the desktop first: type GUI, then F1 > System Monitor.\r\n");
    return;
  }
  OpenMonitor();
}

STATIC
VOID
CmdOpen(
  CHAR16  *Args
  )
{
  CHAR16  App[24];
  CHAR16  Url[MAX_PATH];
  CHAR16  *C = Args;

  if (!NextToken(&C, App, 24)) {
    Print(L"Usage: OPEN <app> [url]\r\n");
    Print(L"Apps: terminal files notepad calculator settings monitor browser network install about\r\n");
    return;
  }

  if (gIdleHook == NULL) {
    Print(L"Start the desktop first: type GUI.\r\n");
    return;
  }

  if (SameText(App, L"terminal") || SameText(App, L"term")) {
    MenuAction(0);
  } else if (SameText(App, L"files")) {
    MenuAction(1);
  } else if (SameText(App, L"notepad") || SameText(App, L"note")) {
    MenuAction(2);
  } else if (SameText(App, L"calculator") || SameText(App, L"calc")) {
    MenuAction(3);
  } else if (SameText(App, L"settings")) {
    MenuAction(5);
  } else if (SameText(App, L"monitor")) {
    MenuAction(6);
  } else if (SameText(App, L"browser")) {
    if (NextToken(&C, Url, MAX_PATH)) {
      OpenBrowser(Url);
    } else {
      OpenBrowser(NULL);
    }
  } else if (SameText(App, L"network") || SameText(App, L"net")) {
    MenuAction(8);
  } else if (SameText(App, L"install") || SameText(App, L"installer")) {
    MenuAction(9);
  } else if (SameText(App, L"about")) {
    MenuAction(10);
  } else {
    Print(L"Unknown app: %s\r\n", App);
    return;
  }

  InvalAll();
}

STATIC
VOID
CmdClose(
  CHAR16  *Args
  )
{
  CHAR16  App[24];
  CHAR16  *C = Args;
  INT32   Slot;
  INT32   I;
  WTYPE   Type;

  if (gIdleHook == NULL) {
    Print(L"Start the desktop first: type GUI.\r\n");
    return;
  }

  if (!NextToken(&C, App, 24)) {
    Slot = FocusSlot();
    if (Slot < 0) {
      Print(L"No window is open.\r\n");
      return;
    }
    CloseWin(Slot);
    return;
  }

  if (SameText(App, L"all")) {
    for (I = GUI_MAX_WINS - 1; I >= 0; I--) {
      if (gWins[I].Used) {
        CloseWin(I);
      }
    }
    return;
  }

  if (SameText(App, L"terminal") || SameText(App, L"term")) {
    Type = W_TERM;
  } else if (SameText(App, L"files")) {
    Type = W_FILES;
  } else if (SameText(App, L"notepad") || SameText(App, L"note")) {
    Type = W_NOTE;
  } else if (SameText(App, L"calculator") || SameText(App, L"calc")) {
    Type = W_CALC;
  } else if (SameText(App, L"settings")) {
    Type = W_SETTINGS;
  } else if (SameText(App, L"monitor")) {
    Type = W_MONITOR;
  } else if (SameText(App, L"browser")) {
    Type = W_BROWSER;
  } else if (SameText(App, L"network") || SameText(App, L"net")) {
    Type = W_NET;
  } else if (SameText(App, L"install") || SameText(App, L"installer")) {
    Type = W_INSTALL;
  } else if (SameText(App, L"about")) {
    Type = W_ABOUT;
  } else {
    Print(L"Unknown app: %s\r\n", App);
    return;
  }

  Slot = FindWin(Type);
  if (Slot < 0) {
    Print(L"That window is not open.\r\n");
    return;
  }
  CloseWin(Slot);
}

STATIC
VOID
CmdWindows(
  CHAR16  *Args
  )
{
  INT32   I;
  INT32   Slot;
  INT32   Focus = FocusSlot();
  CHAR16  Tmp[MAX_PATH + 24];
  UINTN   Shown = 0;

  UNREFERENCED_PARAMETER(Args);

  if (gIdleHook == NULL) {
    Print(L"Start the desktop first: type GUI.\r\n");
    return;
  }

  Print(L"\r\nOpen windows\r\n------------\r\n");
  for (I = 0; I < (INT32)gWinCount; I++) {
    Slot = gOrder[I];
    if (!gWins[Slot].Used) {
      continue;
    }
    Print(L"  %u  %-20s %s%s\r\n",
          (UINT32)(Slot + 1),
          WinTitle(Slot, Tmp, sizeof(Tmp)),
          (Slot == Focus) ? L"*" : L" ",
          gWins[Slot].Minimized ? L" (minimized)" : L"");
    Shown++;
  }
  if (Shown == 0) {
    Print(L"  (none)\r\n");
  }
  Print(L"\r\n  * = focused window.  OPEN <app> opens, CLOSE <app> closes.\r\n\r\n");
}

STATIC
VOID
CmdGui(CHAR16 *Args)
{
  CHAR16  Arg[16];
  CHAR16  *C = Args;
  INT32   Scale = 0;

  gNoPs2 = FALSE;

  while (NextToken(&C, Arg, 16)) {
    if (StrCmp(Arg, L"1") == 0) {
      Scale = 1;
    } else if (StrCmp(Arg, L"2") == 0) {
      Scale = 2;
    } else if (SameText(Arg, L"NOPS2")) {
      gNoPs2 = TRUE;
    } else {
      Print(L"Usage: GUI [1|2] [nops2]\r\n");
      Print(L"  1 / 2   small / large text\r\n");
      Print(L"  nops2   do not probe the PS/2 mouse (use F2 key-mouse instead)\r\n");
      return;
    }
  }

  GuiRun(Scale);
}
