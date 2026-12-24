// «Раскладка» — по одной клавише переводит набранный текст в другую раскладку.
// Без CRT и фреймворков; в простое процесс спит в GetMessage. Хук клавиатуры ставится,
// только если выбрана одиночная Alt/Ctrl/Shift: RegisterHotKey такие клавиши не умеет.
#include "win.h"
#include "convert.h"

void *memset(void *d, int c, u64 n) { void *r = d; __asm__ volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory"); return r; }
void *memcpy(void *d, const void *s, u64 n) { void *r = d; __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n)::"memory"); return r; }

#ifndef NAME // тестовая копия собирается под другим именем, чтобы не мешать рабочей
#define NAME u"Raskladka"
#endif
#define CLS NAME u"Wnd"
#define REGKEY u"Software\\" NAME
#define RUNKEY u"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define HKCU ((HKEY)(u64)(long long)(int)0x80000001)
enum { WM_TRAY = 0x8001, WM_OPENCFG = 0x8002, WM_TAP = 0x8003, WM_VERSION = 0x8004 };
enum { T_RESTORE = 1, VERSION = 3 };
enum { ID_KEY = 101, ID_SWITCH, ID_AUTORUN, ID_CLOSE, ID_NOTE, ID_ENABLED, ID_SETTINGS, ID_EXIT };
enum { VK_CTRL = 0x11, VK_SHIFT = 0x10, VK_ALT = 0x12, VK_LEFT = 0x25, VK_RIGHT = 0x27, VK_INSERT = 0x2D, VK_PAUSE = 0x13, VK_SCROLL = 0x91 };
enum { CF_TEXT = 1, CF_BITMAP = 2, CF_OEMTEXT = 7, CF_DIB = 8, CF_UNICODE = 13, CF_LOCALE = 16, CF_DIBV5 = 17 };

static HINSTANCE g_inst; static HWND g_main, g_cfg; static HFONT g_font; static u32 g_taskbarMsg;
static u32 g_vk = VK_PAUSE, g_mods, g_switch = 1, g_enabled = 1; static int g_capturing, g_hotkeyOk;

static void *alloc(u64 n) { return HeapAlloc(GetProcessHeap(), 8, n); }
static void release(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static int len(const WCHAR *s) { int n = 0; while (s[n]) n++; return n; }
static WCHAR *put(WCHAR *d, const WCHAR *s) { while ((*d = *s++)) d++; return d; }
static WCHAR low(WCHAR c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int has(const WCHAR *s, const WCHAR *sub) { // подстрока без учёта регистра
  for (; *s; s++) { int i = 0; while (sub[i] && low(s[i]) == low(sub[i])) i++; if (!sub[i]) return 1; }
  return 0;
}
// Ждём, продолжая отвечать на межпроцессные сообщения: иначе чужой EmptyClipboard завис бы на нас.
static void nap(u32 ms) { MSG m; MsgWaitForMultipleObjectsEx(0, NULL, ms, 0x40, 0); PeekMessageW(&m, NULL, 0, 0, 0x40 << 16); }

// ---------- Буфер обмена: сохранить и вернуть как было ----------
static struct { u32 fmt; HGLOBAL h; } g_saved[48];
static int g_nSaved, g_haveSaved; static DWORD g_ourSeq;
static u32 f_vscode, f_vsLine, f_noMonitor, f_noHistory, f_noCloud, f_dataObj, f_olePriv;

static int openClip(void) { for (int i = 0; i < 40; i++) { if (OpenClipboard(g_main)) return 1; nap(5); } return 0; }
static HGLOBAL dup(HGLOBAL h, u64 n) {
  HGLOBAL c = GlobalAlloc(2, n); if (!c) return NULL;
  void *s = GlobalLock(h), *d = GlobalLock(c);
  if (s && d) memcpy(d, s, n);
  GlobalUnlock(h); GlobalUnlock(c);
  if (!s) { GlobalFree(c); return NULL; }
  return c;
}
static void dropSaved(void) { for (int i = 0; i < g_nSaved; i++) if (g_saved[i].h) GlobalFree(g_saved[i].h); g_nSaved = g_haveSaved = 0; }
static int saveClip(void) {
  KillTimer(g_main, T_RESTORE);
  if (g_haveSaved && GetClipboardSequenceNumber() == g_ourSeq) return 1; // прошлое сохранение ещё не вернули
  dropSaved();
  if (!openClip()) return 0;
  int text = 0, dib = 0; u64 total = 0;
  for (u32 f = 0; (f = EnumClipboardFormats(f)) && g_nSaved < 48;) {
    if (f == CF_BITMAP || f == 3 || f == 9 || f == 14 || (f >= 0x80 && f <= 0x8E) || (f >= 0x300 && f <= 0x3FF)) continue; // не память
    if (f == f_dataObj || f == f_olePriv) continue;
    if ((f == CF_TEXT || f == CF_OEMTEXT || f == CF_UNICODE) && text) continue; // остальные Windows создаст сама
    if ((f == CF_DIB || f == CF_DIBV5) && dib) continue;
    HGLOBAL h = GetClipboardData(f); u64 n = h ? GlobalSize(h) : 0;
    if (!n || total + n > 64u << 20) continue;
    HGLOBAL c = dup(h, n); if (!c) continue;
    total += n; g_saved[g_nSaved].fmt = f; g_saved[g_nSaved++].h = c;
    if (f == CF_TEXT || f == CF_OEMTEXT || f == CF_UNICODE) text = 1;
    if (f == CF_DIB || f == CF_DIBV5) dib = 1;
  }
  CloseClipboard();
  g_ourSeq = GetClipboardSequenceNumber();
  return g_haveSaved = 1;
}
static void restoreClip(void) {
  KillTimer(g_main, T_RESTORE);
  if (g_haveSaved && GetClipboardSequenceNumber() == g_ourSeq && openClip()) { // если уже скопировали другое — не трогаем
    EmptyClipboard();
    for (int i = 0; i < g_nSaved; i++) if (SetClipboardData(g_saved[i].fmt, g_saved[i].h)) g_saved[i].h = NULL;
    HGLOBAL z = GlobalAlloc(0x42, 4); // не дублировать в журнал Win+V
    if (z && !SetClipboardData(f_noHistory, z)) GlobalFree(z);
    CloseClipboard();
  }
  dropSaved();
}
static int setClipText(const WCHAR *s, int n) {
  HGLOBAL h = GlobalAlloc(2, (u64)(n + 1) * 2); if (!h) return 0;
  WCHAR *d = GlobalLock(h); memcpy(d, s, (u64)n * 2); d[n] = 0; GlobalUnlock(h);
  if (!openClip()) { GlobalFree(h); return 0; }
  EmptyClipboard();
  int ok = SetClipboardData(CF_UNICODE, h) != NULL; if (!ok) GlobalFree(h);
  u32 f[3]; f[0] = f_noMonitor; f[1] = f_noHistory; f[2] = f_noCloud;
  for (int i = 0; i < 3; i++) { HGLOBAL z = GlobalAlloc(0x42, 4); if (z && !SetClipboardData(f[i], z)) GlobalFree(z); }
  CloseClipboard();
  g_ourSeq = GetClipboardSequenceNumber();
  return ok;
}
// Редакторы кода без выделения копируют всю строку — это не выделение.
static int isLineCopy(void) {
  if (IsClipboardFormatAvailable(f_vsLine)) return 1;
  HGLOBAL h = GetClipboardData(f_vscode); if (!h) return 0;
  static const WCHAR key[] = u"isFromEmptySelection\":true"; int k = len(key), hit = 0;
  const u8 *p = GlobalLock(h); long long n = (long long)GlobalSize(h) - k * 2;
  for (long long i = 0; p && i <= n && !hit; i++) { int j = 0; while (j < k && (p[i + j * 2] | p[i + j * 2 + 1] << 8) == key[j]) j++; hit = j == k; }
  GlobalUnlock(h); return hit;
}

// ---------- Ввод ----------
#define MINE 0x52534B4Cu // метка своих нажатий, чтобы хук их пропускал
static INPUT g_in[64]; static int g_nIn;
static void flush(void) { if (g_nIn) SendInput(g_nIn, g_in, sizeof(INPUT)); g_nIn = 0; }
static void key(u32 vk, int up) {
  if (g_nIn == 64) flush();
  INPUT *i = &g_in[g_nIn++]; memset(i, 0, sizeof *i);
  i->type = 1; i->ki.vk = vk; i->ki.scan = MapVirtualKeyW(vk, 0);
  int ext = (vk >= 0x21 && vk <= 0x2E) || vk == 0x5B || vk == 0x5C || vk == 0xA3 || vk == 0xA5 || vk == 0x5D;
  i->ki.extra = MINE;
  i->ki.flags = (up ? 2 : 0) | (ext ? 1 : 0);
}
static void chord(u32 mod, u32 vk) { key(mod, 0); key(vk, 0); key(vk, 1); key(mod, 1); flush(); }
static void releaseMods(void) {
  static const u8 m[] = {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0x5B, 0x5C};
  for (int i = 0; i < 8; i++) if (GetAsyncKeyState(m[i]) < 0) {
    if (i >= 4) { key(0xE8, 0); key(0xE8, 1); } // «пустая» клавиша, чтобы Alt/Win не открыли меню
    key(m[i], 1);
  }
  flush();
}
// ---------- Одиночная Alt / Ctrl / Shift ----------
// Срабатывает короткое нажатие без других клавиш и щелчков, поэтому Alt+Tab, Alt+Shift и прочее работают как раньше.
// Свой поток, чтобы набор текста не ждал, пока основной занят заменой.
static HANDLE g_hookThread; static DWORD g_hookTid; static u32 g_tapVk;
static int isMod(u32 vk) { return vk >= 0xA0 && vk <= 0xA5; }
static LRESULT hookProc(int code, WPARAM w, LPARAM l) {
  static int armed, down; static DWORD since;
  const KBDLLHOOKSTRUCT *k = (void *)l;
  if (code == 0 && k->extra != MINE) {
    int up = (k->flags & 0x80) != 0;
    if (k->vk != g_tapVk) { if (!up) armed = 0; }
    else if (!up) {
      if (!down) {
        down = armed = 1; since = k->time;
        for (u32 m = 0xA0; m <= 0xA5; m++) if (m != g_tapVk && !(g_tapVk == 0xA5 && m == 0xA2) && GetAsyncKeyState(m) < 0) armed = 0; // перед AltGr Windows сама жмёт Ctrl
        if (GetAsyncKeyState(0x5B) < 0 || GetAsyncKeyState(0x5C) < 0) armed = 0;
        for (int b = 1; b <= 4; b++) if (b != 3 && GetAsyncKeyState(b) < 0) armed = 0; // заодно сбрасывает «было нажатие»
      }
    } else {
      down = 0;
      for (int b = 1; b <= 4; b++) if (b != 3 && GetAsyncKeyState(b)) armed = 0;
      if (armed && k->time - since < 500) {
        if (g_tapVk >= 0xA4) { // «пустая» клавиша до отпускания Alt: меню программы не откроется
          INPUT e[2]; memset(e, 0, sizeof e); e[0].type = e[1].type = 1; e[0].ki.vk = e[1].ki.vk = 0xE8; e[0].ki.extra = e[1].ki.extra = MINE; e[1].ki.flags = 2;
          SendInput(2, e, sizeof(INPUT));
        }
        PostMessageW(g_main, WM_TAP, 0, 0);
      }
      armed = 0;
    }
  }
  return CallNextHookEx(NULL, code, w, l);
}
static DWORD hookThread(void *x) {
  MSG m; HANDLE h = SetWindowsHookExW(13, hookProc, g_inst, 0);
  while (GetMessageW(&m, NULL, 0, 0) > 0) {}
  if (h) UnhookWindowsHookEx(h);
  return 0;
}
static void unlisten(void) {
  UnregisterHotKey(g_main, 1);
  if (!g_hookThread) return;
  while (!PostThreadMessageW(g_hookTid, 0x12, 0, 0) && WaitForSingleObject(g_hookThread, 5) == 258) {}
  WaitForSingleObject(g_hookThread, 1000); CloseHandle(g_hookThread); g_hookThread = NULL;
}
static int listen(void) {
  if (!isMod(g_vk)) return RegisterHotKey(g_main, 1, g_mods | 0x4000, g_vk);
  g_tapVk = g_vk; g_hookThread = CreateThread(NULL, 0, hookThread, NULL, 0, &g_hookTid);
  if (g_hookThread) SetThreadPriority(g_hookThread, 2);
  return g_hookThread != NULL;
}

// Просит программу скопировать выделенное. Ctrl+Insert, а не Ctrl+C: в терминалах тот прерывает команду.
static WCHAR *copySel(u32 timeout, int settle, int *n) {
  DWORD seq = GetClipboardSequenceNumber(); u64 end = GetTickCount64() + timeout; WCHAR *r = NULL;
  chord(VK_CTRL, VK_INSERT);
  while (GetClipboardSequenceNumber() == seq) { if (GetTickCount64() >= end) return NULL; nap(4); }
  // Ждём, пока буфер не успокоится: копирование бывает в несколько шагов, а первым мог прийти запоздалый ответ.
  seq = GetClipboardSequenceNumber(); end = GetTickCount64() + 300;
  for (u64 q = GetTickCount64() + settle; GetTickCount64() < q && GetTickCount64() < end;) {
    nap(8); DWORD c = GetClipboardSequenceNumber(); if (c != seq) { seq = c; q = GetTickCount64() + settle; }
  }
  if (!openClip()) return NULL;
  HGLOBAL h = isLineCopy() ? NULL : GetClipboardData(CF_UNICODE);
  const WCHAR *p = h ? GlobalLock(h) : NULL;
  if (p) {
    int max = (int)(GlobalSize(h) / 2), k = 0; while (k < max && p[k]) k++;
    if (k && (r = alloc((u64)(k + 1) * 2))) { memcpy(r, p, (u64)k * 2); *n = k; }
    GlobalUnlock(h);
  }
  CloseClipboard();
  g_ourSeq = GetClipboardSequenceNumber();
  return r;
}

// ---------- Где находится курсор ----------
enum { F_NO, F_EDIT, F_OTHER };
#define VT(o, i, T) ((T)(*(void ***)(o))[i])
typedef u32 (*RelFn)(void *);

static int msaaCaret(HWND h) { // Chromium/Electron отдают каретку, только если фокус в поле ввода
  static const GUID IID_IAcc = {0x618736e0, 0x3c3d, 0x11cf, {0x81, 0x0c, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
  static HRESULT (*fromWnd)(HWND, DWORD, const GUID *, void **); void *acc = NULL; int ok = 0;
  if (!fromWnd) { HINSTANCE m = LoadLibraryExW(u"oleacc.dll", NULL, 0x800); if (m) fromWnd = GetProcAddress(m, "AccessibleObjectFromWindow"); }
  if (!fromWnd || fromWnd(h, 0xFFFFFFF8, &IID_IAcc, &acc) < 0 || !acc) return 0;
  VARIANT self, st; memset(&self, 0, sizeof self); memset(&st, 0, sizeof st); self.vt = 3;
  LONG x = 0, y = 0, w = 0, hh = 0;
  HRESULT a = VT(acc, 14, HRESULT(*)(void *, VARIANT, VARIANT *))(acc, self, &st);
  HRESULT b = VT(acc, 22, HRESULT(*)(void *, LONG *, LONG *, LONG *, LONG *, VARIANT))(acc, &x, &y, &w, &hh, self);
  ok = b >= 0 && hh > 0 && !(a >= 0 && st.vt == 3 && (st.l & 0x8001)); // невидимая/недоступная
  VT(acc, 2, RelFn)(acc);
  return ok;
}
static int uiaEditable(void) { // WPF, WinUI, Firefox и прочие, у кого нет системной каретки
  static const GUID CLS_UIA = {0xff48dba4, 0x60ef, 0x4201, {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}};
  static const GUID IID_UIA = {0x30cbe57d, 0xd9d0, 0x452a, {0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee}};
  static const int prop[] = {30003, 30019, 30043, 30046}; // тип, пароль, есть Value, только чтение
  static void *uia, *req; void *el = NULL; int ok = 0; // загружается при первой надобности и остаётся: создавать заново долго
  if (!uia) {
    HINSTANCE ole = LoadLibraryExW(u"ole32.dll", NULL, 0x800); if (!ole) return 0;
    HRESULT (*init)(void *, DWORD) = GetProcAddress(ole, "CoInitializeEx");
    HRESULT (*create)(const GUID *, void *, DWORD, const GUID *, void **) = GetProcAddress(ole, "CoCreateInstance");
    if (init(NULL, 2) < 0 || create(&CLS_UIA, NULL, 1, &IID_UIA, &uia) < 0) return 0;
    if (VT(uia, 20, HRESULT(*)(void *, void **))(uia, &req) < 0) { VT(uia, 2, RelFn)(uia); uia = NULL; return 0; }
    for (int i = 0; i < 4; i++) VT(req, 3, HRESULT(*)(void *, int))(req, prop[i]); // все свойства одним запросом
  }
  if (VT(uia, 12, HRESULT(*)(void *, void *, void **))(uia, req, &el) >= 0 && el) {
    VARIANT v[4]; memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) VT(el, 12, HRESULT(*)(void *, int, VARIANT *))(el, prop[i], &v[i]);
    int type = v[0].l, writable = v[2].vt == 11 && v[2].b && !(v[3].vt == 11 && v[3].b);
    ok = !(v[1].vt == 11 && v[1].b) && ((type == 50004 && (writable || !v[2].b)) || ((type == 50030 || type == 50003) && writable));
    VT(el, 2, RelFn)(el);
  }
  return ok;
}
static int detect(HWND *out) {
  GUITHREADINFO g; memset(&g, 0, sizeof g); g.cbSize = sizeof g; WCHAR c[96], r[96]; u64 res;
  HWND fg = GetForegroundWindow(); if (!fg || !GetGUIThreadInfo(GetWindowThreadProcessId(fg, NULL), &g)) return F_NO;
  HWND h = g.focus ? g.focus : fg; *out = h; c[0] = r[0] = 0;
  GetClassNameW(fg, c, 96);
  if (has(c, u"ConsoleWindow") || has(c, u"CASCADIA_HOSTING") || has(c, u"mintty")) return F_NO;
  if (!SendMessageTimeoutW(h, 0, 0, 0, 2, 300, &res)) return F_NO; // программа зависла
  GetClassNameW(h, c, 96); RealGetWindowClassW(h, r, 96); LONG st = GetWindowLongW(h, -16);
  int edit = (has(r, u"edit") && len(r) == 4) || (has(c, u"edit") && len(c) == 4) || has(c, u".edit."); // последнее — WinForms
  if ((edit || has(c, u"richedit")) && (st & 0x820)) return F_NO; // только чтение или пароль
  if (edit) return F_EDIT;
  if (g.caret || has(c, u"richedit") || msaaCaret(h)) return F_OTHER;
  return !has(c, u"Chrome_") && uiaEditable() ? F_OTHER : F_NO;
}

// ---------- Замена текста ----------
// Последняя замена: что вставили и что было. Нажали снова на том же тексте — меняем местами.
static struct { HWND h; WCHAR *now, *was; int n, sel; } g_last;

static int same(const WCHAR *a, int na, const WCHAR *b, int nb) { // без пробелов: редакторы меняют переводы строк и nbsp
  int i = 0, j = 0;
  for (;;) {
    while (i < na && isSpace(a[i])) i++;
    while (j < nb && isSpace(b[j])) j++;
    if (i == na || j == nb) return i == na && j == nb;
    if (a[i++] != b[j++]) return 0;
  }
}
static int isLast(const WCHAR *s, int n) { return g_last.now && same(s, n, g_last.now, g_last.n); }
// Возвращает новый текст (принадлежит g_last) или NULL, если менять нечего. Забирает s себе.
static WCHAR *flip(HWND h, WCHAR *s, int n, int sel, int *outLen) {
  WCHAR *t;
  if (isLast(s, n)) { t = g_last.was; g_last.was = g_last.now; g_last.now = t; release(s); }
  else {
    if (!(t = alloc((u64)(n + 1) * 2)) || !convert(s, n, t)) { release(t); release(s); return NULL; }
    release(g_last.now); release(g_last.was); g_last.now = t; g_last.was = s; g_last.n = n;
  }
  g_last.h = h; g_last.sel = sel; *outLen = g_last.n;
  return t;
}
static void switchLayout(HWND h, const WCHAR *t, int n) { // дальше печатать сразу на нужном языке
  int want = NONE; for (int i = n; i-- > 0 && !want;) want = script(t[i]);
  HKL l[16]; int k = GetKeyboardLayoutList(16, l);
  for (int i = 0; g_switch && want && i < k; i++) if (((u64)l[i] & 0x3FF) == (want == CYR ? 0x19 : 0x09)) { PostMessageW(h, 0x50, 0, (LPARAM)l[i]); return; }
}
static LRESULT ask(HWND h, u32 m, WPARAM w, LPARAM l) { u64 r = 0; return SendMessageTimeoutW(h, m, w, l, 2, 2000, &r) ? (LRESULT)r : 0; }

static void doEdit(HWND h) { // обычное поле Windows: напрямую, без буфера обмена
  DWORD a = 0, b = 0; int n = (int)ask(h, 0x0E, 0, 0), k; if (n <= 0 || n > 8 << 20) return;
  WCHAR *all = alloc((u64)(n + 2) * 2); if (!all) return;
  n = (int)ask(h, 0x0D, n + 1, (LPARAM)all);
  ask(h, 0xB0, (WPARAM)&a, (LPARAM)&b);
  if (a > b || b > (DWORD)n) { release(all); return; }
  DWORD caret = b; int sel = a != b;
  if (!sel && g_last.sel && g_last.h == h && b >= (DWORD)g_last.n && isLast(all + b - g_last.n, g_last.n)) { a = b - g_last.n; sel = 1; }
  if (!sel) { a = 0; b = n; }
  int m = b - a; WCHAR *s = alloc((u64)(m + 1) * 2); if (!s) { release(all); return; }
  memcpy(s, all + a, (u64)m * 2); release(all);
  WCHAR *t = flip(h, s, m, sel, &k); if (!t) return;
  ask(h, 0xB1, a, b); ask(h, 0xC2, 1, (LPARAM)t); ask(h, 0xB1, caret, caret);
  switchLayout(h, t, k);
}
static void doOther(HWND h) {
  int n = 0, sel = 1, k; if (!saveClip()) return;
  releaseMods();
  WCHAR *s = copySel(150, 15, &n);
  if (!s && g_last.sel && g_last.h == h && g_last.n <= 5000) { // вернуть: выделяем назад только что вставленное
    int steps = 0; for (int i = 0; i < g_last.n; i++) steps += g_last.now[i] != '\r' && (g_last.now[i] & 0xFC00) != 0xDC00;
    key(VK_SHIFT, 0); while (steps--) { key(VK_LEFT, 0); key(VK_LEFT, 1); } key(VK_SHIFT, 1); flush();
    s = copySel(300 + g_last.n / 4, 30, &n);
    if (s && !isLast(s, n)) { release(s); s = NULL; }
  }
  if (!s) { sel = 0; chord(VK_CTRL, 'A'); s = copySel(500, 40, &n); }
  WCHAR *t = s ? flip(h, s, n, sel, &k) : NULL;
  if (t && setClipText(t, k)) { chord(VK_CTRL, 'V'); switchLayout(h, t, k); }
  else if (!sel) { key(VK_RIGHT, 0); key(VK_RIGHT, 1); flush(); } // менять нечего — снимаем выделение
  SetTimer(g_main, T_RESTORE, 500, NULL); // программа успевает вставить, затем буфер возвращается
}

// ---------- Настройки ----------
static u32 regGet(const WCHAR *name, u32 def) { DWORD v, n = 4; return RegGetValueW(HKCU, REGKEY, name, 0x10, NULL, &v, &n) ? def : v; }
static void regSet(const WCHAR *name, u32 v) {
  HKEY k; if (RegCreateKeyExW(HKCU, REGKEY, 0, NULL, 0, 2, NULL, &k, NULL)) return;
  RegSetValueExW(k, name, 0, 4, &v, 4); RegCloseKey(k);
}
static int autorun(void) { return !RegGetValueW(HKCU, RUNKEY, NAME, 2, NULL, NULL, NULL); }
static void setAutorun(int on) {
  HKEY k; static WCHAR p[1024]; if (RegCreateKeyExW(HKCU, RUNKEY, 0, NULL, 0, 2, NULL, &k, NULL)) return;
  if (on) { p[0] = '"'; GetModuleFileNameW(NULL, p + 1, 1000); put(p + len(p), u"\" /auto"); RegSetValueExW(k, NAME, 0, 1, p, (len(p) + 1) * 2); }
  else RegDeleteValueW(k, NAME);
  RegCloseKey(k);
}
static void hotkeyName(WCHAR *d) {
  if (g_mods & 2) d = put(d, u"Ctrl + ");
  if (g_mods & 1) d = put(d, u"Alt + ");
  if (g_mods & 4) d = put(d, u"Shift + ");
  static const WCHAR *const mod[] = {u"Левый Shift", u"Правый Shift", u"Левый Ctrl", u"Правый Ctrl", u"Левый Alt", u"Правый Alt"};
  if (isMod(g_vk)) put(d, mod[g_vk - 0xA0]); else if (g_vk == VK_PAUSE) put(d, u"Pause"); else if (g_vk == VK_INSERT) put(d, u"Insert"); else if (g_vk == VK_SCROLL) put(d, u"Scroll Lock");
  else if (g_vk >= 0x70 && g_vk <= 0x87) { u32 n = g_vk - 0x6F; *d++ = 'F'; if (n > 9) *d++ = '0' + n / 10; *d++ = '0' + n % 10; *d = 0; }
  else { *d = 0; u32 s = MapVirtualKeyW(g_vk, 4); GetKeyNameTextW((s & 0xFF) << 16 | (s >> 8 ? 1 << 24 : 0), d, 32); }
}
static void applyHotkey(void) {
  unlisten();
  g_hotkeyOk = !g_enabled || listen();
}
static void tray(DWORD op) {
  static NOTIFYICONDATAW n; n.cbSize = sizeof n; n.hwnd = g_main; n.id = 1; n.flags = 7; n.cbMsg = WM_TRAY;
  if (!n.icon) n.icon = LoadImageW(g_inst, (WCHAR *)1, 1, GetSystemMetrics(49), GetSystemMetrics(50), 0);
  WCHAR *d = put(n.tip, u"Раскладка — ");
  if (!g_enabled) put(d, u"выключена"); else if (!g_hotkeyOk) put(d, u"клавиша занята другой программой"); else hotkeyName(d);
  Shell_NotifyIconW(op, &n);
}
static void cfgRefresh(void) {
  if (!g_cfg) return;
  WCHAR b[96]; hotkeyName(b);
  SetWindowTextW(GetDlgItem(g_cfg, ID_KEY), g_capturing ? u"Нажмите клавишу…" : b);
  SetWindowTextW(GetDlgItem(g_cfg, ID_NOTE), g_capturing ? u"Alt, Ctrl, Shift, F1–F11, Pause, Insert, Scroll Lock или сочетание с Ctrl / Alt. Esc — отмена."
    : !g_hotkeyOk ? u"Эта клавиша занята другой программой. Выберите другую."
    : u"Нажмите её в поле ввода — текст сменит раскладку. Ещё раз — вернётся как был.");
}
static void endCapture(void) { if (g_capturing) { g_capturing = 0; applyHotkey(); tray(1); cfgRefresh(); } }
static void setKey(u32 vk, u32 m) { g_vk = vk; g_mods = m; regSet(u"Key", vk); regSet(u"Mods", m); endCapture(); }
static u32 g_lone;
static void capture(u32 vk, LPARAM l, int up) {
  // Alt/Ctrl/Shift выбираем, когда их отпустили, не нажав ничего ещё
  if (vk >= 0x10 && vk <= 0x12) {
    u32 side = vk == VK_SHIFT ? (((l >> 16) & 0xFF) == 0x36 ? 0xA1 : 0xA0) : (vk == VK_CTRL ? 0xA2 : 0xA4) + ((l >> 24) & 1);
    if (!up) { if (!(l & 1 << 30)) g_lone = !g_lone || (g_lone == 0xA2 && side == 0xA5) ? side : 1; } // вторая подряд — уже сочетание; Ctrl + правый Alt — это AltGr
    else if (g_lone == side) { g_lone = 0; setKey(side, 0); }
    else if (!(g_lone == 0xA5 && side == 0xA2)) g_lone = 0;
    return;
  }
  if (up) return;
  g_lone = 0;
  if (vk == 0x14 || vk == 0x5B || vk == 0x5C) return;
  if (vk == 0x1B) { endCapture(); return; }
  u32 m = (GetKeyState(VK_CTRL) < 0 ? 2 : 0) | (GetKeyState(VK_ALT) < 0 ? 1 : 0) | (GetKeyState(VK_SHIFT) < 0 ? 4 : 0);
  if (vk == 3) vk = VK_PAUSE; // Ctrl+Pause приходит как Break
  int alone = vk == VK_PAUSE || vk == VK_SCROLL || vk == VK_INSERT || (vk >= 0x70 && vk <= 0x87);
  if (alone || (m & 3)) setKey(vk, m); // обычные буквы нужны для печати
}
static HWND ctl(const WCHAR *cls, const WCHAR *text, DWORD style, int id, int x, int y, int w, int h) {
  int d = GetDpiForSystem();
  HWND c = CreateWindowExW(0, cls, text, 0x50000000 | style, x * d / 96, y * d / 96, w * d / 96, h * d / 96, g_cfg, (HMENU)(u64)id, g_inst, NULL);
  SendMessageW(c, 0x30, (WPARAM)g_font, 0); return c;
}
static void openCfg(void) {
  if (g_cfg) { ShowWindow(g_cfg, 9); SetForegroundWindow(g_cfg); return; }
  HINSTANCE cc = LoadLibraryExW(u"comctl32.dll", NULL, 0); // современный вид кнопок, нужен только здесь
  void (*icc)(void) = cc ? GetProcAddress(cc, "InitCommonControls") : NULL; if (icc) icc();
  int d = GetDpiForSystem(); RECT r; r.left = r.top = 0; r.right = 380 * d / 96; r.bottom = 216 * d / 96;
  DWORD st = 0x80C80000; AdjustWindowRectExForDpi(&r, st, 0, 0, d);
  int w = r.right - r.left, h = r.bottom - r.top;
  static NONCLIENTMETRICSW nm; nm.cb = sizeof nm; SystemParametersInfoW(0x29, sizeof nm, &nm, 0); g_font = CreateFontIndirectW(&nm.message);
  g_cfg = CreateWindowExW(0, CLS, u"Раскладка", st, (GetSystemMetrics(0) - w) / 2, (GetSystemMetrics(1) - h) / 2, w, h, NULL, NULL, g_inst, (void *)1);
  ctl(u"STATIC", u"Клавиша:", 0x200, 0, 20, 20, 80, 32);
  ctl(u"BUTTON", u"", 0x10000, ID_KEY, 104, 20, 256, 32);
  ctl(u"STATIC", u"", 0, ID_NOTE, 20, 62, 340, 36);
  SendMessageW(ctl(u"BUTTON", u"После замены переключать язык ввода", 0x10003, ID_SWITCH, 20, 104, 340, 24), 0xF1, g_switch, 0);
  SendMessageW(ctl(u"BUTTON", u"Запускать вместе с Windows", 0x10003, ID_AUTORUN, 20, 132, 340, 24), 0xF1, autorun(), 0);
  ctl(u"BUTTON", u"Готово", 0x10001, ID_CLOSE, 260, 170, 100, 30);
  cfgRefresh(); ShowWindow(g_cfg, 5); SetForegroundWindow(g_cfg); SetFocus(GetDlgItem(g_cfg, ID_CLOSE));
}
static void menu(void) {
  POINT p; GetCursorPos(&p); HMENU m = CreatePopupMenu();
  AppendMenuW(m, g_enabled ? 8 : 0, ID_ENABLED, u"Включена"); AppendMenuW(m, 0, ID_SETTINGS, u"Настройки…");
  AppendMenuW(m, 0x800, 0, NULL); AppendMenuW(m, 0, ID_EXIT, u"Выход");
  SetForegroundWindow(g_main); TrackPopupMenu(m, 2, p.x, p.y, 0, g_main, NULL); DestroyMenu(m);
}
static void onHotkey(void) {
  HWND h; int f = detect(&h);
  if (f == F_EDIT) doEdit(h);
  else if (f == F_OTHER) doOther(h);
  else if (isMod(g_vk)) { // саму клавишу программа уже получила; для Alt повторяем, чтобы открылось меню
    if (g_vk >= 0xA4) { key(g_vk, 0); key(g_vk, 1); flush(); }
  } else { // не поле ввода — отдаём клавишу программе, будто нас нет
    UnregisterHotKey(g_main, 1); key(g_vk, 0); key(g_vk, 1); flush(); RegisterHotKey(g_main, 1, g_mods | 0x4000, g_vk);
  }
}
static LRESULT proc(HWND h, u32 m, WPARAM w, LPARAM l) {
  if (m == 0x02) { // WM_DESTROY
    if (h == g_cfg) { g_cfg = NULL; endCapture(); DeleteObject(g_font); SetProcessWorkingSetSize(GetCurrentProcess(), ~0ull, ~0ull); }
    else { unlisten(); restoreClip(); tray(2); PostQuitMessage(0); }
    return 0;
  }
  if (h == g_main && h) {
    if (m == 0x0312) { onHotkey(); return 0; }
    if (m == WM_TAP) { for (int i = 0; i < 20 && GetAsyncKeyState(g_vk) < 0; i++) nap(2); if (g_enabled && !g_capturing) onHotkey(); return 0; }
    if (m == 0x0113) { restoreClip(); return 0; }
    if (m == WM_VERSION) return VERSION;
    if (m == WM_OPENCFG) { openCfg(); return 0; }
    if (m == WM_TRAY) { if (l == 0x0202) openCfg(); else if (l == 0x0205) menu(); return 0; }
    if (m == g_taskbarMsg) { tray(0); return 0; }
  }
  if (m == 0x0111) switch (w & 0xFFFF) { // WM_COMMAND
    case ID_KEY: g_capturing = 1; g_lone = 0; unlisten(); cfgRefresh(); SetFocus(h); return 0;
    case ID_SWITCH: g_switch = (u32)SendMessageW((HWND)l, 0xF0, 0, 0); regSet(u"Switch", g_switch); return 0;
    case ID_AUTORUN: setAutorun((int)SendMessageW((HWND)l, 0xF0, 0, 0)); return 0;
    case ID_CLOSE: case 2: DestroyWindow(h); return 0;
    case ID_ENABLED: g_enabled = !g_enabled; applyHotkey(); tray(1); cfgRefresh(); return 0;
    case ID_SETTINGS: openCfg(); return 0;
    case ID_EXIT: if (g_cfg) DestroyWindow(g_cfg); DestroyWindow(g_main); return 0;
  }
  if (m == 0x0112 && (w & 0xFFF0) == 0xF100) return 0; // Alt не должен уводить окно в режим меню
  if (m == 0x06 && h == g_cfg && !(w & 0xFFFF)) endCapture(); // окно потеряло фокус
  return DefWindowProcW(h, m, w, l);
}

void start(void) {
  g_inst = GetModuleHandleW(NULL);
  CreateMutexW(NULL, 0, u"Local\\" NAME u"Once");
  if (GetLastError() == 183) {
    HWND o = FindWindowW(CLS, NAME u"Main"); u64 v = 0; if (!o) ExitProcess(0);
    if (!SendMessageTimeoutW(o, WM_VERSION, 0, 0, 2, 2000, &v) || v >= VERSION) { PostMessageW(o, WM_OPENCFG, 0, 0); ExitProcess(0); }
    PostMessageW(o, 0x0111, ID_EXIT, 0); // работает старая версия — просим её выйти и занимаем место
    for (int i = 0; i < 60 && FindWindowW(CLS, NAME u"Main"); i++) nap(50);
  }
  WNDCLASSEXW c; memset(&c, 0, sizeof c); c.cbSize = sizeof c; c.proc = proc; c.inst = g_inst; c.cls = CLS;
  c.icon = LoadIconW(g_inst, (WCHAR *)1); c.cursor = LoadCursorW(NULL, (WCHAR *)32512); c.brush = (HANDLE)16; // цвет диалога
  RegisterClassExW(&c);
  f_vscode = RegisterClipboardFormatW(u"Chromium Web Custom MIME Data Format"); f_vsLine = RegisterClipboardFormatW(u"VisualStudioEditorOperationsLineCutCopyClipboardTag");
  f_noMonitor = RegisterClipboardFormatW(u"ExcludeClipboardContentFromMonitorProcessing"); f_noHistory = RegisterClipboardFormatW(u"CanIncludeInClipboardHistory");
  f_noCloud = RegisterClipboardFormatW(u"CanUploadToCloudClipboard"); f_dataObj = RegisterClipboardFormatW(u"DataObject"); f_olePriv = RegisterClipboardFormatW(u"Ole Private Data");
  g_taskbarMsg = RegisterWindowMessageW(u"TaskbarCreated");
  u32 first = !regGet(u"Key", 0); g_vk = regGet(u"Key", VK_PAUSE); g_mods = regGet(u"Mods", 0); g_switch = regGet(u"Switch", 1);
  if (!regGet(u"AutorunSet", 0)) { // один раз: автозапуск и левый Alt; дальше решают настройки
    first = 1; g_vk = 0xA4; g_mods = 0; regSet(u"Mods", 0); setAutorun(1); regSet(u"AutorunSet", 1);
  }
  g_main = CreateWindowExW(0, CLS, NAME u"Main", 0, 0, 0, 0, 0, NULL, NULL, g_inst, NULL);
  applyHotkey(); tray(0);
  if (autorun()) setAutorun(1); // папку могли перенести — обновляем путь
  if (first) { regSet(u"Key", g_vk); openCfg(); } else if (!g_hotkeyOk) openCfg();
  SetProcessWorkingSetSize(GetCurrentProcess(), ~0ull, ~0ull); // код запуска больше не нужен в памяти
  MSG m;
  while (GetMessageW(&m, NULL, 0, 0) > 0) {
    if (g_capturing && (m.message == 0x100 || m.message == 0x104 || m.message == 0x101 || m.message == 0x105)) { capture((u32)m.wParam, m.lParam, m.message & 1); continue; }
    if (g_cfg && IsDialogMessageW(g_cfg, &m)) continue;
    TranslateMessage(&m); DispatchMessageW(&m);
  }
  ExitProcess(0);
}
