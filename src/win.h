// Минимальные объявления Win32 (на ПК нет Windows SDK, собираем clang из Android NDK).
#pragma once
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef int BOOL; typedef long LONG; typedef unsigned long DWORD; typedef u16 WCHAR; typedef long HRESULT;
typedef void *HANDLE, *HWND, *HKL, *HMENU, *HICON, *HFONT, *HKEY, *HINSTANCE, *HGLOBAL;
typedef u64 WPARAM; typedef long long LPARAM, LRESULT;
#define API __declspec(dllimport)
#define NULL ((void*)0)
typedef struct { LONG x, y; } POINT;
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { HWND hwnd; u32 message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; } MSG;
typedef LRESULT (*WNDPROC)(HWND, u32, WPARAM, LPARAM);
typedef struct { u32 cbSize, style; WNDPROC proc; int clsExtra, wndExtra; HINSTANCE inst; HICON icon; HANDLE cursor, brush;
  const WCHAR *menu, *cls; HICON iconSm; } WNDCLASSEXW;
typedef struct { DWORD cbSize, flags; HWND active, focus, capture, menuOwner, moveSize, caret; RECT rcCaret; } GUITHREADINFO;
typedef struct { u16 vk, scan; DWORD flags, time; u64 extra; } KEYBDINPUT;
typedef struct { DWORD vk, scan, flags, time; u64 extra; } KBDLLHOOKSTRUCT;
typedef struct { DWORD type; union { KEYBDINPUT ki; u8 pad[32]; }; } INPUT;
typedef struct { u32 d1; u16 d2, d3; u8 d4[8]; } GUID;
typedef struct { DWORD cbSize; HWND hwnd; u32 id, flags, cbMsg; HICON icon; WCHAR tip[128]; DWORD state, stateMask;
  WCHAR info[256]; u32 version; WCHAR title[64]; DWORD infoFlags; GUID guid; HICON balloon; } NOTIFYICONDATAW;
typedef struct { u16 vt, r1, r2, r3; union { LONG l; short b; u64 q[2]; }; } VARIANT;
typedef struct { LONG h, w, esc, orient, weight; u8 rest[8]; WCHAR face[32]; } LOGFONTW;
typedef struct { u32 cb; int a[5]; LOGFONTW cap; int b[2]; LOGFONTW smcap; int c[2]; LOGFONTW menu, status, message; int pad; } NONCLIENTMETRICSW;

// kernel32
API void ExitProcess(u32); API HANDLE GetProcessHeap(void); API void *HeapAlloc(HANDLE, DWORD, u64); API BOOL HeapFree(HANDLE, DWORD, void*);
API HGLOBAL GlobalAlloc(u32, u64); API void *GlobalLock(HGLOBAL); API BOOL GlobalUnlock(HGLOBAL); API u64 GlobalSize(HGLOBAL); API HGLOBAL GlobalFree(HGLOBAL);
API HINSTANCE GetModuleHandleW(const WCHAR*); API HINSTANCE LoadLibraryExW(const WCHAR*, HANDLE, DWORD); API void *GetProcAddress(HINSTANCE, const char*);
API DWORD GetModuleFileNameW(HINSTANCE, WCHAR*, DWORD); API HANDLE CreateMutexW(void*, BOOL, const WCHAR*); API DWORD GetLastError(void);
API u64 GetTickCount64(void); API HANDLE GetCurrentProcess(void); API BOOL SetProcessWorkingSetSize(HANDLE, u64, u64);
API HANDLE CreateThread(void*, u64, DWORD (*)(void*), void*, DWORD, DWORD*); API BOOL SetThreadPriority(HANDLE, int); API DWORD WaitForSingleObject(HANDLE, DWORD); API BOOL CloseHandle(HANDLE);
// user32
API HANDLE SetWindowsHookExW(int, LRESULT (*)(int, WPARAM, LPARAM), HINSTANCE, DWORD); API BOOL UnhookWindowsHookEx(HANDLE); API LRESULT CallNextHookEx(HANDLE, int, WPARAM, LPARAM); API BOOL PostThreadMessageW(DWORD, u32, WPARAM, LPARAM);
API u16 RegisterClassExW(const WNDCLASSEXW*); API HWND CreateWindowExW(DWORD, const WCHAR*, const WCHAR*, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void*);
API LRESULT DefWindowProcW(HWND, u32, WPARAM, LPARAM); API BOOL DestroyWindow(HWND); API BOOL ShowWindow(HWND, int); API BOOL SetForegroundWindow(HWND);
API BOOL GetMessageW(MSG*, HWND, u32, u32); API BOOL PeekMessageW(MSG*, HWND, u32, u32, u32); API BOOL TranslateMessage(const MSG*); API LRESULT DispatchMessageW(const MSG*);
API BOOL IsDialogMessageW(HWND, MSG*); API void PostQuitMessage(int); API BOOL PostMessageW(HWND, u32, WPARAM, LPARAM); API LRESULT SendMessageW(HWND, u32, WPARAM, LPARAM);
API LRESULT SendMessageTimeoutW(HWND, u32, WPARAM, LPARAM, u32, u32, u64*); API u32 RegisterWindowMessageW(const WCHAR*); API HWND FindWindowW(const WCHAR*, const WCHAR*);
API DWORD MsgWaitForMultipleObjectsEx(DWORD, const HANDLE*, DWORD, DWORD, DWORD); API u64 SetTimer(HWND, u64, u32, void*); API BOOL KillTimer(HWND, u64);
API BOOL RegisterHotKey(HWND, int, u32, u32); API BOOL UnregisterHotKey(HWND, int); API u32 SendInput(u32, INPUT*, int); API short GetAsyncKeyState(int); API short GetKeyState(int);
API u32 MapVirtualKeyW(u32, u32); API int GetKeyNameTextW(LONG, WCHAR*, int); API int GetKeyboardLayoutList(int, HKL*);
API HWND GetForegroundWindow(void); API DWORD GetWindowThreadProcessId(HWND, DWORD*); API BOOL GetGUIThreadInfo(DWORD, GUITHREADINFO*);
API int GetClassNameW(HWND, WCHAR*, int); API u32 RealGetWindowClassW(HWND, WCHAR*, u32); API LONG GetWindowLongW(HWND, int);
API BOOL OpenClipboard(HWND); API BOOL CloseClipboard(void); API BOOL EmptyClipboard(void); API HANDLE GetClipboardData(u32); API HANDLE SetClipboardData(u32, HANDLE);
API u32 EnumClipboardFormats(u32); API BOOL IsClipboardFormatAvailable(u32); API DWORD GetClipboardSequenceNumber(void); API u32 RegisterClipboardFormatW(const WCHAR*);
API HICON LoadIconW(HINSTANCE, const WCHAR*); API HANDLE LoadImageW(HINSTANCE, const WCHAR*, u32, int, int, u32); API HANDLE LoadCursorW(HINSTANCE, const WCHAR*);
API HMENU CreatePopupMenu(void); API BOOL AppendMenuW(HMENU, u32, u64, const WCHAR*); API BOOL TrackPopupMenu(HMENU, u32, int, int, int, HWND, const RECT*); API BOOL DestroyMenu(HMENU);
API BOOL GetCursorPos(POINT*); API BOOL SetWindowTextW(HWND, const WCHAR*); API HWND SetFocus(HWND); API u32 GetDpiForSystem(void); API int GetSystemMetrics(int);
API BOOL SystemParametersInfoW(u32, u32, void*, u32); API BOOL AdjustWindowRectExForDpi(RECT*, DWORD, BOOL, DWORD, u32); API HWND GetDlgItem(HWND, int);
// прочие
API HFONT CreateFontIndirectW(const LOGFONTW*); API BOOL DeleteObject(HANDLE);
API BOOL Shell_NotifyIconW(DWORD, NOTIFYICONDATAW*);
API LONG RegCreateKeyExW(HKEY, const WCHAR*, DWORD, WCHAR*, DWORD, DWORD, void*, HKEY*, DWORD*); API LONG RegCloseKey(HKEY);
API LONG RegGetValueW(HKEY, const WCHAR*, const WCHAR*, DWORD, DWORD*, void*, DWORD*); API LONG RegSetValueExW(HKEY, const WCHAR*, DWORD, DWORD, const void*, DWORD);
API LONG RegDeleteValueW(HKEY, const WCHAR*);
