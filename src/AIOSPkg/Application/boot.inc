//
// =====================================================================
//  HyNIX boot splash.
//
//  A pitch black screen with the HyNIX logo in the middle, a loading
//  box around the logo, and a thin progress line below the box.  The
//  status text sits much lower on the screen ("Loading shell", ...).
//  The line is tied to the real boot steps (drives, USB network
//  drivers, shell) and then the screen fades out quickly into the
//  system.  Any key skips it.
//
//  If there is no graphics output, every call here does nothing and the
//  normal text boot screen is shown.
// =====================================================================
//

STATIC UINT32   *gBootPix = NULL;
STATIC INT32    gBootW = 0;
STATIC INT32    gBootH = 0;
STATIC INT32    gBootPct = 0;
STATIC INT32    gBootBarX = 0;
STATIC INT32    gBootBarY = 0;
STATIC INT32    gBootBarW = 0;
STATIC INT32    gBootLabelY = 0;
STATIC BOOLEAN  gBootActive = FALSE;
STATIC BOOLEAN  gBootSkipped = FALSE;

#define BOOT_ACCENT  0x2FD3C0
#define BOOT_INK     0xEAEFF7
#define BOOT_DIM     0x6F86A8
#define BOOT_LABEL   0x8A93A6
#define BOOT_TRACK   0x1E2430
#define BOOT_BORDER  0x1B2536
#define BOOT_FACE    0x04070B

STATIC
VOID
BootFill(
  INT32   X,
  INT32   Y,
  INT32   W,
  INT32   H,
  UINT32  Color
  )
{
  INT32  I;
  INT32  J;

  if (X < 0) {
    W += X;
    X = 0;
  }
  if (Y < 0) {
    H += Y;
    Y = 0;
  }
  if (X + W > gBootW) {
    W = gBootW - X;
  }
  if (Y + H > gBootH) {
    H = gBootH - Y;
  }
  if (W <= 0 || H <= 0) {
    return;
  }

  for (J = Y; J < Y + H; J++) {
    for (I = X; I < X + W; I++) {
      gBootPix[(UINTN)J * (UINTN)gBootW + (UINTN)I] = Color;
    }
  }
}

STATIC
VOID
BootBlit(
  INT32  X0,
  INT32  Y0,
  INT32  X1,
  INT32  Y1
  )
{
  if (X0 < 0) {
    X0 = 0;
  }
  if (Y0 < 0) {
    Y0 = 0;
  }
  if (X1 > gBootW) {
    X1 = gBootW;
  }
  if (Y1 > gBootH) {
    Y1 = gBootH;
  }
  if (X0 >= X1 || Y0 >= Y1) {
    return;
  }

  gGop->Blt(
          gGop,
          (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)gBootPix,
          EfiBltBufferToVideo,
          (UINTN)X0,
          (UINTN)Y0,
          (UINTN)X0,
          (UINTN)Y0,
          (UINTN)(X1 - X0),
          (UINTN)(Y1 - Y0),
          (UINTN)gBootW * 4
          );
}

//
// Draw text with HyType (subpixel rendering) into the splash buffer.
//
STATIC
VOID
BootTextCenter(
  INT32         CenterX,
  INT32         Y,
  CONST CHAR16  *S,
  INT32         FontScale,
  INT32         Zoom,
  UINT32        Color
  )
{
  INT32  CellW = 8 * FontScale * Zoom;
  INT32  X = CenterX - (INT32)StrLen(S) * CellW / 2;

  while (*S != L'\0') {
    HyTypeGlyph(gBootPix, gBootW, 0, 0, gBootW, gBootH, X, Y, *S, Color, FontScale, Zoom);
    X += CellW;
    S++;
  }
}

//
// Loading box around the logo: a dark face, a thin border and short
// accent marks at the four corners.
//
STATIC
VOID
BootDrawBox(
  INT32  X,
  INT32  Y,
  INT32  W,
  INT32  H
  )
{
  INT32  C;
  INT32  L = 18;
  INT32  T = 2;

  BootFill(X, Y, W, H, BOOT_FACE);
  BootFill(X, Y, W, T, BOOT_BORDER);
  BootFill(X, Y + H - T, W, T, BOOT_BORDER);
  BootFill(X, Y, T, H, BOOT_BORDER);
  BootFill(X + W - T, Y, T, H, BOOT_BORDER);

  for (C = 0; C < L; C++) {
    BootFill(X + C, Y, 1, T, BOOT_ACCENT);
    BootFill(X, Y + C, T, 1, BOOT_ACCENT);
    BootFill(X + W - 1 - C, Y, 1, T, BOOT_ACCENT);
    BootFill(X + W - T, Y + C, T, 1, BOOT_ACCENT);
    BootFill(X + C, Y + H - T, 1, T, BOOT_ACCENT);
    BootFill(X, Y + H - 1 - C, T, 1, BOOT_ACCENT);
    BootFill(X + W - 1 - C, Y + H - T, 1, T, BOOT_ACCENT);
    BootFill(X + W - T, Y + H - 1 - C, T, 1, BOOT_ACCENT);
  }
}

STATIC
BOOLEAN
BootKeyPressed(VOID)
{
  EFI_INPUT_KEY  Key;

  if (gBS->CheckEvent(gST->ConIn->WaitForKey) == EFI_SUCCESS) {
    if (!EFI_ERROR(gST->ConIn->ReadKeyStroke(gST->ConIn, &Key))) {
      return TRUE;
    }
  }
  return FALSE;
}

STATIC
VOID
BootDrawProgress(
  INT32         Pct,
  CONST CHAR16  *Label
  )
{
  INT32  FillW;
  INT32  LabelW = 440;

  if (Pct < 0) {
    Pct = 0;
  }
  if (Pct > 100) {
    Pct = 100;
  }

  FillW = gBootBarW * Pct / 100;

  BootFill(gBootBarX, gBootBarY, gBootBarW, 2, BOOT_TRACK);
  if (FillW > 0) {
    BootFill(gBootBarX, gBootBarY, FillW, 2, BOOT_ACCENT);
  }

  // Clear the old status text and draw the new one, far below the box.
  BootFill(gBootW / 2 - LabelW / 2, gBootLabelY - 4, LabelW, 20, 0x000000);
  if (Label != NULL) {
    BootTextCenter(gBootW / 2, gBootLabelY, Label, 1, 1, BOOT_LABEL);
  }

  BootBlit(gBootBarX - 4, gBootBarY - 4, gBootBarX + gBootBarW + 4, gBootBarY + 8);
  BootBlit(gBootW / 2 - LabelW / 2, gBootLabelY - 4, gBootW / 2 + LabelW / 2, gBootLabelY + 16);
}

//
// Show the pitch black splash screen: logo in a loading box in the
// middle, an empty progress line under the box, status text far below.
//
STATIC
VOID
BootSplashBegin(
  VOID
  )
{
  EFI_STATUS  Status;
  UINTN       Bytes;
  INT32       Cx;
  INT32       Cy;
  INT32       R;
  INT32       WordY;
  INT32       SubY;
  INT32       VerY;
  INT32       BoxW;
  INT32       BoxH;
  INT32       BoxX;
  INT32       BoxY;

  gBootActive = FALSE;
  gBootSkipped = FALSE;
  gBootPct = 0;

  if (gGop == NULL) {
    if (EFI_ERROR(gBS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&gGop)) || gGop == NULL) {
      return;
    }
  }

  gBootW = (INT32)gGop->Mode->Info->HorizontalResolution;
  gBootH = (INT32)gGop->Mode->Info->VerticalResolution;
  if (gBootW < 640 || gBootH < 480) {
    return;
  }

  Bytes = (UINTN)gBootW * (UINTN)gBootH * 4;
  Status = gBS->AllocatePool(EfiBootServicesData, Bytes, (VOID **)&gBootPix);
  if (EFI_ERROR(Status)) {
    gBootPix = NULL;
    return;
  }
  SetMem(gBootPix, Bytes, 0);

  Cx = gBootW / 2;
  Cy = gBootH * 38 / 100;
  R = (gBootH >= 900) ? 72 : 56;
  WordY = Cy + R + 22;
  SubY = WordY + 40 + 10;
  VerY = SubY + 22;

  // Loading box around the logo and wordmark.
  BoxW = (gBootW > 900) ? 520 : 400;
  BoxX = Cx - BoxW / 2;
  BoxY = Cy - R - 30;
  BoxH = (VerY + 10 + 24) - BoxY;
  BootDrawBox(BoxX, BoxY, BoxW, BoxH);

  HyLogoMark(gBootPix, gBootW, gBootW, gBootH, Cx, Cy, R, BOOT_ACCENT, BOOT_INK);
  BootTextCenter(Cx, WordY, L"HyNIX", 2, 2, BOOT_INK);
  BootTextCenter(Cx, SubY, L"HYPERTRACT OPERATING SYSTEM", 1, 2, BOOT_DIM);
  BootTextCenter(Cx, VerY, L"HyNIX " HYNIX_VERSION L"   HyCORE " HYCORE_VERSION, 1, 1, BOOT_DIM);

  gBootBarW = (gBootW > 900) ? 360 : 260;
  gBootBarX = (gBootW - gBootBarW) / 2;
  gBootBarY = BoxY + BoxH + 34;
  gBootLabelY = Imax(gBootBarY + 44, gBootH - 74);
  if (gBootLabelY > gBootH - 26) {
    gBootLabelY = gBootH - 26;
  }

  BootDrawProgress(0, L"Loading shell");
  BootBlit(0, 0, gBootW, gBootH);

  gBootActive = TRUE;
}

//
// Move the progress line to a real boot step.  The fill animates in a
// few small steps so it looks smooth even when a step finishes fast.
//
STATIC
VOID
BootSplashStep(
  INT32         Percent,
  CONST CHAR16  *Label
  )
{
  INT32  Target;
  INT32  Next;

  if (!gBootActive || gBootSkipped) {
    return;
  }

  if (Percent > 100) {
    Percent = 100;
  }
  if (Percent < gBootPct) {
    Percent = gBootPct;
  }
  Target = Percent;

  while (gBootPct < Target) {
    Next = gBootPct + (Target - gBootPct + 5) / 6;
    if (Next > Target) {
      Next = Target;
    }
    gBootPct = Next;
    BootDrawProgress(gBootPct, Label);
    if (BootKeyPressed()) {
      gBootSkipped = TRUE;
      return;
    }
    gBS->Stall(14 * 1000);
  }
}

//
// Fill to 100%, hold for a moment, then fade quickly to black.
//
STATIC
VOID
BootSplashFinish(
  VOID
  )
{
  INT32   F;
  INT32   I;
  INT32   J;
  UINT32  P;
  UINT32  R;
  UINT32  G;
  UINT32  B;

  if (!gBootActive) {
    return;
  }

  if (!gBootSkipped) {
    BootSplashStep(100, L"Ready");
    if (!gBootSkipped) {
      gBS->Stall(120 * 1000);
    }
  }

  if (!gBootSkipped) {
    for (F = 224; F >= 0; F -= 32) {
      for (J = 0; J < gBootH; J++) {
        for (I = 0; I < gBootW; I++) {
          P = gBootPix[(UINTN)J * (UINTN)gBootW + (UINTN)I];
          R = (((P >> 16) & 0xFF) * (UINT32)F) >> 8;
          G = (((P >> 8) & 0xFF) * (UINT32)F) >> 8;
          B = ((P & 0xFF) * (UINT32)F) >> 8;
          gBootPix[(UINTN)J * (UINTN)gBootW + (UINTN)I] = (R << 16) | (G << 8) | B;
        }
      }
      BootBlit(0, 0, gBootW, gBootH);
      gBS->Stall(14 * 1000);
    }
  }

  gBS->FreePool(gBootPix);
  gBootPix = NULL;
  gBootActive = FALSE;
}
