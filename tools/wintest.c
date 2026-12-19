#include <stdarg.h>
/*
 * Windows layer test program (stage 1b):
 *   kernel32: threads, TLS, version, wide char
 *   msvcrt:   printf, sprintf, malloc, string functions
 *   user32:   MessageBoxA and a small window + message loop
 * No CRT startup: the link uses /NODEFAULTLIB and imports are explicit.
 * Build: tools\mkwintest.bat
 */
typedef unsigned int   UINT;
typedef unsigned long  DWORD;
typedef unsigned long long U64;
typedef void          *HANDLE;
typedef int            BOOL;

__declspec(dllimport) UINT   GetVersion(void);
__declspec(dllimport) DWORD  GetCurrentProcessId(void);
__declspec(dllimport) DWORD  TlsAlloc(void);
__declspec(dllimport) BOOL   TlsSetValue(DWORD index, void *value);
__declspec(dllimport) void  *TlsGetValue(DWORD index);
__declspec(dllimport) HANDLE CreateThread(void *sec, unsigned long long stack, void *start, void *param, DWORD flags, DWORD *tid);
__declspec(dllimport) DWORD  WaitForSingleObject(HANDLE h, DWORD ms);
__declspec(dllimport) BOOL   GetExitCodeThread(HANDLE h, DWORD *code);
__declspec(dllimport) void   ExitProcess(UINT code);

__declspec(dllimport) int __stdio_common_vfprintf(unsigned long long options, void *stream, const char *fmt, void *locale, va_list ap);
__declspec(dllimport) int __stdio_common_vsprintf(unsigned long long options, char *buf, unsigned long long count, const char *fmt, void *locale, va_list ap);

static int tprintf(const char *fmt, ...)
{
  va_list ap;
  int r;
  va_start(ap, fmt);
  r = __stdio_common_vfprintf(0, (void *)1, fmt, 0, ap);
  va_end(ap);
  return r;
}

static int tsprintf(char *dst, const char *fmt, ...)
{
  va_list ap;
  int r;
  va_start(ap, fmt);
  r = __stdio_common_vsprintf(0, dst, 127, fmt, 0, ap);
  va_end(ap);
  return r;
}
__declspec(dllimport) void  *malloc(unsigned long long n);
static void *tmemcpy(void *dst, const void *src, unsigned long long n)
{
  unsigned char *d = (unsigned char *)dst;
  const unsigned char *s = (const unsigned char *)src;
  unsigned long long i;
  for (i = 0; i < n; i++) d[i] = s[i];
  return dst;
}

static void *tmemset(void *dst, int ch, unsigned long long n)
{
  unsigned char *d = (unsigned char *)dst;
  unsigned long long i;
  for (i = 0; i < n; i++) d[i] = (unsigned char)ch;
  return dst;
}

__declspec(dllimport) int    MessageBoxA(void *hwnd, const char *text, const char *caption, UINT type);
__declspec(dllimport) unsigned short RegisterClassA(void *wc);
__declspec(dllimport) void  *CreateWindowExA(DWORD ex, const char *cls, const char *title, DWORD style,
                                             int x, int y, int w, int h, void *parent, void *menu, void *inst, void *param);
__declspec(dllimport) BOOL   ShowWindow(void *hwnd, int cmd);
__declspec(dllimport) BOOL   UpdateWindow(void *hwnd);
__declspec(dllimport) BOOL   GetMessageA(void *msg, void *hwnd, UINT min, UINT max);
__declspec(dllimport) BOOL   TranslateMessage(const void *msg);
__declspec(dllimport) long long DispatchMessageA(const void *msg);
__declspec(dllimport) long long DefWindowProcA(void *hwnd, UINT msg, U64 wp, U64 lp);
__declspec(dllimport) void   PostQuitMessage(int code);

void __chkstk(void) { }

struct WNDCLASSA {
  UINT   style;
  UINT   pad;
  void  *lpfnWndProc;
  int    cbClsExtra;
  int    cbWndExtra;
  void  *hInstance;
  void  *hIcon;
  void  *hCursor;
  void  *hbrBackground;
  const char *lpszMenuName;
  const char *lpszClassName;
};

static DWORD WINAPI_thread(void *param)
{
  tprintf("WINTEST: thread function runs, param=%d\r\n", (int)(long long)param);
  return 77;
}

static long long __cdecl wnd_proc(void *hwnd, UINT msg, U64 wp, U64 lp)
{
  if (msg == 15) {                 /* WM_PAINT */
    tprintf("WINTEST: WM_PAINT received for window %p\r\n", hwnd);
    return 0;
  }
  if (msg == 2) {                  /* WM_DESTROY */
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(hwnd, msg, wp, lp);
}

static volatile int g_thread_marker = 0;

int main(void)
{
  DWORD   tid = 0;
  DWORD   code = 0;
  HANDLE  th;
  DWORD   tls;
  char    buf[128];
  char   *heap;
  struct WNDCLASSA wc;
  void   *hwnd;
  unsigned char msg[48];
  int     tls_val = 1234;

  tprintf("WINTEST: printf works (version 0x%x, pid %u)\r\n", GetVersion(), GetCurrentProcessId());

  tsprintf(buf, "WINTEST: sprintf %s %d 0x%x", "works", 42, 0xBEEF);
  tprintf("%s\r\n", buf);

  heap = (char *)malloc(64);
  if (heap != 0) {
    tmemset(heap, 0, 64);
    tmemcpy(heap, "WINTEST: malloc/memset/memcpy work", 34);
    tprintf("%s\r\n", heap);
  }

  tls = TlsAlloc();
  TlsSetValue(tls, &tls_val);
  if (TlsGetValue(tls) == &tls_val) {
    tprintf("WINTEST: TLS index %u works\r\n", tls);
  }

  th = CreateThread(0, 0, (void *)WINAPI_thread, (void *)(long long)5, 0, &tid);
  WaitForSingleObject(th, 1000);
  GetExitCodeThread(th, &code);
  tprintf("WINTEST: thread handle %p exit code %u\r\n", th, code);

  tprintf("WINTEST: TEB self (gs:[0x30]) = 0x%llx\r\n", __readgsqword(0x30));

  MessageBoxA(0, "Hello from a Windows user32 call on HyNIX.", "HyNIX", 0);

  wc.style = 0; wc.pad = 0; wc.lpfnWndProc = (void *)wnd_proc;
  wc.cbClsExtra = 0; wc.cbWndExtra = 0; wc.hInstance = 0; wc.hIcon = 0;
  wc.hCursor = 0; wc.hbrBackground = 0; wc.lpszMenuName = 0; wc.lpszClassName = "HyTest";
  tprintf("WINTEST: RegisterClassA = %u\r\n", RegisterClassA(&wc));

  hwnd = CreateWindowExA(0, "HyTest", "HyNIX window test", 0, 100, 100, 320, 200, 0, 0, 0, 0);
  tprintf("WINTEST: CreateWindowExA = %p\r\n", hwnd);
  ShowWindow(hwnd, 5);
  UpdateWindow(hwnd);

  while (GetMessageA(msg, 0, 0, 0)) {
    TranslateMessage(msg);
    DispatchMessageA(msg);
  }
  tprintf("WINTEST: message loop ended\r\n");

  tprintf("WINTEST: done, exit code 0\r\n");
  ExitProcess(0);
  return 0;
}
