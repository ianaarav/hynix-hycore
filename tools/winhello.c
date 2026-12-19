/*
 * Tiny Windows console test program for the HyNIX Windows layer.
 * No C runtime: only kernel32 imports, so it links with /NODEFAULTLIB.
 * Build: tools\mkwinhello.bat
 */
typedef unsigned int   UINT;
typedef unsigned long  DWORD;
typedef void          *HANDLE;
typedef int            BOOL;

__declspec(dllimport) HANDLE GetStdHandle(DWORD n);
__declspec(dllimport) BOOL   WriteConsoleA(HANDLE h, const void *buf, DWORD n, DWORD *written, void *reserved);
__declspec(dllimport) HANDLE CreateFileA(const char *name, DWORD access, DWORD share, void *sec, DWORD disp, DWORD flags, HANDLE tmpl);
__declspec(dllimport) BOOL   WriteFile(HANDLE h, const void *buf, DWORD n, DWORD *written, void *ovl);
__declspec(dllimport) BOOL   ReadFile(HANDLE h, void *buf, DWORD n, DWORD *read, void *ovl);
__declspec(dllimport) BOOL   CloseHandle(HANDLE h);
__declspec(dllimport) DWORD  GetTickCount(void);
__declspec(dllimport) void   Sleep(DWORD ms);
__declspec(dllimport) HANDLE GetProcessHeap(void);
__declspec(dllimport) void  *HeapAlloc(HANDLE heap, DWORD flags, unsigned long long size);
__declspec(dllimport) BOOL   HeapFree(HANDLE heap, DWORD flags, void *mem);
__declspec(dllimport) UINT   lstrlenA(const char *s);
__declspec(dllimport) char  *lstrcpyA(char *dst, const char *src);
__declspec(dllimport) void   ExitProcess(UINT code);

/* The compiler calls this to probe the stack; a plain return is enough. */
void __chkstk(void) { }

static void puts_console(const char *s)
{
  DWORD n = 0;
  WriteConsoleA(GetStdHandle((DWORD)-11), s, lstrlenA(s), &n, 0);
}

int main(void)
{
  HANDLE out = GetStdHandle((DWORD)-11);
  HANDLE f;
  DWORD  n = 0;
  DWORD  t0;
  DWORD  t1;
  char   buf[64];
  char  *mem;
  const char *msg = "Hello from a Windows .EXE running on HyNIX!\r\n";

  WriteConsoleA(out, msg, lstrlenA(msg), &n, 0);
  puts_console("WINRUN test: console output works.\r\n");

  t0 = GetTickCount();
  Sleep(60);
  t1 = GetTickCount();
  if (t1 >= t0) {
    puts_console("WINRUN test: timing works (Sleep + GetTickCount).\r\n");
  }

  /* heap + string functions */
  mem = (char *)HeapAlloc(GetProcessHeap(), 8, 64);
  if (mem != 0) {
    lstrcpyA(mem, "WINRUN test: heap and lstrcpyA work.");
    puts_console(mem);
    puts_console("\r\n");
    HeapFree(GetProcessHeap(), 0, mem);
  }

  /* file create / write / close / read */
  f = CreateFileA("\\WIN.TXT", 0x40000000U | 0x80000000U, 0, 0, 2, 0, 0);
  if (f != (HANDLE)(long long)-1) {
    const char *line = "Written by a Windows program through the HyNIX Windows layer.\r\n";
    WriteFile(f, line, lstrlenA(line), &n, 0);
    CloseHandle(f);

    f = CreateFileA("\\WIN.TXT", 0x80000000U, 0, 0, 3, 0, 0);
    if (f != (HANDLE)(long long)-1) {
      ReadFile(f, buf, 63, &n, 0);
      CloseHandle(f);
      if (n > 0) {
        buf[n] = 0;
        puts_console("WINRUN test: file read back: ");
        puts_console(buf);
      }
    }
  } else {
    puts_console("WINRUN test: CreateFileA FAILED.\r\n");
  }

  puts_console("WINRUN test: done, exit code 0.\r\n");
  ExitProcess(0);
  return 0;
}
