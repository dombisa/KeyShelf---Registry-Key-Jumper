/*
 * KeyShelf - закладки веток реестра: папки, комментарии, переход в regedit
 * (в т.ч. в отдельном окне regedit /m), добавление веток из .reg-файлов
 * через контекстное меню. Windows 7 - 10, x86 / x64. Чистый Win32 API.
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WINVER 0x0601
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <wchar.h>

/* Единый файл конфигурации keyshelf.cfg (настройки + закладки): вместо INI-API используем свои функции */
static DWORD CfgGetStr(const wchar_t *sec, const wchar_t *key, const wchar_t *def, wchar_t *buf, DWORD cap);
static UINT CfgGetInt(const wchar_t *sec, const wchar_t *key, int def);
static BOOL CfgSet(const wchar_t *sec, const wchar_t *key, const wchar_t *val);
#define GetPrivateProfileIntW(s, k, d, f) CfgGetInt((s), (k), (d))
#define GetPrivateProfileStringW(s, k, d, b, n, f) CfgGetStr((s), (k), (d), (b), (n))
#define WritePrivateProfileStringW(s, k, v, f) CfgSet((s), (k), (v))

#define APP_NAME   L"Key Shelf Reg Jumper"
#define APP_VER_STR L"0.5"
#define APP_VER    APP_VER_STR
#define CLS_MAIN   L"KeyShelfMainWnd"
#define CLS_DLG    L"KeyShelfRegDlg"
#define MUTEX_NAME L"KeyShelf_SingleInstance_Mutex"
#define SHELL_KEY  L"Software\\Classes\\SystemFileAssociations\\.reg\\shell\\KeyShelf"

/* ---- ID ---- */
enum {
  IDC_TREE = 100, IDC_NAME, IDC_PATH, IDC_COMMENT, IDC_JUMP, IDC_JUMPNEW, IDC_NEWWIN,
  IDM_NEWKEY = 200, IDM_NEWFOLDER, IDM_NEWSUBFOLDER, IDM_NEWROOTFOLDER, IDM_RENAME, IDM_DELETE, IDM_ADDREG, IDM_IMPORT, IDM_EXPORT, IDM_EXIT,
  IDM_OPT_NEWWIN = 210, IDM_OPT_ONTOP, IDM_OPT_SHELL, IDM_ABOUT = 220,
  IDM_JUMP = 230, IDM_JUMPNEW, IDM_COPYPATH, IDM_EXPRESTORE,
  IDD_ALL = 300, IDD_NONE, IDD_TOP, IDD_SUB, IDD_COMBO, IDD_LIST
};
enum {
  IDC_TAB = 110, IDC_SAVED, IDC_COUNT, IDC_X1, IDC_X2, IDC_X3,
  IDM_SAVE = 240, IDM_EXPBAT, IDM_OPENREG_N, IDM_OPENREG_W, IDM_CHECKALL, IDM_UNCHECKALL,
  IDM_REFRESH, IDM_OPENARCH, IDM_NOTEPAD, IDM_SHOWFILE, IDM_RESTORE,
  IDE_NOTE = 400, IDE_DATE, IDE_TAG, IDE_SEP, IDE_ONE, IDE_ARCH, IDE_OTHER, IDE_COMBO, IDE_SUB, IDE_DIR,
  IDE_BROWSE, IDE_PREVIEW, IDE_NO, IDE_NW, IDE_BOTH
};
#define WM_APP_CHECK        (WM_APP + 4)
#define WM_APP_SAVEDREFRESH (WM_APP + 5)
#define CLS_EXP  L"KeyShelfExpDlg"
#define CLS_BUSY L"KeyShelfBusy"
enum {
  IDC_SNAPLV = 120, IDC_DIFFLV, IDC_SNAPINFO,
  IDM_SNAPNEW = 260, IDM_SNAPCMP, IDM_SNAPDEL, IDM_SNAPEXCL, IDM_SNAPDIR, IDM_REPDIR, IDM_REPOPEN, IDM_LOGTOGGLE,
  IDS_NAME = 500, IDS_BOOK, IDS_HKLM, IDS_HKCU, IDS_HKU, IDS_MANUAL, IDS_EXCL, IDS_EDITEXCL
};
enum {
  IDC_WATCHLV = 130, IDC_WATCHINFO,
  IDM_TAKE = 290, IDM_WSTART, IDM_WSTOP, IDM_WCLEAR, IDM_WLOG, IDM_WDIR,
  IDM_EDIT_DEF = 310, IDM_EDIT_NP, IDM_EDIT_OTHER, IDM_OPT_CLEARTMP, IDM_OPT_PAUTO,
  IDM_PADD = 320, IDM_PDEL, IDM_PSTART, IDM_PLOG,
  IDC_PROTLV = 140, IDC_PROTLOG, IDE_FBAT = 420, IDE_FVBS
};
#define CLS_PICK L"KeyShelfPickDlg"
#define WM_APP_WATCH (WM_APP + 6)
#define WM_APP_PROT  (WM_APP + 7)
#define CLS_SNAP L"KeyShelfSnapDlg"
#define WM_APP_QUEUE    (WM_APP + 2)
#define WM_APP_JUMPFAIL (WM_APP + 3)
#define TIMER_SAVE 1

/* ---- данные ---- */
typedef struct { int folder; wchar_t *path; wchar_t *comment; } NodeData;

static HINSTANCE g_hInst;
static HWND g_hMain, g_hTree, g_hName, g_hPath, g_hComment, g_hBtnJump, g_hBtnJumpNew, g_hChkNew;
static HWND g_hLbl[3];
static HFONT g_font;
static HTREEITEM g_cur;
static BOOL g_loading, g_dirty, g_busyDlg;
static BOOL g_newWin = TRUE, g_onTop = FALSE;
static int g_imgFolder, g_imgKey;
static wchar_t g_exe[MAX_PATH], g_dataDir[MAX_PATH], g_dataFile[MAX_PATH], g_iniFile[MAX_PATH], g_logFile[MAX_PATH];
static HANDLE g_jumpMutex;
static HTREEITEM g_drag;
static BOOL g_dragging;
static wchar_t *g_queue[64];
static int g_qn;
static HWND g_hTab, g_hSaved, g_hCount, g_hBtnX[3];
static int g_tab, g_imgReg;
static wchar_t g_savedDir[MAX_PATH], g_batDir[MAX_PATH], g_pendingSelect[MAX_PATH + 8];
static HTREEITEM g_curS, g_dragS;
static HWND g_hSnapLV, g_hDiffLV, g_hSnapInfo, g_hWatchInfo, g_hWatchLV, g_hProtLV, g_hProtLog;
static BOOL g_clearTmp = TRUE, g_conProgress;
static int g_jumpRc;
static wchar_t g_tmpDir[MAX_PATH];
static void ConProgressHook(const wchar_t *t);
static wchar_t g_extraTarget[2048];
static CRITICAL_SECTION g_mergeCs, g_wcs;
static void WatchRefreshUI(void);
static void ProtRefreshUI(void);
static BOOL g_logOn = TRUE;
static void SnapRefreshUI(void);
static BOOL g_dragSaved;

/* ---- лог ---- */
static void Log(const wchar_t *fmt, ...)
{
  wchar_t buf[2048], line[2300];
  char u8[8000];
  va_list ap;
  SYSTEMTIME st;
  HANDLE h;
  DWORD w;
  if (!g_logFile[0] || !g_logOn) return;
  va_start(ap, fmt);
  _vsnwprintf(buf, 2047, fmt, ap);
  va_end(ap);
  buf[2047] = 0;
  GetLocalTime(&st);
  _snwprintf(line, 2299, L"%04d-%02d-%02d %02d:%02d:%02d  %ls\r\n", st.wYear, st.wMonth, st.wDay,
             st.wHour, st.wMinute, st.wSecond, buf);
  line[2299] = 0;
  WideCharToMultiByte(CP_UTF8, 0, line, -1, u8, sizeof u8, NULL, NULL);
  h = CreateFileW(g_logFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                  FILE_ATTRIBUTE_NORMAL, NULL);
  if (h != INVALID_HANDLE_VALUE) { WriteFile(h, u8, (DWORD)strlen(u8), &w, NULL); CloseHandle(h); }
}

/* ---- строки ---- */
static wchar_t *Dup(const wchar_t *s) { return _wcsdup(s ? s : L""); }
static void SetStr(wchar_t **d, const wchar_t *s) { wchar_t *n = Dup(s); free(*d); *d = n; }

static void Trim(wchar_t *s)
{
  size_t n = wcslen(s), i = 0;
  while (n > 0 && iswspace(s[n - 1])) s[--n] = 0;
  while (s[i] && iswspace(s[i])) i++;
  if (i) memmove(s, s + i, (wcslen(s + i) + 1) * sizeof(wchar_t));
}

typedef struct { wchar_t *p; size_t n, cap; } WBuf;
static void wb_addc(WBuf *b, wchar_t c)
{
  if (b->n + 2 > b->cap) {
    b->cap = b->cap ? b->cap * 2 : 4096;
    b->p = (wchar_t *)realloc(b->p, b->cap * sizeof(wchar_t));
  }
  b->p[b->n++] = c;
  b->p[b->n] = 0;
}
static void wb_adds(WBuf *b, const wchar_t *s) { while (*s) wb_addc(b, *s++); }
static void wb_esc(WBuf *b, const wchar_t *s)
{
  for (; s && *s; s++) {
    switch (*s) {
      case L'\\': wb_adds(b, L"\\\\"); break;
      case L'|':  wb_adds(b, L"\\p"); break;
      case L'\n': wb_adds(b, L"\\n"); break;
      case L'\r': break;
      default:    wb_addc(b, *s);
    }
  }
}
static wchar_t *Unesc(const wchar_t *s, size_t len)
{
  wchar_t *o = (wchar_t *)malloc((len * 2 + 2) * sizeof(wchar_t));
  size_t i, n = 0;
  for (i = 0; i < len; i++) {
    if (s[i] == L'\\' && i + 1 < len) {
      i++;
      if (s[i] == L'p') o[n++] = L'|';
      else if (s[i] == L'n') { o[n++] = L'\r'; o[n++] = L'\n'; }
      else o[n++] = s[i];
    } else o[n++] = s[i];
  }
  o[n] = 0;
  return o;
}

/* ---- файлы ---- */
static BYTE *ReadAllLimit(const wchar_t *file, DWORD *len, DWORD limit)
{
  HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  DWORD sz, rd = 0;
  BYTE *b;
  if (h == INVALID_HANDLE_VALUE) return NULL;
  sz = GetFileSize(h, NULL);
  if (sz == INVALID_FILE_SIZE) { CloseHandle(h); return NULL; }
  if (sz > limit) sz = limit;
  b = (BYTE *)malloc(sz + 4);
  if (!ReadFile(h, b, sz, &rd, NULL)) { free(b); CloseHandle(h); return NULL; }
  CloseHandle(h);
  b[rd] = b[rd + 1] = b[rd + 2] = b[rd + 3] = 0;
  *len = rd;
  return b;
}

static BYTE *ReadAll(const wchar_t *file, DWORD *len) { return ReadAllLimit(file, len, 200u * 1024u * 1024u); }

static wchar_t *Utf8ToWide(const BYTE *b, DWORD len)
{
  int n;
  wchar_t *w;
  if (len >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) { b += 3; len -= 3; }
  n = MultiByteToWideChar(CP_UTF8, 0, (const char *)b, (int)len, NULL, 0);
  w = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
  if (n) MultiByteToWideChar(CP_UTF8, 0, (const char *)b, (int)len, w, n);
  w[n] = 0;
  return w;
}

static BOOL WriteUtf8Atomic(const wchar_t *file, const wchar_t *text)
{
  wchar_t tmp[MAX_PATH + 8];
  int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
  char *u = (char *)malloc(n + 1);
  HANDLE h;
  DWORD w = 0;
  BOOL ok;
  WideCharToMultiByte(CP_UTF8, 0, text, -1, u, n, NULL, NULL);
  _snwprintf(tmp, MAX_PATH + 7, L"%ls.tmp", file);
  h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) { free(u); return FALSE; }
  ok = WriteFile(h, "\xEF\xBB\xBF", 3, &w, NULL) && WriteFile(h, u, (DWORD)(n - 1), &w, NULL);
  CloseHandle(h);
  free(u);
  if (!ok) return FALSE;
  return MoveFileExW(tmp, file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

/* ---- нормализация пути ветки ---- */
static const struct { const wchar_t *abbr, *full; } HIVES[] = {
  { L"HKEY_LOCAL_MACHINE", L"HKEY_LOCAL_MACHINE" }, { L"HKEY_CURRENT_USER", L"HKEY_CURRENT_USER" },
  { L"HKEY_CLASSES_ROOT", L"HKEY_CLASSES_ROOT" },   { L"HKEY_USERS", L"HKEY_USERS" },
  { L"HKEY_CURRENT_CONFIG", L"HKEY_CURRENT_CONFIG" },
  { L"HKLM", L"HKEY_LOCAL_MACHINE" }, { L"HKCU", L"HKEY_CURRENT_USER" }, { L"HKCR", L"HKEY_CLASSES_ROOT" },
  { L"HKU", L"HKEY_USERS" },          { L"HKCC", L"HKEY_CURRENT_CONFIG" }
};

static BOOL MatchHiveAt(const wchar_t *s, const wchar_t **full, int *len)
{
  size_t i;
  for (i = 0; i < sizeof HIVES / sizeof HIVES[0]; i++) {
    size_t l = wcslen(HIVES[i].abbr);
    if (_wcsnicmp(s, HIVES[i].abbr, l) == 0) {
      wchar_t c = s[l];
      if (c == 0 || c == L'\\' || c == L']' || c == L'"' || c == L' ' || c == L'\r' || c == L'\n') {
        *full = HIVES[i].full; *len = (int)l; return TRUE;
      }
    }
  }
  return FALSE;
}

/* Находит в тексте ветку реестра и возвращает её в виде HKEY_...\... */
static BOOL NormalizeKey(const wchar_t *in, wchar_t *out, size_t cap)
{
  size_t i, L;
  if (!in || !out || cap < 32) return FALSE;
  L = wcslen(in);
  for (i = 0; i < L; i++) {
    const wchar_t *full; int hl;
    if (i > 0 && (iswalnum(in[i - 1]) || in[i - 1] == L'_')) continue;
    if (MatchHiveAt(in + i, &full, &hl)) {
      wchar_t tmp[4096];
      size_t o = 0;
      const wchar_t *r = in + i + hl, *q;
      for (q = full; *q && o < 4000; q++) tmp[o++] = *q;
      if (*r != L'\\') r = L"";
      while (*r && *r != L']' && *r != L'"' && *r != L'\r' && *r != L'\n' && o < 4000) {
        if (*r == L'\\' && o > 0 && tmp[o - 1] == L'\\') { r++; continue; }
        tmp[o++] = *r++;
      }
      while (o > 0 && (tmp[o - 1] == L' ' || tmp[o - 1] == L'\\' || tmp[o - 1] == L'\t')) o--;
      tmp[o] = 0;
      wcsncpy(out, tmp, cap - 1);
      out[cap - 1] = 0;
      return TRUE;
    }
  }
  return FALSE;
}

static BOOL IsAncestorOf(const wchar_t *a, const wchar_t *b)
{
  size_t la = wcslen(a);
  return _wcsnicmp(a, b, la) == 0 && b[la] == L'\\';
}

/* ---- дерево ---- */
static NodeData *GetNode(HTREEITEM it)
{
  TVITEMW tv;
  if (!it) return NULL;
  memset(&tv, 0, sizeof tv);
  tv.mask = TVIF_PARAM;
  tv.hItem = it;
  if (!TreeView_GetItem(g_hTree, &tv)) return NULL;
  return (NodeData *)tv.lParam;
}

static void GetItemTextW2(HTREEITEM it, wchar_t *buf, int n)
{
  TVITEMW tv;
  memset(&tv, 0, sizeof tv);
  buf[0] = 0;
  tv.mask = TVIF_TEXT;
  tv.hItem = it;
  tv.pszText = buf;
  tv.cchTextMax = n;
  TreeView_GetItem(g_hTree, &tv);
}

static void SetItemTextW2(HTREEITEM it, const wchar_t *text)
{
  TVITEMW tv;
  memset(&tv, 0, sizeof tv);
  tv.mask = TVIF_TEXT;
  tv.hItem = it;
  tv.pszText = (LPWSTR)text;
  TreeView_SetItem(g_hTree, &tv);
}

static HTREEITEM FirstChild(HTREEITEM parent)
{
  if (parent == NULL || parent == TVI_ROOT) return TreeView_GetRoot(g_hTree);
  return TreeView_GetChild(g_hTree, parent);
}

static HTREEITEM InsertNode(HTREEITEM parent, HTREEITEM after, const wchar_t *name, BOOL folder,
                            const wchar_t *path, const wchar_t *comment)
{
  TVINSERTSTRUCTW is;
  NodeData *nd = (NodeData *)calloc(1, sizeof *nd);
  nd->folder = folder;
  nd->path = Dup(path);
  nd->comment = Dup(comment);
  memset(&is, 0, sizeof is);
  is.hParent = parent ? parent : TVI_ROOT;
  is.hInsertAfter = after ? after : TVI_LAST;
  is.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
  is.item.pszText = (LPWSTR)name;
  is.item.lParam = (LPARAM)nd;
  is.item.iImage = is.item.iSelectedImage = folder ? g_imgFolder : g_imgKey;
  return TreeView_InsertItem(g_hTree, &is);
}

static void ExpandAll(HTREEITEM parent)
{
  HTREEITEM it;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (nd && nd->folder) { ExpandAll(it); TreeView_Expand(g_hTree, it, TVE_EXPAND); }
  }
}

static HTREEITEM CopySub(HTREEITEM src, HTREEITEM parent, HTREEITEM after)
{
  NodeData *nd = GetNode(src);
  wchar_t name[300];
  HTREEITEM n, c;
  GetItemTextW2(src, name, 300);
  n = InsertNode(parent, after, name, nd->folder, nd->path, nd->comment);
  for (c = TreeView_GetChild(g_hTree, src); c; c = TreeView_GetNextSibling(g_hTree, c)) CopySub(c, n, TVI_LAST);
  if (TreeView_GetItemState(g_hTree, src, TVIS_EXPANDED) & TVIS_EXPANDED) TreeView_Expand(g_hTree, n, TVE_EXPAND);
  return n;
}

static BOOL IsDescendant(HTREEITEM item, HTREEITEM anc)
{
  while (item) {
    if (item == anc) return TRUE;
    item = TreeView_GetParent(g_hTree, item);
  }
  return FALSE;
}

/* ---- сохранение / загрузка списка ---- */
static void MarkDirty(void)
{
  g_dirty = TRUE;
  SetTimer(g_hMain, TIMER_SAVE, 1500, NULL);
}

static void CommitEdits(void)
{
  NodeData *nd;
  wchar_t *name, *cm, old[300];
  if (!g_cur || g_tab != 0) return;
  nd = GetNode(g_cur);
  if (!nd) return;
  name = (wchar_t *)malloc((GetWindowTextLengthW(g_hName) + 2) * sizeof(wchar_t));
  GetWindowTextW(g_hName, name, GetWindowTextLengthW(g_hName) + 1);
  Trim(name);
  if (name[0]) {
    GetItemTextW2(g_cur, old, 300);
    if (wcscmp(old, name) != 0) SetItemTextW2(g_cur, name);
  }
  free(name);
  cm = (wchar_t *)malloc((GetWindowTextLengthW(g_hComment) + 2) * sizeof(wchar_t));
  GetWindowTextW(g_hComment, cm, GetWindowTextLengthW(g_hComment) + 1);
  SetStr(&nd->comment, cm);
  free(cm);
  if (!nd->folder) {
    wchar_t *p = (wchar_t *)malloc((GetWindowTextLengthW(g_hPath) + 2) * sizeof(wchar_t));
    wchar_t norm[2048];
    GetWindowTextW(g_hPath, p, GetWindowTextLengthW(g_hPath) + 1);
    if (NormalizeKey(p, norm, 2048)) SetStr(&nd->path, norm);
    else { Trim(p); SetStr(&nd->path, p); }
    free(p);
  }
}

static void SaveRec(WBuf *b, HTREEITEM parent, int depth)
{
  HTREEITEM it;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    wchar_t name[300], num[16];
    if (!nd) continue;
    GetItemTextW2(it, name, 300);
    wb_addc(b, nd->folder ? L'F' : L'K');
    wb_addc(b, L'|');
    _snwprintf(num, 15, L"%d", depth);
    wb_adds(b, num);
    wb_addc(b, L'|');
    wb_esc(b, name);
    wb_addc(b, L'|');
    wb_esc(b, nd->path);
    wb_addc(b, L'|');
    wb_esc(b, nd->comment);
    wb_adds(b, L"\r\n");
    if (nd->folder) SaveRec(b, it, depth + 1);
  }
}

static BOOL SaveTo(const wchar_t *file)
{
  WBuf b = { 0 };
  BOOL ok;
  wb_adds(&b, L"KEYSHELF|1\r\n");
  SaveRec(&b, TVI_ROOT, 0);
  ok = WriteUtf8Atomic(file, b.p);
  free(b.p);
  return ok;
}

/* ---- единый файл конфигурации: настройки и закладки в одном файле ---- */
typedef struct { wchar_t *sec, *key, *val; } CfgItem;
static wchar_t g_cfgFile[MAX_PATH];
static CfgItem *g_cfgItems;
static int g_ncfg, g_capcfg;
static wchar_t *g_cfgBook;
static BOOL g_cfgHasBook, g_migrated;

static CfgItem *CfgFind(const wchar_t *sec, const wchar_t *key)
{
  int i;
  for (i = 0; i < g_ncfg; i++) if (!_wcsicmp(g_cfgItems[i].sec, sec) && !_wcsicmp(g_cfgItems[i].key, key)) return &g_cfgItems[i];
  return NULL;
}

static DWORD CfgGetStr(const wchar_t *sec, const wchar_t *key, const wchar_t *def, wchar_t *buf, DWORD cap)
{
  CfgItem *it = CfgFind(sec, key);
  const wchar_t *v = it ? it->val : def;
  wcsncpy(buf, v ? v : L"", cap - 1);
  buf[cap - 1] = 0;
  return (DWORD)wcslen(buf);
}

static UINT CfgGetInt(const wchar_t *sec, const wchar_t *key, int def)
{
  CfgItem *it = CfgFind(sec, key);
  return it ? (UINT)_wtoi(it->val) : (UINT)def;
}

static BOOL CfgSet(const wchar_t *sec, const wchar_t *key, const wchar_t *val)
{
  CfgItem *it = CfgFind(sec, key);
  if (it) {
    if (wcscmp(it->val, val) == 0) return TRUE;
    free(it->val);
    it->val = Dup(val);
  } else {
    if (g_ncfg == g_capcfg) { g_capcfg = g_capcfg ? g_capcfg * 2 : 32; g_cfgItems = (CfgItem *)realloc(g_cfgItems, g_capcfg * sizeof(CfgItem)); }
    g_cfgItems[g_ncfg].sec = Dup(sec);
    g_cfgItems[g_ncfg].key = Dup(key);
    g_cfgItems[g_ncfg].val = Dup(val);
    g_ncfg++;
  }
  if (g_hMain) MarkDirty();
  return TRUE;
}

/* перенос настроек и закладок из старых файлов keyshelf.ini и keyshelf.ksl */
static void MigrateLegacy(void)
{
  static const wchar_t *kv[][2] = {
    { L"Options", L"NewWindow" }, { L"Options", L"AlwaysOnTop" }, { L"Options", L"LogEnabled" },
    { L"Window", L"X" }, { L"Window", L"Y" }, { L"Window", L"W" }, { L"Window", L"H" },
    { L"Paths", L"SaveDir" }, { L"Paths", L"BatDir" }, { L"Regedit", L"RootName" }
  };
  size_t i;
  DWORD len;
  BYTE *raw;
  if (GetFileAttributesW(g_iniFile) != INVALID_FILE_ATTRIBUTES) {
    for (i = 0; i < sizeof kv / sizeof kv[0]; i++) {
      wchar_t buf[MAX_PATH + 8];
      (GetPrivateProfileStringW)(kv[i][0], kv[i][1], L"\x01", buf, MAX_PATH, g_iniFile);
      if (buf[0] != 1) CfgSet(kv[i][0], kv[i][1], buf);
    }
    g_migrated = TRUE;
  }
  raw = ReadAll(g_dataFile, &len);
  if (raw) {
    g_cfgBook = Utf8ToWide(raw, len);
    free(raw);
    g_cfgHasBook = TRUE;
    g_migrated = TRUE;
  }
}

static void FinishMigration(void)
{
  wchar_t bak[MAX_PATH + 8];
  if (!g_migrated) return;
  _snwprintf(bak, MAX_PATH + 7, L"%ls.bak", g_dataFile);
  MoveFileExW(g_dataFile, bak, MOVEFILE_REPLACE_EXISTING);
  _snwprintf(bak, MAX_PATH + 7, L"%ls.bak", g_iniFile);
  MoveFileExW(g_iniFile, bak, MOVEFILE_REPLACE_EXISTING);
  Log(L"Настройки и закладки перенесены в %ls (старые файлы переименованы в .bak)", g_cfgFile);
  g_migrated = FALSE;
}

static void LoadConfig(void)
{
  DWORD len;
  BYTE *raw = ReadAll(g_cfgFile, &len);
  wchar_t *txt, *p, sec[64] = L"";
  BOOL inBook = FALSE;
  WBuf book = { 0 };
  if (!raw) { MigrateLegacy(); return; }
  txt = Utf8ToWide(raw, len);
  free(raw);
  p = txt;
  while (*p) {
    wchar_t *eol = p;
    while (*eol && *eol != L'\n') eol++;
    {
      const wchar_t *q = p;
      while (q < eol && (*q == L' ' || *q == L'\t')) q++;
      if (q < eol && *q == L'[') {
        const wchar_t *e = wcschr(q, L']');
        if (e && e < eol) {
          size_t l = (size_t)(e - q - 1);
          wchar_t name[64];
          if (l > 63) l = 63;
          wcsncpy(name, q + 1, l); name[l] = 0;
          if (!_wcsicmp(name, L"Bookmarks")) { inBook = TRUE; g_cfgHasBook = TRUE; }
          else { inBook = FALSE; wcsncpy(sec, name, 63); sec[63] = 0; }
        }
      } else if (inBook) {
        const wchar_t *c;
        for (c = p; c < eol; c++) wb_addc(&book, *c);
        wb_addc(&book, L'\n');
      } else if (q < eol && *q != L';' && *q != L'#') {
        wchar_t line[2300], *eq;
        size_t l = (size_t)(eol - q);
        if (l > 2290) l = 2290;
        wcsncpy(line, q, l); line[l] = 0;
        eq = wcschr(line, L'=');
        if (eq) {
          *eq = 0;
          Trim(line);
          Trim(eq + 1);
          if (line[0]) CfgSet(sec, line, eq + 1);
        }
      }
    }
    p = *eol ? eol + 1 : eol;
  }
  free(txt);
  g_cfgBook = book.p;
}

static BOOL SaveConfigWith(const wchar_t *bookRaw, BOOL writeBook)
{
  WBuf b = { 0 };
  int i, j;
  BOOL ok;
  wb_adds(&b, L"; Key Shelf Reg Jumper: конфигурация. Настройки и закладки хранятся в одном файле.\r\n");
  wb_adds(&b, L"; Править вручную можно только при закрытой программе. Раздел [Bookmarks] - список закладок.\r\n");
  for (i = 0; i < g_ncfg; i++) {
    BOOL seen = FALSE;
    for (j = 0; j < i; j++) if (!_wcsicmp(g_cfgItems[j].sec, g_cfgItems[i].sec)) { seen = TRUE; break; }
    if (seen) continue;
    wb_adds(&b, L"\r\n[");
    wb_adds(&b, g_cfgItems[i].sec);
    wb_adds(&b, L"]\r\n");
    for (j = i; j < g_ncfg; j++) {
      if (_wcsicmp(g_cfgItems[j].sec, g_cfgItems[i].sec) != 0) continue;
      wb_adds(&b, g_cfgItems[j].key);
      wb_addc(&b, L'=');
      wb_adds(&b, g_cfgItems[j].val);
      wb_adds(&b, L"\r\n");
    }
  }
  if (writeBook) {
    wb_adds(&b, L"\r\n[Bookmarks]\r\n");
    if (bookRaw) { const wchar_t *q; for (q = bookRaw; *q; q++) { if (*q == L'\r') continue; if (*q == L'\n') wb_adds(&b, L"\r\n"); else wb_addc(&b, *q); } }
    else SaveRec(&b, TVI_ROOT, 0);
  }
  ok = WriteUtf8Atomic(g_cfgFile, b.p);
  free(b.p);
  return ok;
}

static BOOL SaveConfig(void) { return SaveConfigWith(NULL, TRUE); }

/* удалить целиком раздел настроек */
static void CfgDeleteSection(const wchar_t *sec)
{
  int i, n = 0;
  for (i = 0; i < g_ncfg; i++) {
    if (!_wcsicmp(g_cfgItems[i].sec, sec)) { free(g_cfgItems[i].sec); free(g_cfgItems[i].key); free(g_cfgItems[i].val); }
    else g_cfgItems[n++] = g_cfgItems[i];
  }
  g_ncfg = n;
}

static void SaveAll(void)
{
  CommitEdits();
  if (SaveConfig()) g_dirty = FALSE;
  else Log(L"ОШИБКА: не удалось записать %ls (err %lu)", g_cfgFile, GetLastError());
}

static void LoadFromText(wchar_t *txt, HTREEITEM base)
{
  wchar_t *p;
  HTREEITEM stack[70];
  int maxd = 0;
  stack[0] = base ? base : TVI_ROOT;
  p = txt;
  while (*p) {
    wchar_t *eol = p, *f[5];
    int nf = 0, d, i;
    wchar_t *start = p;
    size_t flen[5];
    while (*eol && *eol != L'\n') eol++;
    {
      wchar_t *q = start, *fs = start;
      for (i = 0; i < 5; i++) { f[i] = NULL; flen[i] = 0; }
      for (; q <= eol; q++) {
        if (q == eol || (*q == L'|' && nf < 4)) {
          size_t l = (size_t)(q - fs);
          if (l && fs[l - 1] == L'\r') l--;
          f[nf] = fs; flen[nf] = l; nf++;
          fs = q + 1;
          if (q == eol) break;
        }
      }
    }
    if (nf >= 3 && flen[0] == 1 && (f[0][0] == L'F' || f[0][0] == L'K')) {
      wchar_t dn[16], *name, *path, *cm;
      HTREEITEM it;
      BOOL folder = (f[0][0] == L'F');
      size_t dl = flen[1] < 15 ? flen[1] : 15;
      wcsncpy(dn, f[1], dl); dn[dl] = 0;
      d = _wtoi(dn);
      if (d < 0) d = 0;
      if (d > maxd) d = maxd;
      if (d > 62) d = 62;
      name = Unesc(f[2], flen[2]);
      path = nf > 3 ? Unesc(f[3], flen[3]) : Dup(L"");
      cm = nf > 4 ? Unesc(f[4], flen[4]) : Dup(L"");
      it = InsertNode(stack[d], TVI_LAST, name, folder, path, cm);
      free(name); free(path); free(cm);
      if (folder) { stack[d + 1] = it; maxd = d + 1; } else maxd = d;
    }
    p = *eol ? eol + 1 : eol;
  }
}

static BOOL LoadFrom(const wchar_t *file, HTREEITEM base)
{
  DWORD len;
  BYTE *raw = ReadAll(file, &len);
  wchar_t *txt;
  if (!raw) return FALSE;
  txt = Utf8ToWide(raw, len);
  free(raw);
  LoadFromText(txt, base);
  free(txt);
  return TRUE;
}

/* ---- интерфейс: показ выбранного ---- */
static void ShowNode(HTREEITEM it)
{
  NodeData *nd = GetNode(it);
  wchar_t name[300];
  if (g_tab != 0) return;
  g_loading = TRUE;
  if (!nd) {
    SetWindowTextW(g_hName, L""); SetWindowTextW(g_hPath, L""); SetWindowTextW(g_hComment, L"");
    EnableWindow(g_hName, FALSE); EnableWindow(g_hPath, FALSE); EnableWindow(g_hComment, FALSE);
    EnableWindow(g_hBtnJump, FALSE); EnableWindow(g_hBtnJumpNew, FALSE);
  } else {
    GetItemTextW2(it, name, 300);
    SetWindowTextW(g_hName, name);
    SetWindowTextW(g_hPath, nd->folder ? L"" : nd->path);
    SetWindowTextW(g_hComment, nd->comment);
    EnableWindow(g_hName, TRUE);
    EnableWindow(g_hPath, !nd->folder);
    EnableWindow(g_hComment, TRUE);
    EnableWindow(g_hBtnJump, !nd->folder);
    EnableWindow(g_hBtnJumpNew, !nd->folder);
  }
  EnableWindow(g_hBtnX[0], nd != NULL);
  EnableWindow(g_hBtnX[1], nd != NULL);
  EnableWindow(g_hBtnX[2], TRUE);
  g_loading = FALSE;
}

/* ---- regedit ---- */
static BOOL CALLBACK EnumCnt(HWND h, LPARAM lp)
{
  wchar_t cls[64];
  GetClassNameW(h, cls, 64);
  if (wcscmp(cls, L"RegEdit_RegEdit") == 0) (*(int *)lp)++;
  return TRUE;
}
static BOOL CALLBACK EnumClose(HWND h, LPARAM lp)
{
  wchar_t cls[64];
  (void)lp;
  GetClassNameW(h, cls, 64);
  if (wcscmp(cls, L"RegEdit_RegEdit") == 0) PostMessageW(h, WM_CLOSE, 0, 0);
  return TRUE;
}
static int CountRegedit(void) { int n = 0; EnumWindows(EnumCnt, (LPARAM)&n); return n; }

static BOOL WriteLastKey(const wchar_t *path)
{
  HKEY k;
  wchar_t root[128] = L"", old[2048] = L"", full[4200];
  DWORD sz = sizeof old - 4, type = 0;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit", 0, NULL, 0,
                      KEY_READ | KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS)
    return FALSE;
  GetPrivateProfileStringW(L"Regedit", L"RootName", L"", root, 128, g_iniFile);
  if (!root[0]) {
    if (RegQueryValueExW(k, L"LastKey", NULL, &type, (BYTE *)old, &sz) == ERROR_SUCCESS && type == REG_SZ) {
      wchar_t *bs = wcschr(old, L'\\');
      if (bs) { *bs = 0; if (_wcsnicmp(old, L"HKEY_", 5) != 0 && wcslen(old) < 100) wcscpy(root, old); }
    }
  }
  if (!root[0]) wcscpy(root, L"Computer");
  _snwprintf(full, 4199, L"%ls\\%ls", root, path);
  full[4199] = 0;
  RegSetValueExW(k, L"LastKey", 0, REG_SZ, (const BYTE *)full, (DWORD)((wcslen(full) + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
  Log(L"LastKey = %ls", full);
  return TRUE;
}

typedef struct { wchar_t path[2048]; BOOL newWin; } JumpReq;

static DWORD WINAPI JumpThread(LPVOID param)
{
  JumpReq *r = (JumpReq *)param;
  wchar_t regedit[MAX_PATH];
  int n0, i;
  BOOL newWin = r->newWin;
  HINSTANCE h;
  g_jumpRc = 0;
  WaitForSingleObject(g_jumpMutex, INFINITE);
  GetWindowsDirectoryW(regedit, MAX_PATH);
  wcscat(regedit, L"\\regedit.exe");
  n0 = CountRegedit();
  Log(L"Переход: %ls (режим %ls, открытых regedit: %d)", r->path, newWin ? L"/m" : L"обычный", n0);
  if (!newWin && n0 > 0) {
    EnumWindows(EnumClose, 0);
    for (i = 0; i < 25 && CountRegedit() > 0; i++) Sleep(100);
    n0 = CountRegedit();
    if (n0 > 0) { newWin = TRUE; Log(L"Старый regedit не закрылся (скорее всего запущен от админа) - открываю с /m"); }
  }
  if (!WriteLastKey(r->path)) {
    Log(L"ОШИБКА: не удалось записать LastKey");
    g_jumpRc = 1;
    PostMessageW(g_hMain, WM_APP_JUMPFAIL, 1, 0);
  } else {
    h = ShellExecuteW(NULL, L"open", regedit, newWin ? L"/m" : NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)h <= 32) {
      Log(L"ОШИБКА ShellExecute: код %d", (int)(INT_PTR)h);
      g_jumpRc = 2;
      PostMessageW(g_hMain, WM_APP_JUMPFAIL, 2, (LPARAM)(INT_PTR)h);
    } else {
      for (i = 0; i < 150; i++) { Sleep(100); if (CountRegedit() > n0) break; }
      Log(L"regedit: окон было %d, стало %d", n0, CountRegedit());
      Sleep(1000); /* дать regedit прочитать LastKey, прежде чем следующий переход его перезапишет */
    }
  }
  ReleaseMutex(g_jumpMutex);
  free(r);
  return 0;
}

static void DoJump(const wchar_t *rawpath, BOOL newWin)
{
  JumpReq *r = (JumpReq *)calloc(1, sizeof *r);
  HANDLE t;
  if (!NormalizeKey(rawpath, r->path, 2048)) {
    free(r);
    MessageBoxW(g_hMain, L"Не удалось распознать ветку реестра.\n\nПуть должен начинаться с HKEY_LOCAL_MACHINE, "
                L"HKEY_CURRENT_USER, HKEY_CLASSES_ROOT, HKEY_USERS, HKEY_CURRENT_CONFIG (или HKLM, HKCU, HKCR, HKU, HKCC).",
                APP_NAME, MB_ICONWARNING);
    return;
  }
  r->newWin = newWin;
  t = CreateThread(NULL, 0, JumpThread, r, 0, NULL);
  if (t) CloseHandle(t); else free(r);
}

static void ActJump(BOOL forceNew)
{
  NodeData *nd;
  CommitEdits();
  nd = GetNode(g_cur);
  if (!nd || nd->folder) return;
  DoJump(nd->path, forceNew ? TRUE : g_newWin);
}

static void AddRegFile(const wchar_t *file);

/* ---- действия над деревом ---- */
static void GetInsertTarget(HTREEITEM *parent, HTREEITEM *after)
{
  NodeData *nd = GetNode(g_cur);
  *after = TVI_LAST;
  if (!nd) { *parent = TVI_ROOT; return; }
  if (nd->folder) { *parent = g_cur; return; }
  *parent = TreeView_GetParent(g_hTree, g_cur);
  if (!*parent) *parent = TVI_ROOT;
  *after = g_cur;
}

static BOOL GetClipboardKey(wchar_t *out, size_t cap)
{
  BOOL ok = FALSE;
  HANDLE h;
  if (!OpenClipboard(g_hMain)) return FALSE;
  h = GetClipboardData(CF_UNICODETEXT);
  if (h) {
    wchar_t *p = (wchar_t *)GlobalLock(h);
    if (p) { ok = NormalizeKey(p, out, cap); GlobalUnlock(h); }
  }
  CloseClipboard();
  return ok;
}

static void ActNewKey(void)
{
  HTREEITEM parent, after, it;
  wchar_t path[2048] = L"", name[300] = L"Новая ветка";
  CommitEdits();
  GetInsertTarget(&parent, &after);
  if (GetClipboardKey(path, 2048)) {
    wchar_t *sl = wcsrchr(path, L'\\');
    wcsncpy(name, sl ? sl + 1 : path, 255);
    name[255] = 0;
  }
  it = InsertNode(parent, after, name, FALSE, path, L"");
  if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
  TreeView_SelectItem(g_hTree, it);
  MarkDirty();
  if (path[0]) { SetFocus(g_hComment); } else { SetFocus(g_hPath); }
}

/* mode: 0 - на том же уровне, что выбранный элемент; 1 - внутри выбранной папки; 2 - в корне списка */
static void ActNewFolder(int mode)
{
  HTREEITEM parent = TVI_ROOT, after = TVI_LAST, it, p;
  NodeData *nd;
  CommitEdits();
  nd = GetNode(g_cur);
  if (mode == 2 || !nd) { parent = TVI_ROOT; after = TVI_LAST; }
  else if (mode == 1 && nd->folder) { parent = g_cur; after = TVI_LAST; }
  else {
    p = TreeView_GetParent(g_hTree, g_cur);
    parent = p ? p : TVI_ROOT;
    after = g_cur;
  }
  it = InsertNode(parent, after, L"Новая папка", TRUE, L"", L"");
  if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
  TreeView_SelectItem(g_hTree, it);
  MarkDirty();
  SetFocus(g_hTree);
  TreeView_EditLabel(g_hTree, it);
}

static void ActRename(void)
{
  if (!g_cur) return;
  CommitEdits();
  SetFocus(g_hTree);
  TreeView_EditLabel(g_hTree, g_cur);
}

static void ActDelete(void)
{
  HTREEITEM it = g_cur;
  NodeData *nd = GetNode(it);
  wchar_t name[300], msg[700];
  if (!nd) return;
  GetItemTextW2(it, name, 300);
  if (nd->folder && TreeView_GetChild(g_hTree, it))
    _snwprintf(msg, 699, L"Удалить папку «%ls» вместе со всем содержимым?", name);
  else
    _snwprintf(msg, 699, L"Удалить «%ls»?", name);
  msg[699] = 0;
  if (MessageBoxW(g_hMain, msg, APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  g_cur = NULL;
  TreeView_DeleteItem(g_hTree, it);
  if (!TreeView_GetSelection(g_hTree)) ShowNode(NULL);
  MarkDirty();
}

static void ActCopyPath(void)
{
  NodeData *nd;
  HGLOBAL g;
  wchar_t *p;
  size_t n;
  CommitEdits();
  nd = GetNode(g_cur);
  if (!nd || nd->folder || !nd->path[0]) return;
  n = (wcslen(nd->path) + 1) * sizeof(wchar_t);
  g = GlobalAlloc(GMEM_MOVEABLE, n);
  if (!g) return;
  p = (wchar_t *)GlobalLock(g);
  memcpy(p, nd->path, n);
  GlobalUnlock(g);
  if (OpenClipboard(g_hMain)) { EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); }
  else GlobalFree(g);
}

static void ActAddReg(void)
{
  OPENFILENAMEW o;
  wchar_t f[MAX_PATH] = L"";
  memset(&o, 0, sizeof o);
  o.lStructSize = sizeof o; o.hwndOwner = g_hMain;
  o.lpstrFilter = L"Файлы реестра (*.reg)\0*.reg\0Все файлы\0*.*\0";
  o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"reg";
  o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (!GetOpenFileNameW(&o)) return;
  AddRegFile(f);
}

static void ActExport(void)
{
  OPENFILENAMEW o;
  wchar_t f[MAX_PATH] = L"KeyShelf.ksl";
  memset(&o, 0, sizeof o);
  o.lStructSize = sizeof o; o.hwndOwner = g_hMain;
  o.lpstrFilter = L"Списки KeyShelf (*.ksl)\0*.ksl\0Все файлы\0*.*\0";
  o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"ksl";
  o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
  if (!GetSaveFileNameW(&o)) return;
  CommitEdits();
  if (!SaveTo(f)) MessageBoxW(g_hMain, L"Не удалось записать файл.", APP_NAME, MB_ICONERROR);
}

static void ActImport(void)
{
  OPENFILENAMEW o;
  wchar_t f[MAX_PATH] = L"", title[300];
  HTREEITEM folder;
  memset(&o, 0, sizeof o);
  o.lStructSize = sizeof o; o.hwndOwner = g_hMain;
  o.lpstrFilter = L"Списки KeyShelf (*.ksl)\0*.ksl\0Все файлы\0*.*\0";
  o.lpstrFile = f; o.nMaxFile = MAX_PATH;
  o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
  if (!GetOpenFileNameW(&o)) return;
  CommitEdits();
  _snwprintf(title, 299, L"Импорт: %ls", PathFindFileNameW(f));
  title[299] = 0;
  folder = InsertNode(TVI_ROOT, TVI_LAST, title, TRUE, L"", L"Импортировано из файла");
  if (!LoadFrom(f, folder)) {
    TreeView_DeleteItem(g_hTree, folder);
    MessageBoxW(g_hMain, L"Не удалось прочитать файл.", APP_NAME, MB_ICONERROR);
    return;
  }
  ExpandAll(folder);
  TreeView_Expand(g_hTree, folder, TVE_EXPAND);
  TreeView_SelectItem(g_hTree, folder);
  MarkDirty();
}

/* ---- пункт в меню .reg ---- */
static BOOL ShellMenuRegistered(void)
{
  HKEY k;
  LONG r = RegOpenKeyExW(HKEY_CURRENT_USER, SHELL_KEY, 0, KEY_READ, &k);
  if (r == ERROR_SUCCESS) RegCloseKey(k);
  return r == ERROR_SUCCESS;
}

static BOOL SetShellMenu(BOOL on)
{
  HKEY k;
  wchar_t cmd[MAX_PATH + 40], icon[MAX_PATH + 8];
  if (!on) {
    LONG r = RegDeleteTreeW(HKEY_CURRENT_USER, SHELL_KEY);
    return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
  }
  if (RegCreateKeyExW(HKEY_CURRENT_USER, SHELL_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return FALSE;
  {
    const wchar_t *label = L"Добавить в Key Shelf Reg Jumper";
    RegSetValueExW(k, NULL, 0, REG_SZ, (const BYTE *)label, (DWORD)((wcslen(label) + 1) * sizeof(wchar_t)));
    _snwprintf(icon, MAX_PATH + 7, L"%ls,0", g_exe);
    icon[MAX_PATH + 7] = 0;
  }
  RegCloseKey(k);
  {
    wchar_t sub[256];
    _snwprintf(sub, 255, L"%ls\\command", SHELL_KEY);
    sub[255] = 0;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return FALSE;
    _snwprintf(cmd, MAX_PATH + 39, L"\"%ls\" /addreg \"%%1\"", g_exe);
    cmd[MAX_PATH + 39] = 0;
    RegSetValueExW(k, NULL, 0, REG_SZ, (const BYTE *)cmd, (DWORD)((wcslen(cmd) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
  }
  return TRUE;
}

/* ---- разбор .reg ---- */
typedef struct { wchar_t **keys; int n, cap; } KeyList;

static void kl_add(KeyList *l, const wchar_t *s)
{
  int i;
  for (i = 0; i < l->n; i++) if (_wcsicmp(l->keys[i], s) == 0) return;
  if (l->n >= 50000) return;
  if (l->n == l->cap) {
    l->cap = l->cap ? l->cap * 2 : 256;
    l->keys = (wchar_t **)realloc(l->keys, l->cap * sizeof(wchar_t *));
  }
  l->keys[l->n++] = Dup(s);
}
static void kl_free(KeyList *l)
{
  int i;
  for (i = 0; i < l->n; i++) free(l->keys[i]);
  free(l->keys);
  memset(l, 0, sizeof *l);
}

static BOOL ParseRegFileLimit(const wchar_t *file, KeyList *out, DWORD limit)
{
  DWORD len;
  BYTE *raw = ReadAllLimit(file, &len, limit);
  wchar_t *txt, *p;
  BOOL freeTxt = TRUE;
  if (!raw) return FALSE;
  if (len >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) {
    size_t cnt = (len - 2) / 2;
    txt = (wchar_t *)malloc((cnt + 1) * sizeof(wchar_t));
    memcpy(txt, raw + 2, cnt * sizeof(wchar_t));
    txt[cnt] = 0;
  } else {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)raw, (int)len, NULL, 0);
    UINT cp = n ? CP_UTF8 : CP_ACP;
    const BYTE *src = raw;
    DWORD sl = len;
    if (len >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) { src += 3; sl -= 3; cp = CP_UTF8; }
    n = MultiByteToWideChar(cp, 0, (const char *)src, (int)sl, NULL, 0);
    txt = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
    if (n) MultiByteToWideChar(cp, 0, (const char *)src, (int)sl, txt, n);
    txt[n] = 0;
  }
  free(raw);
  p = txt;
  while (*p) {
    wchar_t *eol = p;
    while (*eol && *eol != L'\n') eol++;
    while (p < eol && (*p == L' ' || *p == L'\t')) p++;
    if (*p == L'[' && p[1] != L'-') {
      wchar_t line[4096], norm[2048];
      size_t l = (size_t)(eol - p);
      if (l > 4095) l = 4095;
      wcsncpy(line, p, l); line[l] = 0;
      if (NormalizeKey(line, norm, 2048)) kl_add(out, norm);
    }
    p = *eol ? eol + 1 : eol;
  }
  if (freeTxt) free(txt);
  return TRUE;
}

static BOOL ParseRegFile(const wchar_t *file, KeyList *out) { return ParseRegFileLimit(file, out, 200u * 1024u * 1024u); }

/* ---- диалог добавления из .reg ---- */
typedef struct {
  HWND hwnd, lv, chkTop, chkSub, combo;
  KeyList *keys;
  const wchar_t *fileName;
  BOOL done, ok, makeSub;
  HTREEITEM dest;
  BOOL *sel;
  HTREEITEM defaultDest;
} RegDlg;

static void FillFolderCombo(HWND combo, HTREEITEM parent, int depth, HTREEITEM def)
{
  HTREEITEM it;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (nd && nd->folder) {
      wchar_t name[300], lbl[400];
      int idx, i, pos = 0;
      GetItemTextW2(it, name, 300);
      for (i = 0; i < depth * 3 && pos < 60; i++) lbl[pos++] = L' ';
      lbl[pos] = 0;
      wcsncat(lbl, name, 300);
      idx = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)lbl);
      SendMessageW(combo, CB_SETITEMDATA, idx, (LPARAM)it);
      if (it == def) SendMessageW(combo, CB_SETCURSEL, idx, 0);
      FillFolderCombo(combo, it, depth + 1, def);
    }
  }
}

static void DlgSetFont(HWND h) { SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE); }

static void DlgApplyTop(RegDlg *d, BOOL onlyTop)
{
  int i, j;
  SendMessageW(d->lv, WM_SETREDRAW, FALSE, 0);
  for (i = 0; i < d->keys->n; i++) {
    BOOL check = TRUE;
    if (onlyTop) {
      for (j = 0; j < d->keys->n; j++)
        if (j != i && IsAncestorOf(d->keys->keys[j], d->keys->keys[i])) { check = FALSE; break; }
    }
    ListView_SetCheckState(d->lv, i, check);
  }
  SendMessageW(d->lv, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(d->lv, NULL, TRUE);
}

static LRESULT CALLBACK DlgProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  RegDlg *d = (RegDlg *)GetWindowLongPtrW(h, GWLP_USERDATA);
  switch (m) {
    case WM_CREATE: {
      CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
      HWND c;
      LVCOLUMNW col;
      LVITEMW li;
      wchar_t info[600];
      int i;
      d = (RegDlg *)cs->lpCreateParams;
      SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
      d->hwnd = h;
      _snwprintf(info, 599, L"Файл: %ls  —  найдено веток: %d", d->fileName, d->keys->n);
      info[599] = 0;
      c = CreateWindowExW(0, L"STATIC", info, WS_CHILD | WS_VISIBLE | SS_ENDELLIPSIS, 8, 8, 584, 18, h, (HMENU)-1, g_hInst, NULL);
      DlgSetFont(c);
      d->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                              LVS_NOCOLUMNHEADER | LVS_SHOWSELALWAYS | LVS_SINGLESEL, 8, 30, 584, 260, h, (HMENU)IDD_LIST, g_hInst, NULL);
      DlgSetFont(d->lv);
      ListView_SetExtendedListViewStyle(d->lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
      memset(&col, 0, sizeof col);
      col.mask = LVCF_WIDTH; col.cx = 560;
      ListView_InsertColumn(d->lv, 0, &col);
      SendMessageW(d->lv, WM_SETREDRAW, FALSE, 0);
      for (i = 0; i < d->keys->n; i++) {
        memset(&li, 0, sizeof li);
        li.mask = LVIF_TEXT; li.iItem = i; li.pszText = d->keys->keys[i];
        ListView_InsertItem(d->lv, &li);
        ListView_SetCheckState(d->lv, i, TRUE);
      }
      SendMessageW(d->lv, WM_SETREDRAW, TRUE, 0);
      d->chkTop = CreateWindowExW(0, L"BUTTON", L"Только верхние ветки (без вложенных подветок)", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  BS_AUTOCHECKBOX, 8, 296, 584, 20, h, (HMENU)IDD_TOP, g_hInst, NULL);
      DlgSetFont(d->chkTop);
      d->chkSub = CreateWindowExW(0, L"BUTTON", L"Создать подпапку с именем файла", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  BS_AUTOCHECKBOX, 8, 320, 584, 20, h, (HMENU)IDD_SUB, g_hInst, NULL);
      DlgSetFont(d->chkSub);
      SendMessageW(d->chkSub, BM_SETCHECK, BST_CHECKED, 0);
      c = CreateWindowExW(0, L"STATIC", L"Папка назначения:", WS_CHILD | WS_VISIBLE, 8, 348, 584, 16, h, (HMENU)-1, g_hInst, NULL);
      DlgSetFont(c);
      d->combo = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                 8, 366, 584, 220, h, (HMENU)IDD_COMBO, g_hInst, NULL);
      DlgSetFont(d->combo);
      SendMessageW(d->combo, CB_ADDSTRING, 0, (LPARAM)L"(корень списка)");
      SendMessageW(d->combo, CB_SETITEMDATA, 0, (LPARAM)TVI_ROOT);
      SendMessageW(d->combo, CB_SETCURSEL, 0, 0);
      FillFolderCombo(d->combo, TVI_ROOT, 0, d->defaultDest);
      c = CreateWindowExW(0, L"BUTTON", L"Выбрать все", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 8, 432, 100, 26, h, (HMENU)IDD_ALL, g_hInst, NULL);
      DlgSetFont(c);
      c = CreateWindowExW(0, L"BUTTON", L"Снять все", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 116, 432, 100, 26, h, (HMENU)IDD_NONE, g_hInst, NULL);
      DlgSetFont(c);
      c = CreateWindowExW(0, L"BUTTON", L"Добавить", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 412, 432, 86, 26, h, (HMENU)IDOK, g_hInst, NULL);
      DlgSetFont(c);
      c = CreateWindowExW(0, L"BUTTON", L"Отмена", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 506, 432, 86, 26, h, (HMENU)IDCANCEL, g_hInst, NULL);
      DlgSetFont(c);
      return 0;
    }
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case IDD_TOP: DlgApplyTop(d, SendMessageW(d->chkTop, BM_GETCHECK, 0, 0) == BST_CHECKED); return 0;
        case IDD_ALL: SendMessageW(d->chkTop, BM_SETCHECK, BST_UNCHECKED, 0); DlgApplyTop(d, FALSE); return 0;
        case IDD_NONE: {
          int i;
          for (i = 0; i < d->keys->n; i++) ListView_SetCheckState(d->lv, i, FALSE);
          return 0;
        }
        case IDOK: {
          int i, cs = (int)SendMessageW(d->combo, CB_GETCURSEL, 0, 0);
          d->sel = (BOOL *)calloc(d->keys->n + 1, sizeof(BOOL));
          for (i = 0; i < d->keys->n; i++) d->sel[i] = ListView_GetCheckState(d->lv, i) ? TRUE : FALSE;
          d->dest = cs >= 0 ? (HTREEITEM)SendMessageW(d->combo, CB_GETITEMDATA, cs, 0) : TVI_ROOT;
          d->makeSub = SendMessageW(d->chkSub, BM_GETCHECK, 0, 0) == BST_CHECKED;
          d->ok = TRUE; d->done = TRUE;
          return 0;
        }
        case IDCANCEL: d->done = TRUE; return 0;
      }
      break;
    case WM_CLOSE: if (d) d->done = TRUE; return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static BOOL RunRegDialog(RegDlg *d)
{
  RECT r = { 0, 0, 600, 470 }, orc;
  MSG msg;
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  int w, hgt, x, y;
  AdjustWindowRectEx(&r, style, FALSE, WS_EX_DLGMODALFRAME);
  w = r.right - r.left; hgt = r.bottom - r.top;
  GetWindowRect(g_hMain, &orc);
  x = orc.left + ((orc.right - orc.left) - w) / 2;
  y = orc.top + ((orc.bottom - orc.top) - hgt) / 2;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  EnableWindow(g_hMain, FALSE);
  d->hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, CLS_DLG, L"Добавить ветки из .reg-файла", style, x, y, w, hgt, g_hMain, NULL, g_hInst, d);
  if (!d->hwnd) { EnableWindow(g_hMain, TRUE); return FALSE; }
  ShowWindow(d->hwnd, SW_SHOW);
  SetForegroundWindow(d->hwnd);
  while (!d->done) {
    int rc = GetMessageW(&msg, NULL, 0, 0);
    if (rc <= 0) { if (rc == 0) PostQuitMessage((int)msg.wParam); break; }
    if (!IsDialogMessageW(d->hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  }
  EnableWindow(g_hMain, TRUE);
  DestroyWindow(d->hwnd);
  SetForegroundWindow(g_hMain);
  return d->ok;
}

static void AddRegFile(const wchar_t *file)
{
  KeyList kl;
  RegDlg d;
  wchar_t title[300], fname[300], cm[400];
  memset(&kl, 0, sizeof kl);
  Log(L"Добавление из .reg: %ls", file);
  if (!ParseRegFile(file, &kl) || kl.n == 0) {
    MessageBoxW(g_hMain, L"В этом файле не найдено веток реестра (или файл не удалось прочитать).", APP_NAME, MB_ICONINFORMATION);
    kl_free(&kl);
    return;
  }
  CommitEdits();
  memset(&d, 0, sizeof d);
  d.keys = &kl;
  wcsncpy(fname, PathFindFileNameW(file), 299); fname[299] = 0;
  d.fileName = fname;
  {
    NodeData *nd = GetNode(g_cur);
    d.defaultDest = TVI_ROOT;
    if (nd) d.defaultDest = nd->folder ? g_cur : (TreeView_GetParent(g_hTree, g_cur) ? TreeView_GetParent(g_hTree, g_cur) : TVI_ROOT);
  }
  g_busyDlg = TRUE;
  RunRegDialog(&d);
  g_busyDlg = FALSE;
  if (d.ok) {
    HTREEITEM parent = d.dest ? d.dest : TVI_ROOT, first = NULL;
    int i, cnt = 0;
    if (d.makeSub) {
      wcsncpy(title, fname, 299); title[299] = 0;
      PathRemoveExtensionW(title);
      parent = InsertNode(parent, TVI_LAST, title, TRUE, L"", L"Создано из .reg-файла");
    }
    _snwprintf(cm, 399, L"Из файла: %ls", fname);
    cm[399] = 0;
    for (i = 0; i < kl.n; i++) {
      if (d.sel && d.sel[i]) {
        wchar_t *sl = wcsrchr(kl.keys[i], L'\\');
        wchar_t name[300];
        HTREEITEM it;
        wcsncpy(name, sl ? sl + 1 : kl.keys[i], 255);
        name[255] = 0;
        it = InsertNode(parent, TVI_LAST, name, FALSE, kl.keys[i], cm);
        if (!first) first = it;
        cnt++;
      }
    }
    if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
    if (first) TreeView_SelectItem(g_hTree, first);
    if (cnt) MarkDirty();
    Log(L"Добавлено веток: %d", cnt);
  }
  free(d.sel);
  kl_free(&kl);
}

static void ProcessQueue(void)
{
  if (g_busyDlg) return;
  while (g_qn > 0) {
    wchar_t *f = g_queue[0];
    memmove(g_queue, g_queue + 1, (g_qn - 1) * sizeof(wchar_t *));
    g_qn--;
    AddRegFile(f);
    free(f);
  }
}

static void EnqueueFile(const wchar_t *f)
{
  if (g_qn < 64) g_queue[g_qn++] = Dup(f);
  PostMessageW(g_hMain, WM_APP_QUEUE, 0, 0);
}

/* ====================================================================
 *  v0.2: имена файлов, bat-скрипты, сохранение веток (.reg), архив,
 *        групповые операции, открытие regedit без перехода
 * ==================================================================== */
static CRITICAL_SECTION g_cs;
static wchar_t g_busyText[500];
static volatile LONG g_cancel;
static HANDLE g_curProc;

static HWND Mk(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, DWORD ex)
{
  HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, g_hInst, NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
  return c;
}

static NodeData *GetNodeIn(HWND tv, HTREEITEM it)
{
  TVITEMW t;
  if (!it) return NULL;
  memset(&t, 0, sizeof t);
  t.mask = TVIF_PARAM;
  t.hItem = it;
  if (!SendMessageW(tv, TVM_GETITEMW, 0, (LPARAM)&t)) return NULL;
  return (NodeData *)t.lParam;
}

static void GetItemTextIn(HWND tv, HTREEITEM it, wchar_t *buf, int n)
{
  TVITEMW t;
  memset(&t, 0, sizeof t);
  buf[0] = 0;
  t.mask = TVIF_TEXT; t.hItem = it; t.pszText = buf; t.cchTextMax = n;
  SendMessageW(tv, TVM_GETITEMW, 0, (LPARAM)&t);
}

static HTREEITEM FirstChildIn(HWND tv, HTREEITEM parent)
{
  if (!parent || parent == TVI_ROOT) return (HTREEITEM)SendMessageW(tv, TVM_GETNEXTITEM, TVGN_ROOT, 0);
  return (HTREEITEM)SendMessageW(tv, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)parent);
}
static HTREEITEM NextSibIn(HWND tv, HTREEITEM it) { return (HTREEITEM)SendMessageW(tv, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it); }

/* ---- имена ---- */
static void SanitizeName(wchar_t *s)
{
  size_t i, n;
  for (i = 0; s[i]; i++)
    if (s[i] < 32 || wcschr(L"<>:\"/\\|?*", s[i])) s[i] = L'_';
  n = wcslen(s);
  while (n > 0 && (s[n - 1] == L' ' || s[n - 1] == L'.')) s[--n] = 0;
}

static unsigned HashW(const wchar_t *s)
{
  unsigned h = 2166136261u;
  for (; *s; s++) { h ^= (unsigned)*s; h *= 16777619u; }
  return h;
}

/* HKEY_LOCAL_MACHINE\SOFTWARE\X  ->  HKLM_SOFTWARE_X */
static void KeyTag(const wchar_t *path, wchar_t *out, size_t cap)
{
  wchar_t tmp[2200], *p;
  const wchar_t *rest = path;
  size_t i;
  tmp[0] = 0;
  for (i = 5; i < 10; i++) {
    size_t l = wcslen(HIVES[i].full);
    if (_wcsnicmp(path, HIVES[i].full, l) == 0 && (path[l] == 0 || path[l] == L'\\')) {
      wcscpy(tmp, HIVES[i].abbr);
      rest = path + l;
      break;
    }
  }
  if (!tmp[0]) wcscpy(tmp, L"REG");
  if (*rest == L'\\') { wcscat(tmp, L"_"); rest++; }
  wcsncat(tmp, rest, 1900);
  for (p = tmp; *p; p++) if (*p == L'\\') *p = L'_';
  SanitizeName(tmp);
  wcsncpy(out, tmp, cap - 1);
  out[cap - 1] = 0;
}

static void MakeTimestamp(wchar_t *out, size_t cap)
{
  SYSTEMTIME st;
  GetLocalTime(&st);
  _snwprintf(out, cap - 1, L"%04d-%02d-%02d_%02d-%02d-%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  out[cap - 1] = 0;
}

/* имя без расширения: [дата] - [заметка] - [тег] */
static void MakeRegName(wchar_t *name, size_t cap, int avail, const wchar_t *ts, const wchar_t *note, const wchar_t *tag)
{
  wchar_t pre[400], n2[200], t2[400];
  int room;
  pre[0] = 0;
  if (ts && ts[0]) wcsncat(pre, ts, 40);
  if (note && note[0]) {
    wcsncpy(n2, note, 80); n2[80] = 0;
    SanitizeName(n2);
    Trim(n2);
    if (n2[0]) { if (pre[0]) wcscat(pre, L" - "); wcscat(pre, n2); }
  }
  wcsncpy(t2, tag ? tag : L"", 399); t2[399] = 0;
  if (t2[0] && pre[0]) wcscat(pre, L" - ");
  if (!t2[0] && !pre[0]) wcscpy(t2, L"export");
  room = avail - (int)wcslen(pre);
  if (room < 12) room = 12;
  if ((int)wcslen(t2) > room) {
    unsigned hh = HashW(tag ? tag : L"");
    t2[room - 9] = 0;
    _snwprintf(t2 + wcslen(t2), 12, L"~%08x", hh);
  }
  _snwprintf(name, cap - 1, L"%ls%ls", pre, t2);
  name[cap - 1] = 0;
}

static void UniquePath(wchar_t *path, size_t cap)
{
  wchar_t base[MAX_PATH + 16], ext[16], *dot;
  int i;
  if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
  wcsncpy(base, path, MAX_PATH + 15); base[MAX_PATH + 15] = 0;
  dot = wcsrchr(base, L'.');
  if (dot) { wcsncpy(ext, dot, 15); ext[15] = 0; *dot = 0; } else ext[0] = 0;
  for (i = 2; i < 1000; i++) {
    _snwprintf(path, cap - 1, L"%ls (%d)%ls", base, i, ext);
    path[cap - 1] = 0;
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
  }
}

static void MakeRegPath(wchar_t *out, size_t cap, const wchar_t *dir, const wchar_t *ts, const wchar_t *note, const wchar_t *tag)
{
  wchar_t name[600];
  int avail = 250 - (int)wcslen(dir) - 1 - 4 - 6;
  if (avail < 40) avail = 40;
  MakeRegName(name, 600, avail, ts, note, tag);
  _snwprintf(out, cap - 1, L"%ls\\%ls.reg", dir, name);
  out[cap - 1] = 0;
  UniquePath(out, cap);
}

static void MakeBatName(wchar_t *name, size_t cap, int avail, BOOL newWin, const wchar_t *keyPath)
{
  wchar_t tag[400];
  KeyTag(keyPath, tag, 400);
  if (avail < 20) avail = 20;
  if ((int)wcslen(tag) > avail) {
    unsigned hh = HashW(keyPath);
    tag[avail - 9] = 0;
    _snwprintf(tag + wcslen(tag), 12, L"~%08x", hh);
  }
  _snwprintf(name, cap - 1, L"%ls-%ls.bat", newWin ? L"NW" : L"NO", tag);
  name[cap - 1] = 0;
}

/* ---- bat ---- */
static void GetRootName(wchar_t *root, size_t cap)
{
  HKEY k;
  wchar_t old[2048] = L"";
  DWORD sz = sizeof old - 4, type = 0;
  root[0] = 0;
  GetPrivateProfileStringW(L"Regedit", L"RootName", L"", root, (DWORD)cap, g_iniFile);
  if (!root[0] && RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit", 0, KEY_READ, &k) == ERROR_SUCCESS) {
    if (RegQueryValueExW(k, L"LastKey", NULL, &type, (BYTE *)old, &sz) == ERROR_SUCCESS && type == REG_SZ) {
      wchar_t *bs = wcschr(old, L'\\');
      if (bs) { *bs = 0; if (_wcsnicmp(old, L"HKEY_", 5) != 0 && wcslen(old) < cap) wcscpy(root, old); }
    }
    RegCloseKey(k);
  }
  if (!root[0]) wcscpy(root, L"Computer");
}

static wchar_t *BuildBat(const wchar_t *keyPath, BOOL newWin)
{
  WBuf b = { 0 };
  wchar_t root[128], full[4300], esc[4400], *o = esc;
  const wchar_t *s;
  BOOL nonascii = FALSE;
  GetRootName(root, 128);
  _snwprintf(full, 4299, L"%ls\\%ls", root, keyPath);
  full[4299] = 0;
  for (s = full; *s; s++) {
    if (*s > 127) nonascii = TRUE;
    if (*s == L'%') *o++ = L'%';
    *o++ = *s;
  }
  *o = 0;
  wb_adds(&b, L"@echo off\r\n");
  if (nonascii) wb_adds(&b, L"chcp 65001 >nul\r\n");
  wb_adds(&b, L"rem KeyShelf: open regedit at the registry key stored below\r\n");
  if (!newWin) {
    wb_adds(&b, L"rem Normal mode: close a running regedit first, otherwise it ignores the key\r\n");
    wb_adds(&b, L"taskkill /im regedit.exe >nul 2>&1\r\nping -n 2 127.0.0.1 >nul\r\n");
  }
  wb_adds(&b, L"reg add \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit\" /v LastKey /t REG_SZ /d \"");
  wb_adds(&b, esc);
  wb_adds(&b, L"\" /f >nul\r\n");
  wb_adds(&b, newWin ? L"start \"\" \"%windir%\\regedit.exe\" /m\r\n" : L"start \"\" \"%windir%\\regedit.exe\"\r\n");
  return b.p;
}

/* VBScript: открыть regedit на ветке (аналог bat, для тех, кто предпочитает .vbs) */
static wchar_t *BuildVbs(const wchar_t *keyPath, BOOL newWin)
{
  WBuf b = { 0 };
  wchar_t root[128], full[4300];
  const wchar_t *s;
  GetRootName(root, 128);
  _snwprintf(full, 4299, L"%ls\\%ls", root, keyPath);
  full[4299] = 0;
  wb_adds(&b, L"' Key Shelf Reg Jumper: открыть regedit на нужной ветке реестра\r\n");
  wb_adds(&b, L"Option Explicit\r\nDim sh, sa, re\r\nSet sh = CreateObject(\"WScript.Shell\")\r\nre = sh.ExpandEnvironmentStrings(\"%windir%\") & \"\\regedit.exe\"\r\n");
  if (!newWin) {
    wb_adds(&b, L"' Обычный режим: закрыть уже открытый regedit, иначе он проигнорирует ветку\r\n");
    wb_adds(&b, L"sh.Run \"taskkill /im regedit.exe\", 0, True\r\nWScript.Sleep 1000\r\n");
  }
  wb_adds(&b, L"sh.RegWrite \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit\\LastKey\", \"");
  for (s = full; *s; s++) { if (*s == L'"') wb_addc(&b, L'"'); wb_addc(&b, *s); }
  wb_adds(&b, L"\", \"REG_SZ\"\r\nSet sa = CreateObject(\"Shell.Application\")\r\n");
  wb_adds(&b, newWin ? L"sa.ShellExecute re, \"/m\", \"\", \"open\", 1\r\n" : L"sa.ShellExecute re, \"\", \"\", \"open\", 1\r\n");
  return b.p;
}

/* Скрипт восстановления: рядом с ним лежит одноимённый .reg,
 * созданный через reg.exe export. Это сохраняет всю иерархию подразделов. */
static wchar_t *BuildRestoreBat(const wchar_t *regName)
{
  WBuf b = { 0 };
  wb_adds(&b, L"@echo off\r\nsetlocal\r\n");
  wb_adds(&b, L"echo Restoring registry data from \"%~dp0");
  wb_adds(&b, regName);
  wb_adds(&b, L"\"...\r\n");
  wb_adds(&b, L"reg import \"%~dp0");
  wb_adds(&b, regName);
  wb_adds(&b, L"\"\r\n");
  wb_adds(&b, L"if errorlevel 1 (echo Registry import failed. & exit /b 1)\r\n");
  wb_adds(&b, L"echo Registry import completed.\r\nendlocal\r\n");
  return b.p;
}

static wchar_t *BuildRestoreVbs(const wchar_t *regName)
{
  WBuf b = { 0 };
  wb_adds(&b, L"' Key Shelf Reg Jumper: restore an exported registry branch\r\n");
  wb_adds(&b, L"Option Explicit\r\nDim sh, f, rc\r\n");
  wb_adds(&b, L"Set sh = CreateObject(\"WScript.Shell\")\r\n");
  wb_adds(&b, L"f = Replace(WScript.ScriptFullName, WScript.ScriptName, \"\") & \"");
  wb_adds(&b, regName);
  wb_adds(&b, L"\"\r\n");
  wb_adds(&b, L"rc = sh.Run(\"reg.exe import \"\"\" & f & \"\"\"\", 1, True)\r\n");
  wb_adds(&b, L"If rc <> 0 Then WScript.Echo \"Registry import failed: \" & rc : WScript.Quit rc\r\n");
  wb_adds(&b, L"WScript.Echo \"Registry import completed.\"\r\n");
  return b.p;
}

static BOOL WriteUtf8File(const wchar_t *file, const wchar_t *text)
{
  int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
  char *u = (char *)malloc(n + 1);
  HANDLE h;
  DWORD w = 0;
  BOOL ok;
  WideCharToMultiByte(CP_UTF8, 0, text, -1, u, n, NULL, NULL);
  h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) { free(u); return FALSE; }
  ok = WriteFile(h, u, (DWORD)(n - 1), &w, NULL);
  CloseHandle(h);
  free(u);
  return ok;
}

static BOOL WriteUtf16File(const wchar_t *file, const wchar_t *text)
{
  HANDLE h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  WORD bom = 0xFEFF;
  DWORD w = 0;
  BOOL ok;
  if (h == INVALID_HANDLE_VALUE) return FALSE;
  ok = WriteFile(h, &bom, 2, &w, NULL) && WriteFile(h, text, (DWORD)(wcslen(text) * sizeof(wchar_t)), &w, NULL);
  CloseHandle(h);
  return ok;
}

/* ---- список целей (отмеченные ветки или выбранная) ---- */
typedef struct { wchar_t path[2048]; } Target;
typedef struct { Target *t; int n, cap, skipped, fromChecks; } TargetList;

static void tl_add(TargetList *l, const wchar_t *raw)
{
  wchar_t norm[2048];
  int i;
  if (!NormalizeKey(raw, norm, 2048)) { l->skipped++; return; }
  for (i = 0; i < l->n; i++) if (_wcsicmp(l->t[i].path, norm) == 0) return;
  if (l->n == l->cap) {
    l->cap = l->cap ? l->cap * 2 : 16;
    l->t = (Target *)realloc(l->t, l->cap * sizeof(Target));
  }
  wcscpy(l->t[l->n++].path, norm);
}

static void CollectChecked(HTREEITEM parent, TargetList *l)
{
  HTREEITEM it;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (!nd) continue;
    if (nd->folder) CollectChecked(it, l);
    else if (TreeView_GetCheckState(g_hTree, it) == 1) tl_add(l, nd->path);
  }
}

static void CollectUnder(HTREEITEM parent, TargetList *l)
{
  HTREEITEM it;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (!nd) continue;
    if (nd->folder) CollectUnder(it, l); else tl_add(l, nd->path);
  }
}

static int CountChecked(HTREEITEM parent)
{
  HTREEITEM it;
  int n = 0;
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (!nd) continue;
    if (nd->folder) n += CountChecked(it);
    else if (TreeView_GetCheckState(g_hTree, it) == 1) n++;
  }
  return n;
}

static void CollectTargets(TargetList *l)
{
  NodeData *nd;
  CommitEdits();
  if (g_extraTarget[0]) { tl_add(l, g_extraTarget); return; }
  CollectChecked(TVI_ROOT, l);
  if (l->n > 0 || CountChecked(TVI_ROOT) > 0) { l->fromChecks = 1; return; }
  nd = GetNode(g_cur);
  if (!nd) return;
  if (nd->folder) CollectUnder(g_cur, l); else tl_add(l, nd->path);
}

static void SetCheckRec(HTREEITEM it, BOOL state)
{
  HTREEITEM c;
  TreeView_SetCheckState(g_hTree, it, state);
  for (c = TreeView_GetChild(g_hTree, it); c; c = TreeView_GetNextSibling(g_hTree, c)) SetCheckRec(c, state);
}

static void SetCheckAll(BOOL state)
{
  HTREEITEM it;
  for (it = TreeView_GetRoot(g_hTree); it; it = TreeView_GetNextSibling(g_hTree, it)) SetCheckRec(it, state);
}

/* ---- индикатор занятости и фоновый запуск ---- */
static void SetBusy(const wchar_t *fmt, ...)
{
  va_list ap;
  EnterCriticalSection(&g_cs);
  va_start(ap, fmt);
  _vsnwprintf(g_busyText, 499, fmt, ap);
  va_end(ap);
  g_busyText[499] = 0;
  LeaveCriticalSection(&g_cs);
  if (g_conProgress) ConProgressHook(g_busyText);
}

static LRESULT CALLBACK BusyProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  switch (m) {
    case WM_COMMAND:
      if (LOWORD(wp) == IDCANCEL) {
        InterlockedExchange(&g_cancel, 1);
        EnterCriticalSection(&g_cs);
        if (g_curProc) TerminateProcess(g_curProc, 1);
        LeaveCriticalSection(&g_cs);
      }
      return 0;
    case WM_CLOSE: return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static void RunBusy(LPTHREAD_START_ROUTINE fn, void *param, const wchar_t *title)
{
  RECT orc;
  int w = 440, hh = 132, x, y;
  HWND hb, st, pb;
  HANDLE th;
  wchar_t last[500] = L"";
  MSG msg;
  InterlockedExchange(&g_cancel, 0);
  g_busyText[0] = 0;
  g_curProc = NULL;
  GetWindowRect(g_hMain, &orc);
  x = orc.left + ((orc.right - orc.left) - w) / 2;
  y = orc.top + ((orc.bottom - orc.top) - hh) / 2;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  EnableWindow(g_hMain, FALSE);
  hb = CreateWindowExW(WS_EX_DLGMODALFRAME, CLS_BUSY, title, WS_POPUP | WS_CAPTION, x, y, w, hh, g_hMain, NULL, g_hInst, NULL);
  st = Mk(hb, L"STATIC", L"Подготовка...", SS_ENDELLIPSIS, 12, 12, 404, 18, 100, 0);
  pb = Mk(hb, PROGRESS_CLASSW, L"", PBS_MARQUEE, 12, 40, 404, 16, 101, 0);
  SendMessageW(pb, PBM_SETMARQUEE, TRUE, 40);
  Mk(hb, L"BUTTON", L"Отмена", BS_PUSHBUTTON | WS_TABSTOP, 170, 70, 90, 26, IDCANCEL, 0);
  ShowWindow(hb, SW_SHOW);
  th = CreateThread(NULL, 0, fn, param, 0, NULL);
  for (;;) {
    DWORD r = MsgWaitForMultipleObjects(1, &th, FALSE, 100, QS_ALLINPUT);
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) PostQuitMessage((int)msg.wParam);
      if (!IsDialogMessageW(hb, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    EnterCriticalSection(&g_cs);
    if (wcscmp(last, g_busyText) != 0) { wcscpy(last, g_busyText); SetWindowTextW(st, last); }
    LeaveCriticalSection(&g_cs);
    if (r == WAIT_OBJECT_0) break;
  }
  CloseHandle(th);
  EnableWindow(g_hMain, TRUE);
  DestroyWindow(hb);
  SetForegroundWindow(g_hMain);
}

/* ---- reg export ---- */
static BOOL Is64OS(void)
{
#ifdef _WIN64
  return TRUE;
#else
  BOOL w = FALSE;
  typedef BOOL (WINAPI *FN)(HANDLE, PBOOL);
  FN f = (FN)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process");
  if (f) f(GetCurrentProcess(), &w);
  return w;
#endif
}

/* возвращает код выхода reg.exe (0 - успех) или -1, если запустить не удалось */
static int RunRegCmd(const wchar_t *tail, wchar_t *msg, size_t mcap)
{
  wchar_t sysdir[MAX_PATH], cmd[5000], wb[2100];
  SECURITY_ATTRIBUTES sa;
  HANDLE rd = NULL, wr = NULL, nul;
  STARTUPINFOW si;
  PROCESS_INFORMATION pi;
  DWORD code = 1, got;
  char buf[512], ob[2048];
  size_t tot = 0, i;
  int n;
  msg[0] = 0;
  GetSystemDirectoryW(sysdir, MAX_PATH);
  _snwprintf(cmd, 4999, L"\"%ls\\reg.exe\" %ls", sysdir, tail);
  cmd[4999] = 0;
  memset(&sa, 0, sizeof sa);
  sa.nLength = sizeof sa; sa.bInheritHandle = TRUE;
  if (!CreatePipe(&rd, &wr, &sa, 0)) { _snwprintf(msg, mcap - 1, L"не удалось создать канал"); return -1; }
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
  memset(&si, 0, sizeof si);
  si.cb = sizeof si;
  si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
  if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
    _snwprintf(msg, mcap - 1, L"не удалось запустить reg.exe (ошибка %lu)", GetLastError());
    CloseHandle(rd); CloseHandle(wr); if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    return -1;
  }
  CloseHandle(wr);
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  EnterCriticalSection(&g_cs); g_curProc = pi.hProcess; LeaveCriticalSection(&g_cs);
  while (ReadFile(rd, buf, sizeof buf, &got, NULL) && got) {
    if (tot + got < sizeof ob - 1) { memcpy(ob + tot, buf, got); tot += got; }
  }
  ob[tot] = 0;
  WaitForSingleObject(pi.hProcess, INFINITE);
  GetExitCodeProcess(pi.hProcess, &code);
  EnterCriticalSection(&g_cs); g_curProc = NULL; LeaveCriticalSection(&g_cs);
  CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
  n = MultiByteToWideChar(CP_OEMCP, 0, ob, (int)tot, wb, 2099);
  wb[n > 0 ? n : 0] = 0;
  for (i = 0; wb[i]; i++) if (wb[i] == L'\r' || wb[i] == L'\n') wb[i] = L' ';
  Trim(wb);
  wcsncpy(msg, wb, mcap - 1); msg[mcap - 1] = 0;
  if (code != 0) Log(L"reg код %lu: %ls | %ls", code, tail, wb);
  return (int)code;
}

static int RunRegExport(const wchar_t *key, const wchar_t *outFile, wchar_t *msg, size_t mcap)
{
  wchar_t tail[4600];
  _snwprintf(tail, 4599, L"export \"%ls\" \"%ls\" /y%ls", key, outFile, Is64OS() ? L" /reg:64" : L"");
  tail[4599] = 0;
  return RunRegCmd(tail, msg, mcap);
}

static int RunRegImport(const wchar_t *file, wchar_t *msg, size_t mcap)
{
  wchar_t tail[4600];
  _snwprintf(tail, 4599, L"import \"%ls\"%ls", file, Is64OS() ? L" /reg:64" : L"");
  tail[4599] = 0;
  return RunRegCmd(tail, msg, mcap);
}

/* добавляет в буфер тело экспортированного .reg без заголовка */
static void AppendRegBody(WBuf *b, const wchar_t *file)
{
  DWORD len;
  BYTE *raw = ReadAllLimit(file, &len, 400u * 1024u * 1024u);
  wchar_t *w, *p;
  if (!raw) return;
  if (len >= 2 && raw[0] == 0xFF && raw[1] == 0xFE) w = (wchar_t *)(raw + 2);
  else { free(raw); return; }
  p = wcschr(w, L'\n');
  p = p ? p + 1 : w + wcslen(w);
  while (*p == L'\r' || *p == L'\n') p++;
  wb_adds(b, p);
  wb_adds(b, L"\r\n");
  free(raw);
}

typedef struct {
  TargetList *tl;
  wchar_t dir[MAX_PATH], ts[32], note[200];
  BOOL useTag, combine;
  int ok, fail, canceled;
  wchar_t firstErr[500], firstFile[MAX_PATH + 16];
} SaveJob;

static DWORD WINAPI SaveWorker(LPVOID p)
{
  SaveJob *j = (SaveJob *)p;
  int i;
  wchar_t file[MAX_PATH + 16], msg[400], tag[400], tmp[MAX_PATH + 40], tdir[MAX_PATH];
  WBuf all = { 0 };
  GetTempPathW(MAX_PATH, tdir);
  for (i = 0; i < j->tl->n; i++) {
    int rc;
    const wchar_t *kp = j->tl->t[i].path;
    if (g_cancel) { j->canceled = 1; break; }
    SetBusy(L"Экспорт %d из %d: %ls", i + 1, j->tl->n, kp);
    if (j->combine) {
      _snwprintf(tmp, MAX_PATH + 39, L"%lskeyshelf_%lu_%d.reg", tdir, GetTickCount(), i);
      rc = RunRegExport(kp, tmp, msg, 400);
      if (rc == 0) { AppendRegBody(&all, tmp); j->ok++; }
      else { j->fail++; if (!j->firstErr[0]) _snwprintf(j->firstErr, 499, L"%ls\n%ls", kp, msg); }
      DeleteFileW(tmp);
    } else {
      if (j->useTag) KeyTag(kp, tag, 400); else tag[0] = 0;
      MakeRegPath(file, MAX_PATH + 16, j->dir, j->ts, j->note, tag);
      rc = RunRegExport(kp, file, msg, 400);
      if (rc == 0) { j->ok++; if (!j->firstFile[0]) wcscpy(j->firstFile, file); }
      else { j->fail++; DeleteFileW(file); if (!j->firstErr[0]) _snwprintf(j->firstErr, 499, L"%ls\n%ls", kp, msg); }
    }
  }
  if (j->combine && j->ok > 0 && !j->canceled) {
    wchar_t fixed[100], *text;
    size_t hl = wcslen(L"Windows Registry Editor Version 5.00\r\n\r\n");
    _snwprintf(fixed, 99, L"группа (%d)", j->ok);
    MakeRegPath(file, MAX_PATH + 16, j->dir, j->ts, j->note, j->useTag ? fixed : L"");
    text = (wchar_t *)malloc((hl + (all.p ? wcslen(all.p) : 0) + 4) * sizeof(wchar_t));
    wcscpy(text, L"Windows Registry Editor Version 5.00\r\n\r\n");
    if (all.p) wcscat(text, all.p);
    if (WriteUtf16File(file, text)) wcscpy(j->firstFile, file);
    else { j->fail += j->ok; j->ok = 0; _snwprintf(j->firstErr, 499, L"Не удалось записать файл\n%ls", file); }
    free(text);
  }
  free(all.p);
  SetBusy(L"Готово");
  return 0;
}

/* ---- обзор папок ---- */
static BOOL BrowseFolder(HWND owner, const wchar_t *title, wchar_t *out)
{
  BROWSEINFOW bi;
  PIDLIST_ABSOLUTE pidl;
  memset(&bi, 0, sizeof bi);
  bi.hwndOwner = owner; bi.lpszTitle = title;
  bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
  pidl = SHBrowseForFolderW(&bi);
  if (!pidl) return FALSE;
  if (!SHGetPathFromIDListW(pidl, out)) { CoTaskMemFree(pidl); return FALSE; }
  CoTaskMemFree(pidl);
  return TRUE;
}

/* ---- диалог сохранения / экспорта ---- */
typedef struct {
  int kind, n;               /* kind: 0 - .reg, 1 - .bat */
  const wchar_t *summary, *firstKey;
  HWND hwnd, eNote, cDate, cTag, rSep, rOne, rArch, rOther, combo, eSub, eDir, bBrowse, ePrev, rNO, rNW, rBoth, lA1, lA2;
  BOOL done, ok;
  wchar_t *dirs[400];
  int ndirs, defSel;
  wchar_t selDir[MAX_PATH];  /* папка архива, выбранная по умолчанию */
  wchar_t note[200];
  BOOL useDate, useTag, combine, toArchive;
  wchar_t destDir[MAX_PATH];
  int batMode;               /* 0 NO, 1 NW, 2 оба */
  HWND cFBat, cFVbs;
  BOOL fBat, fVbs;
  BOOL restore;
} ExpDlg;

static void AddDirsCombo(ExpDlg *d, const wchar_t *dir, int depth)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wchar_t pat[MAX_PATH + 4], full[MAX_PATH + 4], lbl[400];
  if (depth > 10) return;
  _snwprintf(pat, MAX_PATH + 3, L"%ls\\*", dir);
  h = FindFirstFileW(pat, &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    int idx, i, pos = 0;
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
    if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
    if (d->ndirs >= 399) break;
    _snwprintf(full, MAX_PATH + 3, L"%ls\\%ls", dir, fd.cFileName);
    for (i = 0; i < (depth + 1) * 3 && pos < 40; i++) lbl[pos++] = L' ';
    lbl[pos] = 0;
    wcsncat(lbl, fd.cFileName, 300);
    idx = (int)SendMessageW(d->combo, CB_ADDSTRING, 0, (LPARAM)lbl);
    d->dirs[d->ndirs] = Dup(full);
    SendMessageW(d->combo, CB_SETITEMDATA, idx, (LPARAM)d->ndirs);
    if (d->selDir[0] && _wcsicmp(d->selDir, full) == 0) d->defSel = idx;
    d->ndirs++;
    AddDirsCombo(d, full, depth + 1);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

static BOOL ExpChecked(HWND h) { return h && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }

static void ExpUpdate(ExpDlg *d)
{
  wchar_t note[200] = L"", tag[400], ts[32], name[700], disp[1500];
  if (!d->ePrev) return;
  if (d->kind == 0) {
    BOOL arch = ExpChecked(d->rArch), comb = d->n > 1 && ExpChecked(d->rOne);
    GetWindowTextW(d->eNote, note, 200);
    if (ExpChecked(d->cDate)) MakeTimestamp(ts, 32); else ts[0] = 0;
    if (ExpChecked(d->cTag)) {
      if (comb) _snwprintf(tag, 399, L"группа (%d)", d->n); else KeyTag(d->firstKey, tag, 400);
    } else tag[0] = 0;
    MakeRegName(name, 700, 150, ts, note, tag);
    _snwprintf(disp, 1499, L"%ls.reg", name);
    EnableWindow(d->combo, arch); EnableWindow(d->eSub, arch);
    EnableWindow(d->eDir, !arch); EnableWindow(d->bBrowse, !arch);
  } else {
    wchar_t n1[400], n2[400];
    MakeBatName(n1, 400, 150, FALSE, d->firstKey);
    MakeBatName(n2, 400, 150, TRUE, d->firstKey);
    if (d->cFVbs && ExpChecked(d->cFVbs) && !ExpChecked(d->cFBat)) { wcscpy(n1 + wcslen(n1) - 4, L".vbs"); wcscpy(n2 + wcslen(n2) - 4, L".vbs"); }
    if (ExpChecked(d->rNO)) wcscpy(disp, n1);
    else if (ExpChecked(d->rNW)) wcscpy(disp, n2);
    else _snwprintf(disp, 1499, L"%ls\r\n%ls", n1, n2);
  }
  SetWindowTextW(d->ePrev, disp);
}

static LRESULT CALLBACK ExpProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  ExpDlg *d = (ExpDlg *)GetWindowLongPtrW(h, GWLP_USERDATA);
  switch (m) {
    case WM_CREATE: {
      CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
      RECT rc;
      int y = 8, W = 564, bh;
      d = (ExpDlg *)cs->lpCreateParams;
      SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
      d->hwnd = h;
      GetClientRect(h, &rc);
      bh = rc.bottom;
      Mk(h, L"STATIC", d->summary, SS_ENDELLIPSIS, 8, y, W, 34, 90, 0); y += 40;
      if (d->kind == 0) {
        Mk(h, L"STATIC", L"Заметка (будет добавлена в имя файла):", 0, 8, y, W, 16, 91, 0); y += 18;
        d->eNote = Mk(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 8, y, W, 22, IDE_NOTE, WS_EX_CLIENTEDGE); y += 28;
        SendMessageW(d->eNote, EM_LIMITTEXT, 80, 0);
        d->cDate = Mk(h, L"BUTTON", L"Добавить дату и время в имя файла", WS_TABSTOP | BS_AUTOCHECKBOX, 8, y, W, 20, IDE_DATE, 0); y += 22;
        d->cTag = Mk(h, L"BUTTON", L"Добавить путь ветки в имя файла", WS_TABSTOP | BS_AUTOCHECKBOX, 8, y, W, 20, IDE_TAG, 0); y += 24;
        SendMessageW(d->cDate, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(d->cTag, BM_SETCHECK, BST_CHECKED, 0);
        if (d->n > 1) {
          d->rSep = Mk(h, L"BUTTON", L"Отдельный .reg для каждой ветки", WS_GROUP | WS_TABSTOP | BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_SEP, 0); y += 22;
          d->rOne = Mk(h, L"BUTTON", L"Один общий .reg со всеми ветками", BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_ONE, 0); y += 26;
          SendMessageW(d->rSep, BM_SETCHECK, BST_CHECKED, 0);
        }
        Mk(h, L"STATIC", L"Имя файла (пример):", 0, 8, y, W, 16, 92, 0); y += 18;
        d->ePrev = Mk(h, L"EDIT", L"", ES_AUTOHSCROLL | ES_READONLY, 8, y, W, 22, IDE_PREVIEW, WS_EX_CLIENTEDGE); y += 32;
        d->rArch = Mk(h, L"BUTTON", L"Сохранить в архив программы (вкладка «Сохранённые»)", WS_GROUP | WS_TABSTOP | BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_ARCH, 0); y += 22;
        SendMessageW(d->rArch, BM_SETCHECK, BST_CHECKED, 0);
        d->lA1 = Mk(h, L"STATIC", L"Папка в архиве:", 0, 28, y, W - 20, 16, 93, 0); y += 18;
        d->combo = Mk(h, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 28, y, W - 20, 200, IDE_COMBO, 0); y += 28;
        d->lA2 = Mk(h, L"STATIC", L"Новая подпапка (создать, необязательно):", 0, 28, y, W - 20, 16, 94, 0); y += 18;
        d->eSub = Mk(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 28, y, W - 20, 22, IDE_SUB, WS_EX_CLIENTEDGE); y += 32;
        d->rOther = Mk(h, L"BUTTON", L"Сохранить в другую папку (обычный экспорт .reg):", WS_TABSTOP | BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_OTHER, 0); y += 22;
        d->eDir = Mk(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 28, y, W - 20 - 90, 22, IDE_DIR, WS_EX_CLIENTEDGE);
        d->bBrowse = Mk(h, L"BUTTON", L"Обзор...", WS_TABSTOP, 28 + W - 20 - 84, y - 1, 84, 24, IDE_BROWSE, 0);
        {
          wchar_t sd[MAX_PATH];
          GetPrivateProfileStringW(L"Paths", L"SaveDir", L"", sd, MAX_PATH, g_iniFile);
          SetWindowTextW(d->eDir, sd);
        }
        SendMessageW(d->combo, CB_ADDSTRING, 0, (LPARAM)L"(корень архива)");
        d->dirs[0] = Dup(g_savedDir);
        SendMessageW(d->combo, CB_SETITEMDATA, 0, 0);
        d->ndirs = 1;
        d->defSel = 0;
        AddDirsCombo(d, g_savedDir, 0);
        SendMessageW(d->combo, CB_SETCURSEL, d->defSel, 0);
      } else {
        d->rNO = Mk(h, L"BUTTON", L"NO — открыть regedit обычным способом", WS_GROUP | WS_TABSTOP | BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_NO, 0); y += 22;
        d->rNW = Mk(h, L"BUTTON", L"NW — открыть regedit в новом окне (/m)", BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_NW, 0); y += 22;
        d->rBoth = Mk(h, L"BUTTON", L"Оба варианта (два файла на каждую ветку)", BS_AUTORADIOBUTTON, 8, y, W, 20, IDE_BOTH, 0); y += 28;
        SendMessageW(d->rNW, BM_SETCHECK, BST_CHECKED, 0);
        d->cFBat = Mk(h, L"BUTTON", L"Скрипт .bat (пакетный файл)", WS_TABSTOP | BS_AUTOCHECKBOX, 8, y, 270, 20, IDE_FBAT, 0);
        d->cFVbs = Mk(h, L"BUTTON", L"Скрипт .vbs (VBScript)", WS_TABSTOP | BS_AUTOCHECKBOX, 290, y, 270, 20, IDE_FVBS, 0); y += 28;
        SendMessageW(d->cFBat, BM_SETCHECK, BST_CHECKED, 0);
        Mk(h, L"STATIC", L"Имя файла (пример):", 0, 8, y, W, 16, 92, 0); y += 18;
        d->ePrev = Mk(h, L"EDIT", L"", ES_MULTILINE | ES_READONLY, 8, y, W, 40, IDE_PREVIEW, WS_EX_CLIENTEDGE); y += 50;
        Mk(h, L"STATIC", L"Папка для скриптов:", 0, 8, y, W, 16, 93, 0); y += 18;
        d->eDir = Mk(h, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 8, y, W - 90, 22, IDE_DIR, WS_EX_CLIENTEDGE);
        d->bBrowse = Mk(h, L"BUTTON", L"Обзор...", WS_TABSTOP, 8 + W - 84, y - 1, 84, 24, IDE_BROWSE, 0);
        SetWindowTextW(d->eDir, g_batDir);
      }
      Mk(h, L"BUTTON", d->kind == 0 ? L"Сохранить" : L"Создать", WS_TABSTOP | BS_DEFPUSHBUTTON, 8 + W - 188, bh - 38, 90, 28, IDOK, 0);
      Mk(h, L"BUTTON", L"Отмена", WS_TABSTOP, 8 + W - 90, bh - 38, 90, 28, IDCANCEL, 0);
      ExpUpdate(d);
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wp), code = HIWORD(wp);
      if (!d) break;
      if (id == IDE_NOTE && code == EN_CHANGE) { ExpUpdate(d); return 0; }
      if ((id == IDE_DATE || id == IDE_TAG || id == IDE_SEP || id == IDE_ONE || id == IDE_ARCH || id == IDE_OTHER ||
           id == IDE_NO || id == IDE_NW || id == IDE_BOTH || id == IDE_FBAT || id == IDE_FVBS) && code == BN_CLICKED) { ExpUpdate(d); return 0; }
      if (id == IDE_BROWSE) {
        wchar_t p[MAX_PATH];
        if (BrowseFolder(h, L"Выберите папку", p)) { SetWindowTextW(d->eDir, p); if (d->kind == 0) { SendMessageW(d->rOther, BM_SETCHECK, BST_CHECKED, 0); SendMessageW(d->rArch, BM_SETCHECK, BST_UNCHECKED, 0); ExpUpdate(d); } }
        return 0;
      }
      if (id == IDOK) {
        if (d->kind == 0) {
          GetWindowTextW(d->eNote, d->note, 200);
          d->useDate = ExpChecked(d->cDate);
          d->useTag = ExpChecked(d->cTag);
          d->combine = d->n > 1 && ExpChecked(d->rOne);
          d->toArchive = ExpChecked(d->rArch);
          if (d->toArchive) {
            int sel = (int)SendMessageW(d->combo, CB_GETCURSEL, 0, 0);
            int di = sel >= 0 ? (int)SendMessageW(d->combo, CB_GETITEMDATA, sel, 0) : 0;
            wchar_t sub[120];
            wcsncpy(d->destDir, (di >= 0 && di < d->ndirs) ? d->dirs[di] : g_savedDir, MAX_PATH - 1);
            d->destDir[MAX_PATH - 1] = 0;
            GetWindowTextW(d->eSub, sub, 120);
            SanitizeName(sub);
            Trim(sub);
            if (sub[0]) { wcsncat(d->destDir, L"\\", MAX_PATH - wcslen(d->destDir) - 1); wcsncat(d->destDir, sub, MAX_PATH - wcslen(d->destDir) - 1); }
          } else {
            GetWindowTextW(d->eDir, d->destDir, MAX_PATH);
            Trim(d->destDir);
            if (!d->destDir[0]) { MessageBoxW(h, L"Укажите папку.", APP_NAME, MB_ICONINFORMATION); return 0; }
          }
        } else {
          d->batMode = ExpChecked(d->rNO) ? 0 : ExpChecked(d->rNW) ? 1 : 2;
          d->fBat = ExpChecked(d->cFBat); d->fVbs = ExpChecked(d->cFVbs);
          if (!d->fBat && !d->fVbs) { MessageBoxW(h, L"Выберите хотя бы один формат: .bat или .vbs.", APP_NAME, MB_ICONINFORMATION); return 0; }
          GetWindowTextW(d->eDir, d->destDir, MAX_PATH);
          Trim(d->destDir);
          if (!d->destDir[0]) { MessageBoxW(h, L"Укажите папку.", APP_NAME, MB_ICONINFORMATION); return 0; }
        }
        d->ok = TRUE; d->done = TRUE;
        return 0;
      }
      if (id == IDCANCEL) { d->done = TRUE; return 0; }
      break;
    }
    case WM_CLOSE: if (d) d->done = TRUE; return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static BOOL RunExpDlg(ExpDlg *d)
{
  RECT r, orc;
  MSG msg;
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  int w, hgt, x, y, ch, i;
  ch = d->kind == 0 ? (d->n > 1 ? 506 : 456) : 362;
  r.left = 0; r.top = 0; r.right = 580; r.bottom = ch;
  AdjustWindowRectEx(&r, style, FALSE, WS_EX_DLGMODALFRAME);
  w = r.right - r.left; hgt = r.bottom - r.top;
  GetWindowRect(g_hMain, &orc);
  x = orc.left + ((orc.right - orc.left) - w) / 2;
  y = orc.top + ((orc.bottom - orc.top) - hgt) / 2;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  EnableWindow(g_hMain, FALSE);
  d->hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, CLS_EXP, d->kind == 0 ? L"Сохранить ветки в .reg" : L"Экспорт в .bat", style, x, y, w, hgt, g_hMain, NULL, g_hInst, d);
  if (!d->hwnd) { EnableWindow(g_hMain, TRUE); return FALSE; }
  ShowWindow(d->hwnd, SW_SHOW);
  SetForegroundWindow(d->hwnd);
  while (!d->done) {
    int rc = GetMessageW(&msg, NULL, 0, 0);
    if (rc <= 0) { if (rc == 0) PostQuitMessage((int)msg.wParam); break; }
    if (!IsDialogMessageW(d->hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  }
  EnableWindow(g_hMain, TRUE);
  DestroyWindow(d->hwnd);
  SetForegroundWindow(g_hMain);
  for (i = 0; i < d->ndirs; i++) free(d->dirs[i]);
  return d->ok;
}

/* ---- архив (вкладка «Сохранённые») ---- */
static HTREEITEM InsertSaved(HTREEITEM parent, const wchar_t *name, BOOL folder, const wchar_t *full)
{
  TVINSERTSTRUCTW is;
  NodeData *nd = (NodeData *)calloc(1, sizeof *nd);
  wchar_t label[300];
  size_t l;
  nd->folder = folder; nd->path = Dup(full); nd->comment = Dup(L"");
  wcsncpy(label, name, 299); label[299] = 0;
  l = wcslen(label);
  if (!folder && l > 4 && _wcsicmp(label + l - 4, L".reg") == 0) label[l - 4] = 0;
  memset(&is, 0, sizeof is);
  is.hParent = parent ? parent : TVI_ROOT;
  is.hInsertAfter = TVI_LAST;
  is.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
  is.item.pszText = label;
  is.item.lParam = (LPARAM)nd;
  is.item.iImage = is.item.iSelectedImage = folder ? g_imgFolder : g_imgReg;
  return (HTREEITEM)SendMessageW(g_hSaved, TVM_INSERTITEMW, 0, (LPARAM)&is);
}

static void SavedLoadDir(HTREEITEM parent, const wchar_t *dir, int depth)
{
  int pass;
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wchar_t pat[MAX_PATH + 4], full[MAX_PATH + 4];
  if (depth > 12) return;
  for (pass = 0; pass < 2; pass++) {
    _snwprintf(pat, MAX_PATH + 3, L"%ls\\*", dir);
    h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
      BOOL isdir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
      if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
      _snwprintf(full, MAX_PATH + 3, L"%ls\\%ls", dir, fd.cFileName);
      if (pass == 0 && isdir && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        HTREEITEM it = InsertSaved(parent, fd.cFileName, TRUE, full);
        SavedLoadDir(it, full, depth + 1);
      } else if (pass == 1 && !isdir) {
        size_t l = wcslen(fd.cFileName);
        if (l > 4 && _wcsicmp(fd.cFileName + l - 4, L".reg") == 0) InsertSaved(parent, fd.cFileName, FALSE, full);
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
}

static void ExpandAllIn(HWND tv, HTREEITEM parent)
{
  HTREEITEM it;
  for (it = FirstChildIn(tv, parent); it; it = NextSibIn(tv, it)) {
    NodeData *nd = GetNodeIn(tv, it);
    if (nd && nd->folder) { ExpandAllIn(tv, it); SendMessageW(tv, TVM_EXPAND, TVE_EXPAND, (LPARAM)it); }
  }
}

static HTREEITEM SavedFind(HTREEITEM parent, const wchar_t *path)
{
  HTREEITEM it, r;
  for (it = FirstChildIn(g_hSaved, parent); it; it = NextSibIn(g_hSaved, it)) {
    NodeData *nd = GetNodeIn(g_hSaved, it);
    if (!nd) continue;
    if (_wcsicmp(nd->path, path) == 0) return it;
    if (nd->folder && (r = SavedFind(it, path)) != NULL) return r;
  }
  return NULL;
}

static int SavedCountFiles(HTREEITEM parent)
{
  HTREEITEM it;
  int n = 0;
  for (it = FirstChildIn(g_hSaved, parent); it; it = NextSibIn(g_hSaved, it)) {
    NodeData *nd = GetNodeIn(g_hSaved, it);
    if (!nd) continue;
    if (nd->folder) n += SavedCountFiles(it); else n++;
  }
  return n;
}

static void UpdateCount(void)
{
  wchar_t b[200];
  if (g_tab == 2) { SnapRefreshUI(); return; }
  if (g_tab == 3) { WatchRefreshUI(); return; }
  if (g_tab == 4) { ProtRefreshUI(); return; }
  if (g_tab == 0) _snwprintf(b, 199, L"Отмечено веток: %d  (групповые действия)", CountChecked(TVI_ROOT));
  else _snwprintf(b, 199, L"Файлов в архиве: %d", SavedCountFiles(TVI_ROOT));
  b[199] = 0;
  SetWindowTextW(g_hCount, b);
}

static void ShowSaved(HTREEITEM it);

static void SavedRefresh(const wchar_t *selPath)
{
  wchar_t keep[MAX_PATH + 8] = L"";
  NodeData *cur = GetNodeIn(g_hSaved, g_curS);
  HTREEITEM sel = NULL;
  if (cur) wcsncpy(keep, cur->path, MAX_PATH);
  g_curS = NULL;
  SendMessageW(g_hSaved, WM_SETREDRAW, FALSE, 0);
  TreeView_DeleteAllItems(g_hSaved);
  CreateDirectoryW(g_savedDir, NULL);
  SavedLoadDir(TVI_ROOT, g_savedDir, 0);
  ExpandAllIn(g_hSaved, TVI_ROOT);
  SendMessageW(g_hSaved, WM_SETREDRAW, TRUE, 0);
  if (selPath && selPath[0]) sel = SavedFind(TVI_ROOT, selPath);
  if (!sel && keep[0]) sel = SavedFind(TVI_ROOT, keep);
  if (!sel) sel = FirstChildIn(g_hSaved, TVI_ROOT);
  if (sel) { SendMessageW(g_hSaved, TVM_SELECTITEM, TVGN_CARET, (LPARAM)sel); SendMessageW(g_hSaved, TVM_ENSUREVISIBLE, 0, (LPARAM)sel); }
  else if (g_tab == 1) ShowSaved(NULL);
  UpdateCount();
}

static BOOL SavedFirstKey(const wchar_t *file, wchar_t *out, size_t cap)
{
  KeyList kl;
  BOOL ok;
  memset(&kl, 0, sizeof kl);
  ParseRegFileLimit(file, &kl, 1u << 20);
  ok = kl.n > 0;
  if (ok) { wcsncpy(out, kl.keys[0], cap - 1); out[cap - 1] = 0; }
  kl_free(&kl);
  return ok;
}

static void ShowSaved(HTREEITEM it)
{
  NodeData *nd = GetNodeIn(g_hSaved, it);
  wchar_t name[300];
  g_loading = TRUE;
  if (!nd) {
    SetWindowTextW(g_hName, L""); SetWindowTextW(g_hPath, L"");
    SetWindowTextW(g_hComment, L"Архив пока пуст или ничего не выбрано.\r\n\r\nСохранить ветку: вкладка «Закладки» → кнопка «Сохранить ветку…» (Ctrl+S).");
    EnableWindow(g_hBtnJump, FALSE); EnableWindow(g_hBtnJumpNew, FALSE);
    EnableWindow(g_hBtnX[0], FALSE); EnableWindow(g_hBtnX[1], FALSE); EnableWindow(g_hBtnX[2], FALSE);
  } else if (nd->folder) {
    wchar_t info[MAX_PATH + 100];
    GetItemTextIn(g_hSaved, it, name, 300);
    SetWindowTextW(g_hName, name); SetWindowTextW(g_hPath, L"");
    _snwprintf(info, MAX_PATH + 99, L"Папка архива:\r\n%ls", nd->path);
    SetWindowTextW(g_hComment, info);
    EnableWindow(g_hBtnJump, FALSE); EnableWindow(g_hBtnJumpNew, FALSE);
    EnableWindow(g_hBtnX[0], FALSE); EnableWindow(g_hBtnX[1], TRUE); EnableWindow(g_hBtnX[2], FALSE);
  } else {
    KeyList kl;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    WBuf b = { 0 };
    wchar_t tmp[400];
    int i;
    memset(&kl, 0, sizeof kl);
    ParseRegFileLimit(nd->path, &kl, 1u << 20);
    GetItemTextIn(g_hSaved, it, name, 300);
    SetWindowTextW(g_hName, name);
    SetWindowTextW(g_hPath, kl.n ? kl.keys[0] : L"");
    wb_adds(&b, L"Файл:\r\n"); wb_adds(&b, nd->path); wb_adds(&b, L"\r\n\r\n");
    if (GetFileAttributesExW(nd->path, GetFileExInfoStandard, &fa)) {
      SYSTEMTIME st; FILETIME lf;
      unsigned long long sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
      FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lf);
      FileTimeToSystemTime(&lf, &st);
      _snwprintf(tmp, 399, L"Размер: %llu КБ\r\nИзменён: %02d.%02d.%04d %02d:%02d:%02d\r\n\r\n", (sz + 1023) / 1024, st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond);
      wb_adds(&b, tmp);
    }
    _snwprintf(tmp, 399, L"Веток в начале файла: %d%ls\r\n", kl.n, kl.n >= 50000 ? L"+" : L"");
    wb_adds(&b, tmp);
    for (i = 0; i < kl.n && i < 40; i++) { wb_adds(&b, kl.keys[i]); wb_adds(&b, L"\r\n"); }
    if (kl.n > 40) wb_adds(&b, L"...\r\n");
    SetWindowTextW(g_hComment, b.p ? b.p : L"");
    free(b.p);
    EnableWindow(g_hBtnJump, kl.n > 0); EnableWindow(g_hBtnJumpNew, kl.n > 0);
    EnableWindow(g_hBtnX[0], TRUE); EnableWindow(g_hBtnX[1], TRUE); EnableWindow(g_hBtnX[2], TRUE);
    kl_free(&kl);
  }
  g_loading = FALSE;
}

static void SwitchTab(int t)
{
  int k, v0 = (t < 2);
  if (g_tab == 0 && t != 0) CommitEdits();
  g_tab = t;
  TabCtrl_SetCurSel(g_hTab, t);
  ShowWindow(g_hTree, t == 0 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hSaved, t == 1 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hSnapLV, t == 2 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hDiffLV, t == 2 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hSnapInfo, t == 2 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hWatchInfo, t == 3 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hWatchLV, t == 3 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hProtLV, t == 4 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hProtLog, t == 4 ? SW_SHOW : SW_HIDE);
  for (k = 0; k < 3; k++) ShowWindow(g_hLbl[k], v0 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hName, v0 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hPath, v0 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hComment, v0 ? SW_SHOW : SW_HIDE);
  ShowWindow(g_hChkNew, v0 ? SW_SHOW : SW_HIDE);
  if (t == 4) {
    SetWindowTextW(g_hBtnJump, L"Добавить…");
    SetWindowTextW(g_hBtnJumpNew, L"Убрать из списка");
    SetWindowTextW(g_hBtnX[0], L"Запустить защиту");
    SetWindowTextW(g_hBtnX[1], L"Открыть лог защиты");
    SetWindowTextW(g_hBtnX[2], L"Автозапуск: выкл");
    ProtRefreshUI();
    return;
  }
  if (t == 3) {
    SetWindowTextW(g_hBtnJump, L"Начать наблюдение…");
    SetWindowTextW(g_hBtnJumpNew, L"Остановить");
    SetWindowTextW(g_hBtnX[0], L"Очистить список");
    SetWindowTextW(g_hBtnX[1], L"Открыть лог");
    SetWindowTextW(g_hBtnX[2], L"Папка логов");
    EnableWindow(g_hBtnX[0], TRUE);
    EnableWindow(g_hBtnX[2], TRUE);
    WatchRefreshUI();
    return;
  }
  if (t == 2) {
    SetWindowTextW(g_hBtnJump, L"Сделать снимок…");
    SetWindowTextW(g_hBtnJumpNew, L"Сравнить");
    SetWindowTextW(g_hBtnX[0], L"Открыть отчёт");
    SetWindowTextW(g_hBtnX[1], L"Папка снимков");
    SetWindowTextW(g_hBtnX[2], L"Удалить снимок");
    EnableWindow(g_hBtnJump, TRUE);
    EnableWindow(g_hBtnX[1], TRUE);
    SnapRefreshUI();
    return;
  }
  SetWindowTextW(g_hBtnJump, L"Перейти");
  SetWindowTextW(g_hBtnJumpNew, L"Перейти в новом окне");
  SetWindowTextW(g_hLbl[0], t == 0 ? L"Название:" : L"Файл:");
  SetWindowTextW(g_hLbl[1], t == 0 ? L"Путь в реестре:" : L"Ветка (первая в файле):");
  SetWindowTextW(g_hLbl[2], t == 0 ? L"Комментарий:" : L"Сведения:");
  SendMessageW(g_hName, EM_SETREADONLY, t == 1, 0);
  SendMessageW(g_hPath, EM_SETREADONLY, t == 1, 0);
  SendMessageW(g_hComment, EM_SETREADONLY, t == 1, 0);
  SetWindowTextW(g_hBtnX[0], t == 0 ? L"Сохранить ветку…" : L"Открыть в Блокноте");
  SetWindowTextW(g_hBtnX[1], t == 0 ? L"Экспорт в .bat…" : L"Показать в папке");
  SetWindowTextW(g_hBtnX[2], t == 0 ? L"Открыть regedit" : L"Восстановить в реестр…");
  if (t == 0) ShowNode(g_cur); else ShowSaved(g_curS);
  UpdateCount();
}

static void SavedParentDir(const wchar_t *path, wchar_t *out)
{
  wchar_t *sl;
  wcsncpy(out, path, MAX_PATH - 1); out[MAX_PATH - 1] = 0;
  sl = wcsrchr(out, L'\\');
  if (sl) *sl = 0;
}

static void SavedNewFolder(int mode)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  wchar_t base[MAX_PATH], np[MAX_PATH + 24];
  int i;
  HTREEITEM it;
  if (mode == 2 || !nd) wcscpy(base, g_savedDir);
  else if (mode == 1 && nd->folder) wcscpy(base, nd->path);
  else SavedParentDir(nd->path, base);
  _snwprintf(np, MAX_PATH + 23, L"%ls\\Новая папка", base);
  for (i = 2; GetFileAttributesW(np) != INVALID_FILE_ATTRIBUTES && i < 500; i++) _snwprintf(np, MAX_PATH + 23, L"%ls\\Новая папка (%d)", base, i);
  if (!CreateDirectoryW(np, NULL)) { MessageBoxW(g_hMain, L"Не удалось создать папку.", APP_NAME, MB_ICONERROR); return; }
  SavedRefresh(np);
  it = SavedFind(TVI_ROOT, np);
  if (it) { SetFocus(g_hSaved); TreeView_EditLabel(g_hSaved, it); }
}

static void SavedDelete(void)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  wchar_t from[MAX_PATH + 4];
  SHFILEOPSTRUCTW op;
  if (!nd) return;
  memset(from, 0, sizeof from);
  wcsncpy(from, nd->path, MAX_PATH);
  memset(&op, 0, sizeof op);
  op.hwnd = g_hMain; op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_ALLOWUNDO;
  if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) SavedRefresh(NULL);
}

static void SavedRename(NMTVDISPINFOW *di)
{
  NodeData *nd = GetNodeIn(g_hSaved, di->item.hItem);
  wchar_t nn[300], dir[MAX_PATH], np[MAX_PATH + 8];
  if (!nd || !di->item.pszText) return;
  wcsncpy(nn, di->item.pszText, 299); nn[299] = 0;
  Trim(nn);
  SanitizeName(nn);
  if (!nn[0]) return;
  SavedParentDir(nd->path, dir);
  _snwprintf(np, MAX_PATH + 7, L"%ls\\%ls%ls", dir, nn, nd->folder ? L"" : L".reg");
  if (_wcsicmp(np, nd->path) == 0) return;
  if (!MoveFileW(nd->path, np)) { MessageBoxW(g_hMain, L"Не удалось переименовать (возможно, такое имя уже есть).", APP_NAME, MB_ICONWARNING); return; }
  wcsncpy(g_pendingSelect, np, MAX_PATH); g_pendingSelect[MAX_PATH] = 0;
  PostMessageW(g_hMain, WM_APP_SAVEDREFRESH, 0, 0);
}

static void SavedJump(BOOL forceNew)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  wchar_t key[2048];
  if (!nd || nd->folder) return;
  if (!SavedFirstKey(nd->path, key, 2048)) { MessageBoxW(g_hMain, L"В файле не найдено ветки реестра.", APP_NAME, MB_ICONINFORMATION); return; }
  DoJump(key, forceNew ? TRUE : g_newWin);
}

static void SavedNotepad(void)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  wchar_t arg[MAX_PATH + 8];
  if (!nd || nd->folder) return;
  _snwprintf(arg, MAX_PATH + 7, L"\"%ls\"", nd->path);
  ShellExecuteW(g_hMain, L"open", L"notepad.exe", arg, NULL, SW_SHOWNORMAL);
}

static void SavedShow(void)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  wchar_t arg[MAX_PATH + 24];
  if (!nd) return;
  if (nd->folder) _snwprintf(arg, MAX_PATH + 23, L"\"%ls\"", nd->path);
  else _snwprintf(arg, MAX_PATH + 23, L"/select,\"%ls\"", nd->path);
  ShellExecuteW(g_hMain, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL);
}

static void SavedRestore(void)
{
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  if (!nd || nd->folder) return;
  if (MessageBoxW(g_hMain, L"Файл будет внесён в реестр: значения в указанных ветках изменятся или будут созданы.\n\nПродолжить? "
                  L"(Windows ещё раз запросит подтверждение.)", APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
  ShellExecuteW(g_hMain, L"open", nd->path, NULL, NULL, SW_SHOWNORMAL);
}

static void ShowSavedMenu(void)
{
  HMENU pm = CreatePopupMenu();
  POINT pt;
  NodeData *nd = GetNodeIn(g_hSaved, g_curS);
  GetCursorPos(&pt);
  if (nd && !nd->folder) {
    AppendMenuW(pm, MF_STRING, IDM_JUMP, L"Перейти к ветке");
    AppendMenuW(pm, MF_STRING, IDM_JUMPNEW, L"Перейти в новом окне (/m)");
    AppendMenuW(pm, MF_STRING, IDM_NOTEPAD, L"Открыть в Блокноте");
    AppendMenuW(pm, MF_STRING, IDM_RESTORE, L"Восстановить в реестр...");
    SetMenuDefaultItem(pm, IDM_JUMP, FALSE);
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
  }
  if (nd) AppendMenuW(pm, MF_STRING, IDM_SHOWFILE, L"Показать в Проводнике");
  AppendMenuW(pm, MF_STRING, IDM_NEWFOLDER, L"Новая папка (на этом уровне)");
  if (nd && nd->folder) AppendMenuW(pm, MF_STRING, IDM_NEWSUBFOLDER, L"Новая подпапка (внутри)");
  AppendMenuW(pm, MF_STRING, IDM_NEWROOTFOLDER, L"Новая папка в корне архива");
  if (nd) {
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
    AppendMenuW(pm, MF_STRING, IDM_RENAME, L"Переименовать\tF2");
    AppendMenuW(pm, MF_STRING, IDM_DELETE, L"Удалить (в корзину)\tDel");
  }
  AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
  AppendMenuW(pm, MF_STRING, IDM_REFRESH, L"Обновить\tF5");
  TrackPopupMenu(pm, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hMain, NULL);
  DestroyMenu(pm);
}

/* перетаскивание в архиве: перенос файлов и папок между папками (файлы на диске) */
static BOOL SavedComputeDrop(wchar_t *destDir, HTREEITEM *hl)
{
  POINT pt;
  RECT rc;
  TVHITTESTINFO hi;
  NodeData *sn = GetNodeIn(g_hSaved, g_dragS), *tn;
  size_t sl;
  *hl = NULL;
  if (!sn) return FALSE;
  GetCursorPos(&pt);
  GetWindowRect(g_hSaved, &rc);
  if (!PtInRect(&rc, pt)) return FALSE;
  ScreenToClient(g_hSaved, &pt);
  memset(&hi, 0, sizeof hi);
  hi.pt = pt;
  SendMessageW(g_hSaved, TVM_HITTEST, 0, (LPARAM)&hi);
  if (!hi.hItem) wcscpy(destDir, g_savedDir);
  else {
    tn = GetNodeIn(g_hSaved, hi.hItem);
    if (!tn) return FALSE;
    if (tn->folder) { wcscpy(destDir, tn->path); *hl = hi.hItem; }
    else {
      SavedParentDir(tn->path, destDir);
      *hl = (HTREEITEM)SendMessageW(g_hSaved, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)hi.hItem);
    }
  }
  if (sn->folder) {
    sl = wcslen(sn->path);
    if (_wcsnicmp(destDir, sn->path, sl) == 0 && (destDir[sl] == 0 || destDir[sl] == L'\\')) return FALSE;
  }
  return TRUE;
}

static void SavedDoDrop(const wchar_t *destDir)
{
  NodeData *sn = GetNodeIn(g_hSaved, g_dragS);
  wchar_t cur[MAX_PATH], np[MAX_PATH + 8];
  if (!sn) return;
  SavedParentDir(sn->path, cur);
  if (_wcsicmp(cur, destDir) == 0) return;
  _snwprintf(np, MAX_PATH + 7, L"%ls\\%ls", destDir, PathFindFileNameW(sn->path));
  if (GetFileAttributesW(np) != INVALID_FILE_ATTRIBUTES) { MessageBoxW(g_hMain, L"В папке назначения уже есть элемент с таким именем.", APP_NAME, MB_ICONWARNING); return; }
  if (!MoveFileW(sn->path, np)) { MessageBoxW(g_hMain, L"Не удалось переместить.", APP_NAME, MB_ICONERROR); return; }
  SavedRefresh(np);
}

static LRESULT SavedNotify(NMHDR *nh, LPARAM lp)
{
  switch (nh->code) {
    case TVN_SELCHANGEDW: {
      NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
      g_curS = n->itemNew.hItem;
      if (g_tab == 1) ShowSaved(g_curS);
      return 0;
    }
    case TVN_DELETEITEMW: {
      NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
      NodeData *nd = (NodeData *)n->itemOld.lParam;
      if (n->itemOld.hItem == g_curS) g_curS = NULL;
      if (nd) { free(nd->path); free(nd->comment); free(nd); }
      return 0;
    }
    case TVN_BEGINLABELEDITW: {
      HWND e = TreeView_GetEditControl(g_hSaved);
      if (e) SendMessageW(e, EM_LIMITTEXT, 200, 0);
      return FALSE;
    }
    case TVN_ENDLABELEDITW: SavedRename((NMTVDISPINFOW *)lp); return FALSE;
    case TVN_KEYDOWN: {
      NMTVKEYDOWN *k = (NMTVKEYDOWN *)lp;
      if (k->wVKey == VK_ESCAPE && g_dragging) ReleaseCapture();
      else if (k->wVKey == VK_DELETE) SavedDelete();
      else if (k->wVKey == VK_RETURN) SavedJump(FALSE);
      return 0;
    }
    case NM_DBLCLK: {
      NodeData *nd = GetNodeIn(g_hSaved, g_curS);
      if (nd && !nd->folder) { SavedJump(FALSE); return TRUE; }
      return 0;
    }
    case NM_RCLICK: {
      POINT pt;
      TVHITTESTINFO hi;
      GetCursorPos(&pt);
      ScreenToClient(g_hSaved, &pt);
      memset(&hi, 0, sizeof hi);
      hi.pt = pt;
      SendMessageW(g_hSaved, TVM_HITTEST, 0, (LPARAM)&hi);
      if (hi.flags & TVHT_ONITEM) SendMessageW(g_hSaved, TVM_SELECTITEM, TVGN_CARET, (LPARAM)hi.hItem);
      ShowSavedMenu();
      return 0;
    }
    case TVN_BEGINDRAGW: {
      NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
      g_dragS = n->itemNew.hItem;
      g_dragSaved = TRUE;
      g_dragging = TRUE;
      SetCapture(g_hMain);
      return 0;
    }
  }
  return 0;
}

/* ---- действия верхнего уровня ---- */
static void OpenRegedit(BOOL newWin)
{
  wchar_t regedit[MAX_PATH];
  HINSTANCE h;
  GetWindowsDirectoryW(regedit, MAX_PATH);
  wcscat(regedit, L"\\regedit.exe");
  h = ShellExecuteW(NULL, L"open", regedit, newWin ? L"/m" : NULL, NULL, SW_SHOWNORMAL);
  Log(L"Открыть regedit (%ls): код %d", newWin ? L"/m" : L"обычно", (int)(INT_PTR)h);
  if ((INT_PTR)h <= 32) MessageBoxW(g_hMain, L"Не удалось запустить regedit.exe (возможно, вы отменили запрос UAC).", APP_NAME, MB_ICONWARNING);
}

static void MakeSummary(TargetList *tl, wchar_t *out, size_t cap)
{
  if (tl->n == 1) _snwprintf(out, cap - 1, L"Ветка: %ls", tl->t[0].path);
  else _snwprintf(out, cap - 1, L"%ls: %d веток", tl->fromChecks ? L"Отмеченные" : L"Выбранная папка", tl->n);
  out[cap - 1] = 0;
}

static BOOL EnsureDir(const wchar_t *dir)
{
  int r;
  if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) return TRUE;
  r = SHCreateDirectoryExW(NULL, dir, NULL);
  return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}

static void ActSave(void)
{
  TargetList tl;
  ExpDlg *d;
  SaveJob job;
  wchar_t sum[2200], msg[1200];
  if (g_tab != 0 && !g_extraTarget[0]) { MessageBoxW(g_hMain, L"Откройте вкладку «Закладки» и выберите или отметьте ветки.", APP_NAME, MB_ICONINFORMATION); return; }
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  if (tl.n == 0) {
    MessageBoxW(g_hMain, L"Нечего сохранять: выберите ветку (или папку с ветками) либо отметьте ветки флажками.", APP_NAME, MB_ICONINFORMATION);
    free(tl.t);
    return;
  }
  d = (ExpDlg *)calloc(1, sizeof *d);
  d->kind = 0; d->n = tl.n; d->firstKey = tl.t[0].path;
  MakeSummary(&tl, sum, 2200);
  d->summary = sum;
  if (g_tab == 0) {
    /* папка архива по умолчанию - корень */
    d->selDir[0] = 0;
  }
  if (!RunExpDlg(d)) { free(d); free(tl.t); return; }
  memset(&job, 0, sizeof job);
  job.tl = &tl;
  job.useTag = d->useTag; job.combine = d->combine;
  wcsncpy(job.note, d->note, 199);
  if (d->useDate) MakeTimestamp(job.ts, 32);
  wcsncpy(job.dir, d->destDir, MAX_PATH - 1);
  if (!d->toArchive) WritePrivateProfileStringW(L"Paths", L"SaveDir", d->destDir, g_iniFile);
  if (!EnsureDir(job.dir)) {
    MessageBoxW(g_hMain, L"Не удалось создать папку назначения.", APP_NAME, MB_ICONERROR);
    free(d); free(tl.t);
    return;
  }
  RunBusy(SaveWorker, &job, L"Сохранение веток");
  if (job.canceled) _snwprintf(msg, 1199, L"Отменено. Успешно сохранено: %d.", job.ok);
  else if (job.fail == 0) _snwprintf(msg, 1199, L"Готово. Сохранено: %d.\n\nПапка:\n%ls", job.ok, job.dir);
  else _snwprintf(msg, 1199, L"Сохранено: %d, с ошибкой: %d.\n\nПервая ошибка:\n%ls\n\n(Чаще всего это значит, что ветки нет в реестре или нужны права администратора.)", job.ok, job.fail, job.firstErr);
  msg[1199] = 0;
  Log(L"Сохранение: ok=%d fail=%d dir=%ls", job.ok, job.fail, job.dir);
  if (d->toArchive || _wcsnicmp(job.dir, g_savedDir, wcslen(g_savedDir)) == 0) {
    SavedRefresh(job.firstFile[0] ? job.firstFile : NULL);
    if (job.ok > 0) SwitchTab(1);
  }
  MessageBoxW(g_hMain, msg, APP_NAME, job.fail ? MB_ICONWARNING : MB_ICONINFORMATION);
  free(d);
  free(tl.t);
}

static void ActExpBat(void)
{
  TargetList tl;
  ExpDlg *d;
  wchar_t sum[2200], msg[1200];
  int i, made = 0, failed = 0;
  if (g_tab != 0 && !g_extraTarget[0]) { MessageBoxW(g_hMain, L"Откройте вкладку «Закладки» и выберите или отметьте ветки.", APP_NAME, MB_ICONINFORMATION); return; }
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  if (tl.n == 0) {
    MessageBoxW(g_hMain, L"Нечего экспортировать: выберите ветку (или папку с ветками) либо отметьте ветки флажками.", APP_NAME, MB_ICONINFORMATION);
    free(tl.t);
    return;
  }
  d = (ExpDlg *)calloc(1, sizeof *d);
  d->kind = 1; d->n = tl.n; d->firstKey = tl.t[0].path;
  MakeSummary(&tl, sum, 2200);
  d->summary = sum;
  if (!RunExpDlg(d)) { free(d); free(tl.t); return; }
  wcsncpy(g_batDir, d->destDir, MAX_PATH - 1);
  WritePrivateProfileStringW(L"Paths", L"BatDir", g_batDir, g_iniFile);
  if (!EnsureDir(g_batDir)) {
    MessageBoxW(g_hMain, L"Не удалось создать папку.", APP_NAME, MB_ICONERROR);
    free(d); free(tl.t);
    return;
  }
  for (i = 0; i < tl.n; i++) {
    int mode;
    for (mode = 0; mode < 2; mode++) {
      wchar_t name[400], full[MAX_PATH + 16], *text;
      BOOL nw = (mode == 1);
      if (d->batMode == 0 && nw) continue;
      if (d->batMode == 1 && !nw) continue;
      MakeBatName(name, 400, 250 - (int)wcslen(g_batDir) - 1 - 4, nw, tl.t[i].path);
      _snwprintf(full, MAX_PATH + 15, L"%ls\\%ls", g_batDir, name);
      if (d->fBat) {
        text = BuildBat(tl.t[i].path, nw);
        if (text && WriteUtf8File(full, text)) made++; else failed++;
        free(text);
      }
      if (d->fVbs) {
        wchar_t vfull[MAX_PATH + 16];
        wcscpy(vfull, full);
        wcscpy(vfull + wcslen(vfull) - 4, L".vbs");
        text = BuildVbs(tl.t[i].path, nw);
        if (text && WriteUtf16File(vfull, text)) made++; else failed++;
        free(text);
      }
    }
  }
  Log(L"Экспорт bat: создано %d, ошибок %d, папка %ls", made, failed, g_batDir);
  _snwprintf(msg, 1199, L"Создано скриптов: %d%ls.\n\nПапка:\n%ls\n\nОткрыть эту папку?", made, failed ? L" (ошибок: см. лог)" : L"", g_batDir);
  msg[1199] = 0;
  if (MessageBoxW(g_hMain, msg, APP_NAME, MB_YESNO | MB_ICONINFORMATION) == IDYES)
    ShellExecuteW(g_hMain, L"open", g_batDir, NULL, NULL, SW_SHOWNORMAL);
  free(d);
  free(tl.t);
}

/* Экспорт данных для переноса/восстановления. В отличие от старой команды
 * «Экспорт в .bat», здесь создаётся настоящий .reg через reg export, а BAT и
 * VBS являются только удобными запускалками этого файла. */
static void ActExpRestore(void)
{
  TargetList tl;
  int i, made = 0, failed = 0;
  wchar_t msg[1200], ts[32], regFile[MAX_PATH + 16], batFile[MAX_PATH + 16], vbsFile[MAX_PATH + 16];
  memset(&tl, 0, sizeof tl);
  if (g_tab != 0 && !g_extraTarget[0]) { MessageBoxW(g_hMain, L"Откройте вкладку «Закладки» и выберите или отметьте ветки.", APP_NAME, MB_ICONINFORMATION); return; }
  CollectTargets(&tl);
  if (tl.n == 0) {
    MessageBoxW(g_hMain, L"Нечего экспортировать: выберите ветку (или папку с ветками) либо отметьте ветки флажками.", APP_NAME, MB_ICONINFORMATION);
    free(tl.t); return;
  }
  EnsureDir(g_savedDir);
  MakeTimestamp(ts, 32);
  for (i = 0; i < tl.n; i++) {
    wchar_t tag[400], base[700], *text, em[500];
    KeyTag(tl.t[i].path, tag, 400);
    MakeRegName(base, 700, 180, ts, L"восстановление", tag);
    _snwprintf(regFile, MAX_PATH + 15, L"%ls\\%ls.reg", g_savedDir, base);
    UniquePath(regFile, MAX_PATH + 16);
    if (RunRegExport(tl.t[i].path, regFile, em, 500) != 0) { failed++; Log(L"Экспорт восстановления: %ls: %ls", tl.t[i].path, em); continue; }
    wcscpy(batFile, regFile); wcscpy(batFile + wcslen(batFile) - 4, L".bat");
    wcscpy(vbsFile, regFile); wcscpy(vbsFile + wcslen(vbsFile) - 4, L".vbs");
    text = BuildRestoreBat(PathFindFileNameW(regFile));
    if (text && WriteUtf8File(batFile, text)) made++; else failed++;
    free(text);
    text = BuildRestoreVbs(PathFindFileNameW(regFile));
    if (text && WriteUtf16File(vbsFile, text)) made++; else failed++;
    free(text);
  }
  _snwprintf(msg, 1199, L"Создано файлов восстановления: %d%ls.\n\nПапка:\n%ls\n\nОткрыть её?", made, failed ? L" (ошибок: см. keyshelf.log)" : L"", g_savedDir);
  msg[1199] = 0;
  Log(L"Экспорт восстановления: создано %d, ошибок %d, папка %ls", made, failed, g_savedDir);
  if (MessageBoxW(g_hMain, msg, APP_NAME, MB_YESNO | (failed ? MB_ICONWARNING : MB_ICONINFORMATION)) == IDYES)
    ShellExecuteW(g_hMain, L"open", g_savedDir, NULL, NULL, SW_SHOWNORMAL);
  free(tl.t);
}

/* ====================================================================
 *  v0.3: снимки реестра, сравнение «было / стало», отчёты
 * ==================================================================== */
static wchar_t g_snapDir[MAX_PATH], g_repDir[MAX_PATH], g_exclFile[MAX_PATH], g_lastReport[MAX_PATH + 16], g_cmpSummary[900];

typedef struct { wchar_t **roots; int nroots, caproots; wchar_t **excl; int nexcl, capexcl; } Scope;

static void AddStr(wchar_t ***arr, int *n, int *cap, const wchar_t *s)
{
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *arr = (wchar_t **)realloc(*arr, *cap * sizeof(wchar_t *));
  }
  (*arr)[(*n)++] = Dup(s);
}
static void ScAddRoot(Scope *s, const wchar_t *p) { AddStr(&s->roots, &s->nroots, &s->caproots, p); }
static void ScAddExcl(Scope *s, const wchar_t *p) { AddStr(&s->excl, &s->nexcl, &s->capexcl, p); }
static void ScFree(Scope *s)
{
  int i;
  for (i = 0; i < s->nroots; i++) free(s->roots[i]);
  for (i = 0; i < s->nexcl; i++) free(s->excl[i]);
  free(s->roots); free(s->excl);
  memset(s, 0, sizeof *s);
}

static BOOL IsUnderPath(const wchar_t *path, const wchar_t *base)
{
  size_t l = wcslen(base);
  return _wcsnicmp(path, base, l) == 0 && (path[l] == 0 || path[l] == L'\\');
}

static BOOL InScope(const Scope *s, const wchar_t *path)
{
  int i;
  BOOL in = FALSE;
  for (i = 0; i < s->nroots; i++) if (IsUnderPath(path, s->roots[i])) { in = TRUE; break; }
  if (!in) return FALSE;
  for (i = 0; i < s->nexcl; i++) if (IsUnderPath(path, s->excl[i])) return FALSE;
  return TRUE;
}

/* ---- сравнение имён и путей: единый порядок обхода реестра ---- */
static int CmpName(const wchar_t *a, size_t la, const wchar_t *b, size_t lb)
{
  int r = CompareStringOrdinal(a, (int)la, b, (int)lb, TRUE);
  return r == CSTR_LESS_THAN ? -1 : r == CSTR_GREATER_THAN ? 1 : 0;
}

static int CmpKeyPath(const wchar_t *a, const wchar_t *b)
{
  for (;;) {
    const wchar_t *ea = wcschr(a, L'\\'), *eb = wcschr(b, L'\\');
    size_t la = ea ? (size_t)(ea - a) : wcslen(a), lb = eb ? (size_t)(eb - b) : wcslen(b);
    int c = CmpName(a, la, b, lb);
    if (c) return c;
    if (!ea && !eb) return 0;
    if (!ea) return -1;
    if (!eb) return 1;
    a = ea + 1; b = eb + 1;
  }
}

static int QsCmpStr(const void *x, const void *y)
{
  const wchar_t *a = *(wchar_t *const *)x, *b = *(wchar_t *const *)y;
  return CmpName(a, wcslen(a), b, wcslen(b));
}
static int QsCmpPath(const void *x, const void *y) { return CmpKeyPath(*(wchar_t *const *)x, *(wchar_t *const *)y); }

typedef struct { wchar_t *name; DWORD type, size; BYTE *data; } ValEnt;
static int QsCmpVal(const void *x, const void *y)
{
  const ValEnt *a = (const ValEnt *)x, *b = (const ValEnt *)y;
  return CmpName(a->name, wcslen(a->name), b->name, wcslen(b->name));
}

/* ---- экранирование для текстовых строк снимка ---- */
static void wb_esc2(WBuf *b, const wchar_t *s, size_t len)
{
  size_t i;
  for (i = 0; i < len; i++) {
    switch (s[i]) {
      case L'\\': wb_adds(b, L"\\\\"); break;
      case L'\t': wb_adds(b, L"\\t"); break;
      case L'\n': wb_adds(b, L"\\n"); break;
      case L'\r': wb_adds(b, L"\\r"); break;
      default: wb_addc(b, s[i]);
    }
  }
}

static wchar_t *Unesc2(const wchar_t *s, size_t len)
{
  wchar_t *o = (wchar_t *)malloc((len + 1) * sizeof(wchar_t));
  size_t i, n = 0;
  for (i = 0; i < len; i++) {
    if (s[i] == L'\\' && i + 1 < len) {
      i++;
      o[n++] = s[i] == L't' ? L'\t' : s[i] == L'n' ? L'\n' : s[i] == L'r' ? L'\r' : s[i];
    } else o[n++] = s[i];
  }
  o[n] = 0;
  return o;
}

static unsigned long long Hash64(const BYTE *p, DWORD n)
{
  unsigned long long h = 1469598103934665603ULL;
  DWORD i;
  for (i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
  return h;
}

/* текстовое представление данных значения (до 512 байт целиком, дальше - хэш) */
static wchar_t *ValRepr(DWORD type, const BYTE *d, DWORD size)
{
  WBuf b = { 0 };
  wchar_t tmp[64];
  DWORD i;
  if (size > 512) {
    _snwprintf(tmp, 63, L"#%016llX", Hash64(d, size));
    wb_adds(&b, tmp);
    return b.p;
  }
  switch (type) {
    case REG_SZ: case REG_EXPAND_SZ: {
      size_t n = size / 2;
      while (n > 0 && ((const wchar_t *)d)[n - 1] == 0) n--;
      wb_esc2(&b, (const wchar_t *)d, n);
      break;
    }
    case REG_DWORD:
      if (size >= 4) { DWORD v; memcpy(&v, d, 4); _snwprintf(tmp, 63, L"0x%08lX", v); wb_adds(&b, tmp); }
      break;
    case REG_QWORD:
      if (size >= 8) { unsigned long long v; memcpy(&v, d, 8); _snwprintf(tmp, 63, L"0x%016llX", v); wb_adds(&b, tmp); }
      break;
    case REG_MULTI_SZ: {
      const wchar_t *p = (const wchar_t *)d, *end = (const wchar_t *)(d + (size & ~1u));
      BOOL first = TRUE;
      while (p < end && *p) {
        size_t l = wcsnlen(p, (size_t)(end - p));
        if (!first) wb_adds(&b, L" | ");
        wb_esc2(&b, p, l);
        first = FALSE;
        p += l + 1;
      }
      break;
    }
    default:
      for (i = 0; i < size; i++) { _snwprintf(tmp, 8, L"%02X", d[i]); wb_adds(&b, tmp); }
  }
  if (!b.p) b.p = (wchar_t *)calloc(1, sizeof(wchar_t));
  return b.p;
}

static void NowStr(wchar_t *out, size_t cap)
{
  SYSTEMTIME st;
  GetLocalTime(&st);
  _snwprintf(out, cap - 1, L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  out[cap - 1] = 0;
}

/* ---- сканирование реестра в файл снимка ---- */
typedef struct {
  HANDLE f;
  char *buf;
  size_t n, cap;
  DWORD keys, vals, errs;
  const Scope *scope;
  BOOL ioerr, quiet, shallow;
  volatile LONG *cancel;
} ScanCtx;

static void sc_flush(ScanCtx *c)
{
  DWORD w = 0;
  if (c->n) {
    if (!WriteFile(c->f, c->buf, (DWORD)c->n, &w, NULL) || w != c->n) c->ioerr = TRUE;
    c->n = 0;
  }
}

static void sc_line(ScanCtx *c, const wchar_t *w)
{
  int need = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  if (c->n + need + 2 > c->cap) {
    sc_flush(c);
    if ((size_t)need + 2 > c->cap) { c->cap = (size_t)need + 4096; c->buf = (char *)realloc(c->buf, c->cap); }
  }
  WideCharToMultiByte(CP_UTF8, 0, w, -1, c->buf + c->n, need, NULL, NULL);
  c->n += need - 1;
  c->buf[c->n++] = '\n';
}

static HKEY HiveFromName(const wchar_t *full)
{
  if (IsUnderPath(full, L"HKEY_LOCAL_MACHINE")) return HKEY_LOCAL_MACHINE;
  if (IsUnderPath(full, L"HKEY_CURRENT_USER")) return HKEY_CURRENT_USER;
  if (IsUnderPath(full, L"HKEY_CLASSES_ROOT")) return HKEY_CLASSES_ROOT;
  if (IsUnderPath(full, L"HKEY_USERS")) return HKEY_USERS;
  if (IsUnderPath(full, L"HKEY_CURRENT_CONFIG")) return HKEY_CURRENT_CONFIG;
  return NULL;
}

static void ScanKey(ScanCtx *c, HKEY h, const wchar_t *path, int depth)
{
  DWORD nsub = 0, maxsub = 0, nval = 0, maxname = 0, maxdata = 0, i;
  ValEnt *vals = NULL;
  int nv = 0, k;
  WBuf lb = { 0 };
  if (*c->cancel) return;
  if (RegQueryInfoKeyW(h, NULL, NULL, NULL, &nsub, &maxsub, NULL, &nval, &maxname, &maxdata, NULL, NULL) != ERROR_SUCCESS) {
    c->errs++;
    return;
  }
  wb_adds(&lb, L"K\t"); wb_adds(&lb, path);
  sc_line(c, lb.p);
  free(lb.p); lb.p = NULL; lb.n = lb.cap = 0;
  c->keys++;
  if ((c->keys & 255) == 0) SetBusy(L"Веток: %lu, значений: %lu  —  %ls", c->keys, c->vals, path);

  if (nval) {
    wchar_t *nm = (wchar_t *)malloc((maxname + 2) * sizeof(wchar_t));
    DWORD dcap = maxdata + 16;
    BYTE *dt = (BYTE *)malloc(dcap);
    vals = (ValEnt *)calloc(nval, sizeof(ValEnt));
    for (i = 0; i < nval; i++) {
      DWORD nl = maxname + 1, dl = dcap - 8, ty = 0;
      LONG r = RegEnumValueW(h, i, nm, &nl, NULL, &ty, dt, &dl);
      if (r == ERROR_MORE_DATA) {
        dcap = dl + 16;
        dt = (BYTE *)realloc(dt, dcap);
        nl = maxname + 1; dl = dcap - 8;
        r = RegEnumValueW(h, i, nm, &nl, NULL, &ty, dt, &dl);
      }
      if (r == ERROR_NO_MORE_ITEMS) break;
      if (r != ERROR_SUCCESS) continue;
      vals[nv].name = Dup(nm);
      vals[nv].type = ty;
      vals[nv].size = dl;
      vals[nv].data = (BYTE *)malloc(dl + 1);
      memcpy(vals[nv].data, dt, dl);
      nv++;
    }
    free(nm); free(dt);
    qsort(vals, nv, sizeof(ValEnt), QsCmpVal);
    for (k = 0; k < nv; k++) {
      WBuf vb = { 0 };
      wchar_t num[48], *repr = ValRepr(vals[k].type, vals[k].data, vals[k].size);
      wb_adds(&vb, L"V\t");
      wb_esc2(&vb, vals[k].name, wcslen(vals[k].name));
      _snwprintf(num, 47, L"\t%lu\t%lu\t", vals[k].type, vals[k].size);
      wb_adds(&vb, num);
      wb_adds(&vb, repr);
      sc_line(c, vb.p);
      c->vals++;
      free(vb.p); free(repr);
      free(vals[k].name); free(vals[k].data);
    }
    free(vals);
  }

  if (nsub && depth < 500 && !c->shallow) {
    wchar_t **names = (wchar_t **)calloc(nsub, sizeof(wchar_t *));
    wchar_t *nm = (wchar_t *)malloc((maxsub + 2) * sizeof(wchar_t));
    int nn = 0;
    for (i = 0; i < nsub; i++) {
      DWORD nl = maxsub + 1;
      LONG r = RegEnumKeyExW(h, i, nm, &nl, NULL, NULL, NULL, NULL);
      if (r == ERROR_NO_MORE_ITEMS) break;
      if (r != ERROR_SUCCESS) continue;
      names[nn++] = Dup(nm);
    }
    free(nm);
    qsort(names, nn, sizeof(wchar_t *), QsCmpStr);
    for (k = 0; k < nn; k++) {
      size_t cl = wcslen(path) + wcslen(names[k]) + 2, q;
      wchar_t *child = (wchar_t *)malloc(cl * sizeof(wchar_t));
      HKEY sub;
      LONG r;
      _snwprintf(child, cl - 1, L"%ls\\%ls", path, names[k]);
      child[cl - 1] = 0;
      for (q = 0; child[q]; q++) if (child[q] < 32) child[q] = L'?';
      if (*c->cancel) { free(child); free(names[k]); continue; }
      {
        BOOL excluded = FALSE;
        int e;
        for (e = 0; e < c->scope->nexcl; e++) if (IsUnderPath(child, c->scope->excl[e])) { excluded = TRUE; break; }
        if (!excluded && _wcsicmp(child, L"HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet") == 0) excluded = TRUE; /* символическая ссылка на ControlSet001 */
        if (!excluded) {
          r = RegOpenKeyExW(h, names[k], 0, KEY_READ | KEY_WOW64_64KEY, &sub);
          if (r == ERROR_SUCCESS) { ScanKey(c, sub, child, depth + 1); RegCloseKey(sub); }
          else if (r == ERROR_FILE_NOT_FOUND) { /* ветка исчезла во время сканирования */ }
          else {
            WBuf eb = { 0 };
            wb_adds(&eb, L"K\t"); wb_adds(&eb, child);
            sc_line(c, eb.p); sc_line(c, L"X");
            free(eb.p);
            c->keys++; c->errs++;
            if (!c->quiet && c->errs <= 20) Log(L"Нет доступа к ветке (%ld): %ls", r, child);
          }
        }
      }
      free(child);
      free(names[k]);
    }
    free(names);
  }
}

typedef struct {
  Scope scope;
  wchar_t file[MAX_PATH + 16], name[200], start[32];
  DWORD keys, vals, errs;
  BOOL ok, canceled, quiet, shallow;
  volatile LONG *cancel;
} ScanJob;

static void HdrLine(ScanCtx *c, const wchar_t *tag, const wchar_t *val)
{
  WBuf b = { 0 };
  wb_adds(&b, tag);
  wb_addc(&b, L'\t');
  wb_esc2(&b, val, wcslen(val));
  sc_line(c, b.p);
  free(b.p);
}

static BOOL DoScanToFile(ScanJob *j)
{
  ScanCtx c;
  int i;
  wchar_t endt[32], st[96], **sorted;
  memset(&c, 0, sizeof c);
  c.f = CreateFileW(j->file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (c.f == INVALID_HANDLE_VALUE) return FALSE;
  c.cap = 1 << 20;
  c.buf = (char *)malloc(c.cap);
  c.scope = &j->scope;
  c.cancel = j->cancel ? j->cancel : &g_cancel;
  c.quiet = j->quiet;
  c.shallow = j->shallow;
  NowStr(j->start, 32);
  sc_line(&c, L"#KSNAP\t1");
  HdrLine(&c, L"#NAME", j->name);
  HdrLine(&c, L"#TIME", j->start);
  for (i = 0; i < j->scope.nroots; i++) HdrLine(&c, L"#ROOT", j->scope.roots[i]);
  for (i = 0; i < j->scope.nexcl; i++) HdrLine(&c, L"#EXCL", j->scope.excl[i]);
  sc_line(&c, L"#DATA");
  sorted = (wchar_t **)malloc((j->scope.nroots + 1) * sizeof(wchar_t *));
  for (i = 0; i < j->scope.nroots; i++) sorted[i] = j->scope.roots[i];
  qsort(sorted, j->scope.nroots, sizeof(wchar_t *), QsCmpPath);
  for (i = 0; i < j->scope.nroots && !*c.cancel; i++) {
    HKEY hive = HiveFromName(sorted[i]), h;
    const wchar_t *sub;
    LONG r;
    if (!hive || !InScope(&j->scope, sorted[i])) continue;
    sub = wcschr(sorted[i], L'\\');
    sub = sub ? sub + 1 : L"";
    r = RegOpenKeyExW(hive, sub, 0, KEY_READ | KEY_WOW64_64KEY, &h);
    if (r == ERROR_SUCCESS) { ScanKey(&c, h, sorted[i], 0); RegCloseKey(h); }
    else if (r == ERROR_FILE_NOT_FOUND) { /* такой ветки нет: в снимок ничего не пишем */ }
    else {
      WBuf eb = { 0 };
      wb_adds(&eb, L"K\t"); wb_adds(&eb, sorted[i]);
      sc_line(&c, eb.p); sc_line(&c, L"X");
      free(eb.p);
      c.keys++; c.errs++;
      if (!c.quiet) Log(L"Нет доступа к корневой ветке (%ld): %ls", r, sorted[i]);
    }
  }
  free(sorted);
  NowStr(endt, 32);
  HdrLine(&c, L"#END", endt);
  _snwprintf(st, 95, L"%lu\t%lu\t%lu", c.keys, c.vals, c.errs);
  {
    WBuf b = { 0 };
    wb_adds(&b, L"#STATS\t"); wb_adds(&b, st);
    sc_line(&c, b.p);
    free(b.p);
    sc_flush(&c);
  }
  CloseHandle(c.f);
  free(c.buf);
  j->keys = c.keys; j->vals = c.vals; j->errs = c.errs;
  j->canceled = *c.cancel != 0;
  j->ok = !c.ioerr && !j->canceled;
  if (!j->ok) DeleteFileW(j->file);
  if (!j->quiet) Log(L"Снимок: %ls, веток %lu, значений %lu, ошибок доступа %lu, итог %ls", j->file, c.keys, c.vals, c.errs, j->ok ? L"ok" : L"сбой/отмена");
  return j->ok;
}

static DWORD WINAPI ScanWorker(LPVOID p)
{
  DoScanToFile((ScanJob *)p);
  SetBusy(L"Готово");
  return 0;
}

/* ---- сведения о снимках ---- */
typedef struct {
  wchar_t file[MAX_PATH + 16], name[200], start[32], end[32], rootsText[600];
  DWORD keys, vals, errs;
  unsigned long long bytes;
  BOOL valid, complete;
} SnapInfo;

static SnapInfo *g_snaps;
static int g_nsnaps;

/* разбор строк заголовка; sc может быть NULL */
static void ParseHdr(const wchar_t *text, SnapInfo *si, Scope *sc, BOOL stopAtData)
{
  const wchar_t *p = text;
  while (*p) {
    const wchar_t *eol = p, *tab;
    size_t tl;
    while (*eol && *eol != L'\n') eol++;
    tab = p;
    while (tab < eol && *tab != L'\t') tab++;
    tl = (size_t)(tab - p);
    if (tl == 5 && !wcsncmp(p, L"#DATA", 5)) { if (stopAtData) return; }
    else if (tab < eol || tl) {
      size_t vl = (size_t)(eol - (tab < eol ? tab + 1 : eol));
      const wchar_t *vs = tab < eol ? tab + 1 : eol;
      if (vl && vs[vl - 1] == L'\r') vl--;
      if (tl == 5 && !wcsncmp(p, L"#NAME", 5)) { wchar_t *v = Unesc2(vs, vl); wcsncpy(si->name, v, 199); si->name[199] = 0; free(v); }
      else if (tl == 5 && !wcsncmp(p, L"#TIME", 5)) { wcsncpy(si->start, vs, vl < 31 ? vl : 31); si->start[vl < 31 ? vl : 31] = 0; }
      else if (tl == 4 && !wcsncmp(p, L"#END", 4)) { wcsncpy(si->end, vs, vl < 31 ? vl : 31); si->end[vl < 31 ? vl : 31] = 0; si->complete = TRUE; }
      else if (tl == 6 && !wcsncmp(p, L"#STATS", 6)) {
        wchar_t tmp[96];
        size_t n = vl < 95 ? vl : 95;
        wcsncpy(tmp, vs, n); tmp[n] = 0;
        swscanf(tmp, L"%lu\t%lu\t%lu", &si->keys, &si->vals, &si->errs);
      }
      else if (tl == 5 && !wcsncmp(p, L"#ROOT", 5)) {
        wchar_t *v = Unesc2(vs, vl);
        if (sc) ScAddRoot(sc, v);
        if (wcslen(si->rootsText) + wcslen(v) + 4 < 599) { if (si->rootsText[0]) wcscat(si->rootsText, L"; "); wcscat(si->rootsText, v); }
        free(v);
      }
      else if (tl == 5 && !wcsncmp(p, L"#EXCL", 5)) { if (sc) { wchar_t *v = Unesc2(vs, vl); ScAddExcl(sc, v); free(v); } }
    }
    p = *eol ? eol + 1 : eol;
  }
}

static BYTE *ReadRange(const wchar_t *file, unsigned long long off, DWORD len, DWORD *got)
{
  HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  LARGE_INTEGER li;
  BYTE *b;
  DWORD rd = 0;
  if (h == INVALID_HANDLE_VALUE) return NULL;
  li.QuadPart = (LONGLONG)off;
  SetFilePointerEx(h, li, NULL, FILE_BEGIN);
  b = (BYTE *)malloc(len + 4);
  if (!ReadFile(h, b, len, &rd, NULL)) { free(b); CloseHandle(h); return NULL; }
  CloseHandle(h);
  b[rd] = b[rd + 1] = b[rd + 2] = b[rd + 3] = 0;
  *got = rd;
  return b;
}

static BOOL ReadSnapInfo(const wchar_t *file, SnapInfo *si)
{
  WIN32_FILE_ATTRIBUTE_DATA fa;
  DWORD got;
  BYTE *raw;
  wchar_t *w;
  memset(si, 0, sizeof *si);
  wcsncpy(si->file, file, MAX_PATH + 15);
  if (!GetFileAttributesExW(file, GetFileExInfoStandard, &fa)) return FALSE;
  si->bytes = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
  raw = ReadRange(file, 0, 65536, &got);
  if (!raw) return FALSE;
  w = Utf8ToWide(raw, got);
  free(raw);
  if (wcsncmp(w, L"#KSNAP", 6) != 0) { free(w); return FALSE; }
  ParseHdr(w, si, NULL, TRUE);
  free(w);
  if (si->bytes > 2048) raw = ReadRange(file, si->bytes - 2048, 2048, &got);
  else raw = ReadRange(file, 0, 2048, &got);
  if (raw) {
    w = Utf8ToWide(raw, got);
    free(raw);
    {
      SnapInfo tail;
      memset(&tail, 0, sizeof tail);
      ParseHdr(w, &tail, NULL, FALSE);
      si->complete = tail.complete;
      wcscpy(si->end, tail.end);
      si->keys = tail.keys; si->vals = tail.vals; si->errs = tail.errs;
    }
    free(w);
  }
  si->valid = TRUE;
  return TRUE;
}

static BOOL LoadScope(const wchar_t *file, Scope *sc, SnapInfo *si)
{
  DWORD got;
  BYTE *raw = ReadRange(file, 0, 1u << 20, &got);
  wchar_t *w;
  SnapInfo tmp;
  if (!raw) return FALSE;
  w = Utf8ToWide(raw, got);
  free(raw);
  memset(&tmp, 0, sizeof tmp);
  if (wcsncmp(w, L"#KSNAP", 6) != 0) { free(w); return FALSE; }
  ParseHdr(w, si ? si : &tmp, sc, TRUE);
  free(w);
  return TRUE;
}

static int QsCmpSnap(const void *a, const void *b) { return wcscmp(((const SnapInfo *)a)->start, ((const SnapInfo *)b)->start); }

static void SnapRefreshUI(void);

static void SnapListRefresh(void)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wchar_t pat[MAX_PATH + 8], full[MAX_PATH + 24];
  int i, cap = 0;
  free(g_snaps);
  g_snaps = NULL;
  g_nsnaps = 0;
  CreateDirectoryW(g_snapDir, NULL);
  _snwprintf(pat, MAX_PATH + 7, L"%ls\\*.ksn", g_snapDir);
  h = FindFirstFileW(pat, &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      SnapInfo si;
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
      _snwprintf(full, MAX_PATH + 23, L"%ls\\%ls", g_snapDir, fd.cFileName);
      if (!ReadSnapInfo(full, &si)) continue;
      if (g_nsnaps == cap) { cap = cap ? cap * 2 : 32; g_snaps = (SnapInfo *)realloc(g_snaps, cap * sizeof(SnapInfo)); }
      g_snaps[g_nsnaps++] = si;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  if (g_nsnaps > 1) qsort(g_snaps, g_nsnaps, sizeof(SnapInfo), QsCmpSnap);
  ListView_DeleteAllItems(g_hSnapLV);
  for (i = 0; i < g_nsnaps; i++) {
    LVITEMW it;
    wchar_t num[32];
    memset(&it, 0, sizeof it);
    it.mask = LVIF_TEXT; it.iItem = i; it.pszText = g_snaps[i].start;
    ListView_InsertItem(g_hSnapLV, &it);
    ListView_SetItemText(g_hSnapLV, i, 1, g_snaps[i].name);
    _snwprintf(num, 31, L"%lu", g_snaps[i].keys);
    ListView_SetItemText(g_hSnapLV, i, 2, num);
    _snwprintf(num, 31, L"%lu", g_snaps[i].vals);
    ListView_SetItemText(g_hSnapLV, i, 3, num);
  }
  SnapRefreshUI();
}

/* ---- читатель снимка (поблочно: ветка и её значения) ---- */
typedef struct { FILE *f; char *buf; wchar_t *wl; BOOL have; } Reader;
typedef struct { wchar_t *name; DWORD type, size; wchar_t *repr; } ValLine;
typedef struct { wchar_t *path; ValLine *v; int nv, cap; BOOL unreadable; } KBlock;

static BOOL RdNextLine(Reader *r)
{
  size_t n;
  if (!fgets(r->buf, 65536, r->f)) return FALSE;
  n = strlen(r->buf);
  while (n > 0 && (r->buf[n - 1] == '\n' || r->buf[n - 1] == '\r')) r->buf[--n] = 0;
  MultiByteToWideChar(CP_UTF8, 0, r->buf, -1, r->wl, 65536);
  r->wl[65535] = 0;
  return TRUE;
}

static BOOL RdOpen(Reader *r, const wchar_t *file)
{
  memset(r, 0, sizeof *r);
  r->f = _wfopen(file, L"rb");
  if (!r->f) return FALSE;
  setvbuf(r->f, NULL, _IOFBF, 1 << 20);
  r->buf = (char *)malloc(65536);
  r->wl = (wchar_t *)malloc(65536 * sizeof(wchar_t));
  while (RdNextLine(r)) if (!wcscmp(r->wl, L"#DATA")) return TRUE;
  return FALSE;
}

static void RdClose(Reader *r)
{
  if (r->f) fclose(r->f);
  free(r->buf); free(r->wl);
  memset(r, 0, sizeof *r);
}

static void FreeBlock(KBlock *b)
{
  int i;
  for (i = 0; i < b->nv; i++) { free(b->v[i].name); free(b->v[i].repr); }
  free(b->v); free(b->path);
  memset(b, 0, sizeof *b);
}

static BOOL RdBlock(Reader *r, KBlock *b)
{
  memset(b, 0, sizeof *b);
  if (!r->have) { if (!RdNextLine(r)) return FALSE; }
  r->have = FALSE;
  if (r->wl[0] != L'K' || r->wl[1] != L'\t') return FALSE;
  b->path = Dup(r->wl + 2);
  while (RdNextLine(r)) {
    if (r->wl[0] == L'V' && r->wl[1] == L'\t') {
      wchar_t *p = r->wl + 2, *t1, *t2, *t3;
      ValLine *v;
      t1 = wcschr(p, L'\t');
      if (!t1) continue;
      t2 = wcschr(t1 + 1, L'\t');
      if (!t2) continue;
      t3 = wcschr(t2 + 1, L'\t');
      if (!t3) continue;
      if (b->nv == b->cap) { b->cap = b->cap ? b->cap * 2 : 8; b->v = (ValLine *)realloc(b->v, b->cap * sizeof(ValLine)); }
      v = &b->v[b->nv++];
      v->name = Unesc2(p, (size_t)(t1 - p));
      v->type = (DWORD)wcstoul(t1 + 1, NULL, 10);
      v->size = (DWORD)wcstoul(t2 + 1, NULL, 10);
      v->repr = Dup(t3 + 1);
    } else if (r->wl[0] == L'X') b->unreadable = TRUE;
    else { r->have = TRUE; break; }
  }
  return TRUE;
}

/* ---- результат сравнения ---- */
enum { DK_KEYADD = 1, DK_KEYDEL, DK_VALADD, DK_VALDEL, DK_VALCHG };
typedef struct { int kind; wchar_t *key, *name, *o, *n; } DiffItem;
static DiffItem *g_diff;
static int g_ndiff, g_capdiff;
static BOOL g_diffTrunc;
static int g_cnt[6];
static wchar_t g_cmpA[260], g_cmpB[260], g_cmpTimeA[32], g_cmpTimeB[32], g_cmpWhen[32];

static void FreeDiff(void)
{
  int i;
  for (i = 0; i < g_ndiff; i++) { free(g_diff[i].key); free(g_diff[i].name); free(g_diff[i].o); free(g_diff[i].n); }
  free(g_diff);
  g_diff = NULL; g_ndiff = g_capdiff = 0; g_diffTrunc = FALSE;
  memset(g_cnt, 0, sizeof g_cnt);
}

static BOOL g_sinkActive;
static DiffItem *g_sink;
static int g_nsink, g_capsink;

static void AddDiff(int kind, const wchar_t *key, const wchar_t *name, const wchar_t *o, const wchar_t *n)
{
  DiffItem *d;
  if (g_sinkActive) {
    if (g_nsink >= 100000) return;
    if (g_nsink == g_capsink) { g_capsink = g_capsink ? g_capsink * 2 : 256; g_sink = (DiffItem *)realloc(g_sink, g_capsink * sizeof(DiffItem)); }
    d = &g_sink[g_nsink++];
    d->kind = kind; d->key = Dup(key); d->name = name ? Dup(name) : NULL; d->o = o ? Dup(o) : NULL; d->n = n ? Dup(n) : NULL;
    return;
  }
  g_cnt[kind]++;
  if (g_ndiff >= 300000) { g_diffTrunc = TRUE; return; }
  if (g_ndiff == g_capdiff) { g_capdiff = g_capdiff ? g_capdiff * 2 : 1024; g_diff = (DiffItem *)realloc(g_diff, g_capdiff * sizeof(DiffItem)); }
  d = &g_diff[g_ndiff++];
  d->kind = kind;
  d->key = Dup(key);
  d->name = name ? Dup(name) : NULL;
  d->o = o ? Dup(o) : NULL;
  d->n = n ? Dup(n) : NULL;
}

static const wchar_t *TypeName(DWORD t, wchar_t *tmp)
{
  switch (t) {
    case 0: return L"REG_NONE"; case 1: return L"REG_SZ"; case 2: return L"REG_EXPAND_SZ"; case 3: return L"REG_BINARY";
    case 4: return L"REG_DWORD"; case 5: return L"REG_DWORD_BIG_ENDIAN"; case 6: return L"REG_LINK"; case 7: return L"REG_MULTI_SZ";
    case 11: return L"REG_QWORD";
  }
  _snwprintf(tmp, 31, L"REG_(%lu)", t);
  tmp[31] = 0;
  return tmp;
}

static wchar_t *FmtVal(const ValLine *v)
{
  WBuf b = { 0 };
  wchar_t tmp[64], *un, *q;
  wb_adds(&b, TypeName(v->type, tmp));
  wb_adds(&b, L"  ");
  if (v->size > 512) {
    _snwprintf(tmp, 63, L"(данные %lu байт, хэш %ls)", v->size, v->repr + 1);
    wb_adds(&b, tmp);
  } else {
    un = Unesc2(v->repr, wcslen(v->repr));
    for (q = un; *q; q++) if (*q == L'\r' || *q == L'\n' || *q == L'\t') *q = L' ';
    if (v->type == REG_SZ || v->type == REG_EXPAND_SZ || v->type == REG_MULTI_SZ) {
      wb_addc(&b, L'"'); wb_adds(&b, un); wb_addc(&b, L'"');
    } else if (wcslen(un) > 160) {
      wchar_t cut[170];
      wcsncpy(cut, un, 160); cut[160] = 0;
      wb_adds(&b, cut); wb_adds(&b, L"...");
    } else wb_adds(&b, un);
    free(un);
  }
  return b.p;
}

static BOOL InScopeBoth(const Scope *a, const Scope *b, const wchar_t *path) { return InScope(a, path) && InScope(b, path); }

static void ListBlockAs(KBlock *k, int keyKind, int valKind)
{
  int i;
  AddDiff(keyKind, k->path, NULL, NULL, NULL);
  for (i = 0; i < k->nv; i++) {
    wchar_t *s = FmtVal(&k->v[i]);
    if (valKind == DK_VALDEL) AddDiff(valKind, k->path, k->v[i].name, s, NULL);
    else AddDiff(valKind, k->path, k->v[i].name, NULL, s);
    free(s);
  }
}

static void CompareBlocks(KBlock *a, KBlock *b)
{
  int i = 0, j = 0;
  if (a->unreadable || b->unreadable) return;
  while (i < a->nv || j < b->nv) {
    int c;
    if (i >= a->nv) c = 1; else if (j >= b->nv) c = -1;
    else c = CmpName(a->v[i].name, wcslen(a->v[i].name), b->v[j].name, wcslen(b->v[j].name));
    if (c < 0) { wchar_t *s = FmtVal(&a->v[i]); AddDiff(DK_VALDEL, a->path, a->v[i].name, s, NULL); free(s); i++; }
    else if (c > 0) { wchar_t *s = FmtVal(&b->v[j]); AddDiff(DK_VALADD, a->path, b->v[j].name, NULL, s); free(s); j++; }
    else {
      if (a->v[i].type != b->v[j].type || a->v[i].size != b->v[j].size || wcscmp(a->v[i].repr, b->v[j].repr) != 0) {
        wchar_t *so = FmtVal(&a->v[i]), *sn = FmtVal(&b->v[j]);
        AddDiff(DK_VALCHG, a->path, a->v[i].name, so, sn);
        free(so); free(sn);
      }
      i++; j++;
    }
  }
}

static void MergeDiff(Reader *ra, Reader *rb, const Scope *sa, const Scope *sb)
{
  KBlock a, b;
  BOOL okA = RdBlock(ra, &a), okB = RdBlock(rb, &b);
  DWORD n = 0;
  while ((okA || okB) && !g_cancel) {
    int c;
    if (!okA) c = 1; else if (!okB) c = -1; else c = CmpKeyPath(a.path, b.path);
    if (!g_sinkActive && (++n & 1023) == 0) SetBusy(L"Сравнение: обработано веток %lu, различий %d", n, g_cnt[1] + g_cnt[2] + g_cnt[3] + g_cnt[4] + g_cnt[5]);
    if (c < 0) {
      if (InScopeBoth(sa, sb, a.path) && !a.unreadable) ListBlockAs(&a, DK_KEYDEL, DK_VALDEL);
      FreeBlock(&a); okA = RdBlock(ra, &a);
    } else if (c > 0) {
      if (InScopeBoth(sa, sb, b.path) && !b.unreadable) ListBlockAs(&b, DK_KEYADD, DK_VALADD);
      FreeBlock(&b); okB = RdBlock(rb, &b);
    } else {
      if (InScopeBoth(sa, sb, a.path)) CompareBlocks(&a, &b);
      FreeBlock(&a); FreeBlock(&b);
      okA = RdBlock(ra, &a); okB = RdBlock(rb, &b);
    }
  }
  if (okA) FreeBlock(&a);
  if (okB) FreeBlock(&b);
}

typedef struct {
  wchar_t fileA[MAX_PATH + 16], fileB[MAX_PATH + 16];
  BOOL vsCurrent;
  wchar_t tmpFile[MAX_PATH + 16], curName[200];
  int result; /* 0 ошибка, 1 готово, 2 отмена */
  wchar_t err[300];
} CmpJob;

static DWORD WINAPI CompareWorker(LPVOID p)
{
  CmpJob *j = (CmpJob *)p;
  Scope sa, sb;
  SnapInfo ia, ib;
  Reader ra, rb;
  memset(&sa, 0, sizeof sa); memset(&sb, 0, sizeof sb);
  memset(&ia, 0, sizeof ia); memset(&ib, 0, sizeof ib);
  j->result = 0;
  if (!LoadScope(j->fileA, &sa, &ia)) { _snwprintf(j->err, 299, L"Не удалось прочитать снимок:\n%ls", j->fileA); return 0; }
  if (j->vsCurrent) {
    ScanJob *sj = (ScanJob *)calloc(1, sizeof *sj);
    int i;
    for (i = 0; i < sa.nroots; i++) ScAddRoot(&sj->scope, sa.roots[i]);
    for (i = 0; i < sa.nexcl; i++) ScAddExcl(&sj->scope, sa.excl[i]);
    wcscpy(sj->file, j->tmpFile);
    wcscpy(sj->name, j->curName);
    SetBusy(L"Снимок текущего состояния...");
    if (!DoScanToFile(sj)) {
      j->result = g_cancel ? 2 : 0;
      if (!g_cancel) _snwprintf(j->err, 299, L"Не удалось сделать снимок текущего состояния.");
      ScFree(&sj->scope); free(sj); ScFree(&sa);
      return 0;
    }
    wcscpy(j->fileB, j->tmpFile);
    wcscpy(g_cmpTimeB, sj->start);
    ScFree(&sj->scope); free(sj);
  }
  if (!LoadScope(j->fileB, &sb, &ib)) { _snwprintf(j->err, 299, L"Не удалось прочитать снимок:\n%ls", j->fileB); ScFree(&sa); return 0; }
  wcsncpy(g_cmpA, ia.name, 259); wcsncpy(g_cmpTimeA, ia.start, 31);
  if (!j->vsCurrent) { wcsncpy(g_cmpB, ib.name, 259); wcsncpy(g_cmpTimeB, ib.start, 31); }
  if (!RdOpen(&ra, j->fileA)) { _snwprintf(j->err, 299, L"Не удалось открыть снимок."); ScFree(&sa); ScFree(&sb); return 0; }
  if (!RdOpen(&rb, j->fileB)) { RdClose(&ra); _snwprintf(j->err, 299, L"Не удалось открыть снимок."); ScFree(&sa); ScFree(&sb); return 0; }
  EnterCriticalSection(&g_mergeCs);
  MergeDiff(&ra, &rb, &sa, &sb);
  LeaveCriticalSection(&g_mergeCs);
  RdClose(&ra); RdClose(&rb);
  ScFree(&sa); ScFree(&sb);
  j->result = g_cancel ? 2 : 1;
  SetBusy(L"Готово");
  return 0;
}

/* ---- отчёт ---- */
static const wchar_t *KindLabel(int k)
{
  switch (k) {
    case DK_KEYADD: return L"Добавлена ветка"; case DK_KEYDEL: return L"Удалена ветка";
    case DK_VALADD: return L"Добавлено значение"; case DK_VALDEL: return L"Удалено значение"; case DK_VALCHG: return L"Изменено значение";
  }
  return L"";
}

static BOOL WriteUtf8Bom(const wchar_t *file, const wchar_t *text)
{
  int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
  char *u = (char *)malloc(n + 4);
  HANDLE h;
  DWORD w = 0;
  BOOL ok;
  static const BYTE bom[3] = { 0xEF, 0xBB, 0xBF };
  WideCharToMultiByte(CP_UTF8, 0, text, -1, u, n, NULL, NULL);
  h = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) { free(u); return FALSE; }
  ok = WriteFile(h, bom, 3, &w, NULL) && WriteFile(h, u, (DWORD)(n - 1), &w, NULL);
  CloseHandle(h);
  free(u);
  return ok;
}

static void BuildSummary(wchar_t *out, size_t cap)
{
  _snwprintf(out, cap - 1, L"Добавлено веток: %d, удалено веток: %d. Значений: добавлено %d, удалено %d, изменено %d.%ls",
             g_cnt[DK_KEYADD], g_cnt[DK_KEYDEL], g_cnt[DK_VALADD], g_cnt[DK_VALDEL], g_cnt[DK_VALCHG],
             g_diffTrunc ? L" (в списке показаны первые 300000 различий)" : L"");
  out[cap - 1] = 0;
}

static BOOL WriteReport(const wchar_t *file)
{
  WBuf b = { 0 };
  wchar_t tmp[1200], sum[600];
  int i;
  const wchar_t *lastKey = NULL;
  wb_adds(&b, L"Key Shelf Reg Jumper — отчёт сравнения реестра\r\n");
  _snwprintf(tmp, 1199, L"Отчёт создан: %ls\r\n", g_cmpWhen); wb_adds(&b, tmp);
  _snwprintf(tmp, 1199, L"Было  (эталон):  %ls  [снимок от %ls]\r\n", g_cmpA, g_cmpTimeA); wb_adds(&b, tmp);
  _snwprintf(tmp, 1199, L"Стало (сравнение): %ls  [состояние на %ls]\r\n", g_cmpB, g_cmpTimeB); wb_adds(&b, tmp);
  BuildSummary(sum, 600);
  wb_adds(&b, L"Итого: "); wb_adds(&b, sum);
  wb_adds(&b, L"\r\n================================================================\r\n\r\n");
  for (i = 0; i < g_ndiff; i++) {
    DiffItem *d = &g_diff[i];
    if (!lastKey || wcscmp(lastKey, d->key) != 0) {
      const wchar_t *hdr = d->kind == DK_KEYADD ? L"[ДОБАВЛЕНА ВЕТКА]" : d->kind == DK_KEYDEL ? L"[УДАЛЕНА ВЕТКА]" : L"[ИЗМЕНЕНА ВЕТКА]";
      wb_adds(&b, L"\r\n"); wb_adds(&b, hdr); wb_addc(&b, L' '); wb_adds(&b, d->key); wb_adds(&b, L"\r\n");
      lastKey = d->key;
    }
    if (d->kind == DK_KEYADD || d->kind == DK_KEYDEL) continue;
    {
      const wchar_t *nm = d->name && d->name[0] ? d->name : L"(по умолчанию)";
      if (d->kind == DK_VALADD) { wb_adds(&b, L"  + Значение: "); wb_adds(&b, nm); wb_adds(&b, L"\r\n      Стало: "); wb_adds(&b, d->n ? d->n : L""); wb_adds(&b, L"\r\n"); }
      else if (d->kind == DK_VALDEL) { wb_adds(&b, L"  - Значение: "); wb_adds(&b, nm); wb_adds(&b, L"\r\n      Было:  "); wb_adds(&b, d->o ? d->o : L""); wb_adds(&b, L"\r\n"); }
      else { wb_adds(&b, L"  ~ Значение: "); wb_adds(&b, nm); wb_adds(&b, L"\r\n      Было:  "); wb_adds(&b, d->o ? d->o : L""); wb_adds(&b, L"\r\n      Стало: "); wb_adds(&b, d->n ? d->n : L""); wb_adds(&b, L"\r\n"); }
    }
  }
  if (g_diffTrunc) wb_adds(&b, L"\r\n... отчёт обрезан: слишком много различий (показаны первые 300000).\r\n");
  if (g_ndiff == 0) wb_adds(&b, L"Различий не найдено.\r\n");
  {
    BOOL ok = WriteUtf8Bom(file, b.p ? b.p : L"");
    free(b.p);
    return ok;
  }
}

/* ---- интерфейс вкладки «Сравнение» ---- */
static void SnapSelected(int *idx, int *n)
{
  int i = -1, c = 0;
  while ((i = ListView_GetNextItem(g_hSnapLV, i, LVNI_SELECTED)) >= 0) { if (c < 2) idx[c] = i; c++; }
  *n = c;
}

static void SnapRefreshUI(void)
{
  int idx[2] = { -1, -1 }, n = 0;
  wchar_t info[1800], tmp[900];
  SnapSelected(idx, &n);
  info[0] = 0;
  if (n == 0) wcscpy(info, L"Выберите снимок. Один снимок — сравнить с текущим состоянием реестра, два снимка — сравнить между собой.");
  else if (n == 1 && idx[0] < g_nsnaps) {
    SnapInfo *s = &g_snaps[idx[0]];
    _snwprintf(info, 1799, L"Снимок: %ls\r\nСоздан: %ls, завершён: %ls%ls\r\nВеток: %lu, значений: %lu, без доступа: %lu\r\nОбласти: %ls",
               s->name, s->start, s->complete ? s->end : L"(не завершён)", L"", s->keys, s->vals, s->errs, s->rootsText);
  } else if (n == 2 && idx[0] < g_nsnaps && idx[1] < g_nsnaps) {
    _snwprintf(info, 1799, L"Сравнение двух снимков:\r\n%ls (%ls)  →  %ls (%ls)", g_snaps[idx[0]].name, g_snaps[idx[0]].start, g_snaps[idx[1]].name, g_snaps[idx[1]].start);
  } else wcscpy(info, L"Выберите один или два снимка.");
  if (g_cmpSummary[0]) { _snwprintf(tmp, 899, L"\r\n\r\nПоследнее сравнение: %ls", g_cmpSummary); wcsncat(info, tmp, 1799 - wcslen(info)); }
  info[1799] = 0;
  SetWindowTextW(g_hSnapInfo, info);
  {
    wchar_t cnt[100];
    _snwprintf(cnt, 99, L"Снимков: %d", g_nsnaps);
    if (g_tab == 2) SetWindowTextW(g_hCount, cnt);
  }
  if (g_tab == 2) {
    EnableWindow(g_hBtnJumpNew, n == 1 || n == 2);
    EnableWindow(g_hBtnX[0], g_lastReport[0] != 0);
    EnableWindow(g_hBtnX[2], n >= 1);
  }
}

static void DiffViewRefresh(void)
{
  ListView_SetItemCountEx(g_hDiffLV, g_ndiff, 0);
  InvalidateRect(g_hDiffLV, NULL, TRUE);
}

static LRESULT DiffLvNotify(NMHDR *nh, LPARAM lp)
{
  if (nh->code == LVN_GETDISPINFOW) {
    NMLVDISPINFOW *di = (NMLVDISPINFOW *)lp;
    int i = di->item.iItem;
    if ((di->item.mask & LVIF_TEXT) && i >= 0 && i < g_ndiff) {
      DiffItem *d = &g_diff[i];
      switch (di->item.iSubItem) {
        case 0: di->item.pszText = (LPWSTR)KindLabel(d->kind); break;
        case 1: di->item.pszText = d->key; break;
        case 2: di->item.pszText = d->name ? (d->name[0] ? d->name : (LPWSTR)L"(по умолчанию)") : (LPWSTR)L""; break;
        case 3: di->item.pszText = d->o ? d->o : (LPWSTR)L""; break;
        case 4: di->item.pszText = d->n ? d->n : (LPWSTR)L""; break;
      }
    }
  }
  return 0;
}

static LRESULT SnapLvNotify(NMHDR *nh, LPARAM lp)
{
  (void)lp;
  if (nh->code == LVN_ITEMCHANGED) { SnapRefreshUI(); return 0; }
  if (nh->code == NM_DBLCLK) { PostMessageW(g_hMain, WM_COMMAND, IDM_SNAPCMP, 0); return 0; }
  return 0;
}

/* ---- диалог «Сделать снимок» ---- */
typedef struct {
  HWND hwnd, eName, cBook, cHklm, cHkcu, cHku, eManual, cExcl;
  int nBook, mode;
  BOOL done, ok, useBook, hklm, hkcu, hku, useExcl;
  wchar_t name[200];
  wchar_t *manual;
} SnapDlg;

static LRESULT CALLBACK SnapProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  SnapDlg *d = (SnapDlg *)GetWindowLongPtrW(h, GWLP_USERDATA);
  switch (m) {
    case WM_CREATE: {
      CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
      int y = 8, W = 544;
      wchar_t t[200];
      d = (SnapDlg *)cs->lpCreateParams;
      SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
      d->hwnd = h;
      Mk(h, L"STATIC", d->mode ? L"Название сеанса (необязательно):" : L"Название снимка (например, «Эталон до установки»):", 0, 8, y, W, 16, 90, 0); y += 18;
      d->eName = Mk(h, L"EDIT", L"Снимок", WS_TABSTOP | ES_AUTOHSCROLL, 8, y, W, 22, IDS_NAME, WS_EX_CLIENTEDGE); y += 32;
      SendMessageW(d->eName, EM_LIMITTEXT, 100, 0);
      if (g_extraTarget[0]) _snwprintf(t, 199, L"Ветка из regedit: %.150ls", g_extraTarget);
      else _snwprintf(t, 199, L"Ветки из закладок (отмеченные или выбранная): %d шт.", d->nBook);
      d->cBook = Mk(h, L"BUTTON", t, WS_TABSTOP | BS_AUTOCHECKBOX, 8, y, W, 20, IDS_BOOK, 0); y += 28;
      if (d->nBook > 0) SendMessageW(d->cBook, BM_SETCHECK, BST_CHECKED, 0); else EnableWindow(d->cBook, FALSE);
      Mk(h, L"STATIC", d->mode ? L"Целые разделы реестра (нагрузка высокая: при любом изменении раздел пересканируется):" : L"Целые разделы реестра (долго: от десятков секунд до нескольких минут):", 0, 8, y, W, 16, 91, 0); y += 20;
      d->cHklm = Mk(h, L"BUTTON", L"HKEY_LOCAL_MACHINE (настройки компьютера, службы, программы)", WS_TABSTOP | BS_AUTOCHECKBOX, 24, y, W - 16, 20, IDS_HKLM, 0); y += 22;
      d->cHkcu = Mk(h, L"BUTTON", L"HKEY_CURRENT_USER (настройки текущего пользователя, автозагрузка)", WS_TABSTOP | BS_AUTOCHECKBOX, 24, y, W - 16, 20, IDS_HKCU, 0); y += 22;
      d->cHku = Mk(h, L"BUTTON", L"HKEY_USERS (все профили пользователей)", WS_TABSTOP | BS_AUTOCHECKBOX, 24, y, W - 16, 20, IDS_HKU, 0); y += 30;
      Mk(h, L"STATIC", L"Дополнительные ветки (по одной в строке):", 0, 8, y, W, 16, 92, 0); y += 18;
      d->eManual = Mk(h, L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 8, y, W, 80, IDS_MANUAL, WS_EX_CLIENTEDGE); y += 90;
      d->cExcl = Mk(h, L"BUTTON", L"Не учитывать «шумные» ветки (список в файле snapshot_exclude.txt)", WS_TABSTOP | BS_AUTOCHECKBOX, 8, y, W - 120, 20, IDS_EXCL, 0);
      SendMessageW(d->cExcl, BM_SETCHECK, BST_CHECKED, 0);
      Mk(h, L"BUTTON", L"Изменить список…", WS_TABSTOP, 8 + W - 112, y - 3, 112, 26, IDS_EDITEXCL, 0); y += 40;
      if (d->mode == 2) {
        EnableWindow(d->cHklm, FALSE); EnableWindow(d->cHkcu, FALSE); EnableWindow(d->cHku, FALSE);
        SetWindowTextW(d->cExcl, L"Следить и за вложенными ветками (вся ветка, а не только сам ключ)");
        ShowWindow(GetDlgItem(h, IDS_EDITEXCL), SW_HIDE);
        SetWindowTextW(d->eName, L"-"); EnableWindow(d->eName, FALSE);
      }
      Mk(h, L"BUTTON", d->mode == 2 ? L"Добавить в список" : d->mode ? L"Начать наблюдение" : L"Сделать снимок", WS_TABSTOP | BS_DEFPUSHBUTTON, 8 + W - 200, y, 110, 28, IDOK, 0);
      Mk(h, L"BUTTON", L"Отмена", WS_TABSTOP, 8 + W - 82, y, 82, 28, IDCANCEL, 0);
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wp);
      if (!d) break;
      if (id == IDS_EDITEXCL) { wchar_t a[MAX_PATH + 8]; _snwprintf(a, MAX_PATH + 7, L"\"%ls\"", g_exclFile); ShellExecuteW(h, L"open", L"notepad.exe", a, NULL, SW_SHOWNORMAL); return 0; }
      if (id == IDOK) {
        int len;
        GetWindowTextW(d->eName, d->name, 200);
        Trim(d->name);
        if (!d->name[0]) wcscpy(d->name, L"Снимок");
        d->useBook = ExpChecked(d->cBook); d->hklm = ExpChecked(d->cHklm); d->hkcu = ExpChecked(d->cHkcu); d->hku = ExpChecked(d->cHku);
        d->useExcl = ExpChecked(d->cExcl);
        len = GetWindowTextLengthW(d->eManual);
        d->manual = (wchar_t *)malloc((len + 2) * sizeof(wchar_t));
        GetWindowTextW(d->eManual, d->manual, len + 1);
        d->ok = TRUE; d->done = TRUE;
        return 0;
      }
      if (id == IDCANCEL) { d->done = TRUE; return 0; }
      break;
    }
    case WM_CLOSE: if (d) d->done = TRUE; return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static BOOL RunSnapDlg(SnapDlg *d)
{
  RECT r = { 0, 0, 560, 392 }, orc;
  MSG msg;
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  int w, hgt, x, y;
  AdjustWindowRectEx(&r, style, FALSE, WS_EX_DLGMODALFRAME);
  w = r.right - r.left; hgt = r.bottom - r.top;
  GetWindowRect(g_hMain, &orc);
  x = orc.left + ((orc.right - orc.left) - w) / 2; y = orc.top + ((orc.bottom - orc.top) - hgt) / 2;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  EnableWindow(g_hMain, FALSE);
  d->hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, CLS_SNAP, d->mode == 2 ? L"Добавить в список защиты" : d->mode ? L"Наблюдение за реестром" : L"Новый снимок реестра", style, x, y, w, hgt, g_hMain, NULL, g_hInst, d);
  if (!d->hwnd) { EnableWindow(g_hMain, TRUE); return FALSE; }
  ShowWindow(d->hwnd, SW_SHOW);
  SetForegroundWindow(d->hwnd);
  while (!d->done) {
    int rc = GetMessageW(&msg, NULL, 0, 0);
    if (rc <= 0) { if (rc == 0) PostQuitMessage((int)msg.wParam); break; }
    if (!IsDialogMessageW(d->hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  }
  EnableWindow(g_hMain, TRUE);
  DestroyWindow(d->hwnd);
  SetForegroundWindow(g_hMain);
  return d->ok;
}

static void EnsureExclFile(void)
{
  static const wchar_t *def =
    L"# Ветки реестра, которые Windows постоянно меняет сама («шум»). Одна ветка в строке, # - комментарий.\r\n"
    L"# Исключается ветка целиком, вместе с вложенными. Можно добавлять свои.\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\UserAssist\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RecentDocs\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\RunMRU\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\TypedPaths\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\ComDlg32\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StreamMRU\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FeatureUsage\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\Shell\\BagMRU\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\Shell\\Bags\r\n"
    L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\ShellNoRoam\r\n"
    L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Perflib\r\n"
    L"HKEY_LOCAL_MACHINE\\SYSTEM\\ControlSet001\\Services\\bam\r\n"
    L"HKEY_LOCAL_MACHINE\\SYSTEM\\ControlSet001\\Control\\Session Manager\\AppCompatCache\r\n";
  if (GetFileAttributesW(g_exclFile) == INVALID_FILE_ATTRIBUTES) WriteUtf8Bom(g_exclFile, def);
}

static void LoadExclusions(Scope *sc)
{
  DWORD len;
  BYTE *raw;
  wchar_t *w, *p;
  EnsureExclFile();
  raw = ReadAllLimit(g_exclFile, &len, 1u << 20);
  if (!raw) return;
  w = Utf8ToWide(raw, len);
  free(raw);
  p = w;
  while (*p) {
    wchar_t *eol = p, line[2100], norm[2048];
    size_t l;
    while (*eol && *eol != L'\n') eol++;
    l = (size_t)(eol - p);
    if (l > 2090) l = 2090;
    wcsncpy(line, p, l); line[l] = 0;
    Trim(line);
    if (line[0] && line[0] != L'#' && NormalizeKey(line, norm, 2048)) ScAddExcl(sc, norm);
    p = *eol ? eol + 1 : eol;
  }
  free(w);
}

static void AddManualRoots(Scope *sc, const wchar_t *text, int *bad)
{
  const wchar_t *p = text;
  while (*p) {
    const wchar_t *eol = p;
    wchar_t line[2100], norm[2048];
    size_t l;
    while (*eol && *eol != L'\n') eol++;
    l = (size_t)(eol - p);
    if (l > 2090) l = 2090;
    wcsncpy(line, p, l); line[l] = 0;
    Trim(line);
    if (line[0]) { if (NormalizeKey(line, norm, 2048)) ScAddRoot(sc, norm); else (*bad)++; }
    p = *eol ? eol + 1 : eol;
  }
}

/* убрать дубли и вложенные корни (остаются самые верхние) */
static void ScNormalizeRoots(Scope *sc)
{
  int i, n = 0;
  wchar_t **out = (wchar_t **)calloc(sc->nroots + 1, sizeof(wchar_t *));
  qsort(sc->roots, sc->nroots, sizeof(wchar_t *), QsCmpPath);
  for (i = 0; i < sc->nroots; i++) {
    if (n > 0 && IsUnderPath(sc->roots[i], out[n - 1])) { free(sc->roots[i]); continue; }
    out[n++] = sc->roots[i];
  }
  free(sc->roots);
  sc->roots = out;
  sc->nroots = n;
  sc->caproots = n + 1;
}

static void ActSnapNew(void)
{
  TargetList tl;
  SnapDlg d;
  ScanJob *sj;
  int bad = 0;
  wchar_t ts[32], tsf[32], fname[600], msg[900];
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  memset(&d, 0, sizeof d);
  d.nBook = tl.n;
  if (!RunSnapDlg(&d)) { free(tl.t); free(d.manual); return; }
  sj = (ScanJob *)calloc(1, sizeof *sj);
  if (d.useBook) { int i; for (i = 0; i < tl.n; i++) ScAddRoot(&sj->scope, tl.t[i].path); }
  if (d.hklm) ScAddRoot(&sj->scope, L"HKEY_LOCAL_MACHINE");
  if (d.hkcu) ScAddRoot(&sj->scope, L"HKEY_CURRENT_USER");
  if (d.hku) ScAddRoot(&sj->scope, L"HKEY_USERS");
  AddManualRoots(&sj->scope, d.manual ? d.manual : L"", &bad);
  free(d.manual);
  free(tl.t);
  ScNormalizeRoots(&sj->scope);
  if (sj->scope.nroots == 0) {
    MessageBoxW(g_hMain, bad ? L"Не удалось распознать ни одной ветки. Путь должен начинаться с HKEY_... или HKLM/HKCU/HKCR/HKU/HKCC." : L"Не выбрано ни одной ветки для снимка.", APP_NAME, MB_ICONINFORMATION);
    ScFree(&sj->scope); free(sj);
    return;
  }
  if (d.hklm || d.hkcu || d.hku) {
    if (MessageBoxW(g_hMain, L"Снимок целого раздела реестра может занять от десятков секунд до нескольких минут и занять много места на диске.\n\nПродолжить?", APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) {
      ScFree(&sj->scope); free(sj);
      return;
    }
  }
  if (d.useExcl) LoadExclusions(&sj->scope);
  wcsncpy(sj->name, d.name, 199);
  NowStr(ts, 32);
  MakeTimestamp(tsf, 32);
  EnsureDir(g_snapDir);
  MakeRegName(fname, 600, 150, tsf, d.name, L"");
  _snwprintf(sj->file, MAX_PATH + 15, L"%ls\\%ls.ksn", g_snapDir, fname);
  UniquePath(sj->file, MAX_PATH + 16);
  RunBusy(ScanWorker, sj, L"Снимок реестра");
  if (sj->ok) {
    _snwprintf(msg, 899, L"Снимок готов: «%ls»\nДата и время: %ls\nВеток: %lu, значений: %lu%ls", sj->name, sj->start, sj->keys, sj->vals,
               sj->errs ? L"\n\nЧасть веток недоступна для чтения (нужны права администратора или это защищённые ветки). Подробности в логе." : L"");
    SnapListRefresh();
    { int i; for (i = 0; i < g_nsnaps; i++) if (_wcsicmp(g_snaps[i].file, sj->file) == 0) { ListView_SetItemState(g_hSnapLV, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED); ListView_EnsureVisible(g_hSnapLV, i, FALSE); } }
    MessageBoxW(g_hMain, msg, APP_NAME, MB_ICONINFORMATION);
  } else if (sj->canceled) MessageBoxW(g_hMain, L"Снимок отменён.", APP_NAME, MB_ICONINFORMATION);
  else MessageBoxW(g_hMain, L"Не удалось создать снимок (см. лог).", APP_NAME, MB_ICONERROR);
  ScFree(&sj->scope);
  free(sj);
}

static void ActSnapCompare(void)
{
  int idx[2] = { -1, -1 }, n = 0, i;
  CmpJob *j;
  wchar_t when[32], ts[32], rname[700], rp[MAX_PATH + 16], msg[1400], a40[60], b40[60];
  SnapSelected(idx, &n);
  if (n < 1 || n > 2) { MessageBoxW(g_hMain, L"Выберите один снимок (сравнить с текущим состоянием) или два (сравнить между собой).", APP_NAME, MB_ICONINFORMATION); return; }
  j = (CmpJob *)calloc(1, sizeof *j);
  if (n == 1) {
    j->vsCurrent = TRUE;
    wcscpy(j->fileA, g_snaps[idx[0]].file);
    _snwprintf(j->tmpFile, MAX_PATH + 15, L"%ls\\_current.tmp", g_snapDir);
    _snwprintf(j->curName, 199, L"Состояние после «%ls»", g_snaps[idx[0]].name);
    wcscpy(g_cmpB, L"Текущее состояние реестра");
  } else {
    int a = idx[0], b = idx[1];
    if (wcscmp(g_snaps[a].start, g_snaps[b].start) > 0) { int t = a; a = b; b = t; }
    wcscpy(j->fileA, g_snaps[a].file);
    wcscpy(j->fileB, g_snaps[b].file);
  }
  ListView_SetItemCountEx(g_hDiffLV, 0, 0);
  FreeDiff();
  RunBusy(CompareWorker, j, L"Сравнение");
  if (j->result != 1) {
    if (j->vsCurrent) DeleteFileW(j->tmpFile);
    MessageBoxW(g_hMain, j->result == 2 ? L"Сравнение отменено." : (j->err[0] ? j->err : L"Не удалось выполнить сравнение (см. лог)."), APP_NAME, j->result == 2 ? MB_ICONINFORMATION : MB_ICONERROR);
    free(j);
    return;
  }
  NowStr(when, 32);
  wcscpy(g_cmpWhen, when);
  BuildSummary(g_cmpSummary, 900);
  DiffViewRefresh();
  /* отчёт автоматически сохраняется в папку Reports */
  EnsureDir(g_repDir);
  MakeTimestamp(ts, 32);
  wcsncpy(a40, g_cmpA, 40); a40[40] = 0; SanitizeName(a40);
  wcsncpy(b40, g_cmpB, 40); b40[40] = 0; SanitizeName(b40);
  _snwprintf(rname, 699, L"%ls - %ls vs %ls", ts, a40, b40);
  {
    wchar_t nm2[600];
    MakeRegName(nm2, 600, 150, L"", rname, L"");
    _snwprintf(rp, MAX_PATH + 15, L"%ls\\%ls.txt", g_repDir, nm2);
    UniquePath(rp, MAX_PATH + 16);
  }
  if (WriteReport(rp)) wcscpy(g_lastReport, rp); else g_lastReport[0] = 0;
  Log(L"Сравнение: %ls (%ls) -> %ls (%ls): %ls", g_cmpA, g_cmpTimeA, g_cmpB, g_cmpTimeB, g_cmpSummary);
  SnapRefreshUI();
  _snwprintf(msg, 1399, L"Сравнение готово (%ls).\n\n%ls\n\nОтчёт сохранён:\n%ls", when, g_cmpSummary, g_lastReport[0] ? g_lastReport : L"(не удалось сохранить)");
  MessageBoxW(g_hMain, msg, APP_NAME, MB_ICONINFORMATION);
  if (j->vsCurrent) {
    if (MessageBoxW(g_hMain, L"Сохранить текущее состояние как новый снимок? Его можно будет сравнивать дальше (например, после следующей установки).", APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) {
      wchar_t fname[600], tsf[32], dst[MAX_PATH + 16];
      MakeTimestamp(tsf, 32);
      MakeRegName(fname, 600, 150, tsf, j->curName, L"");
      _snwprintf(dst, MAX_PATH + 15, L"%ls\\%ls.ksn", g_snapDir, fname);
      UniquePath(dst, MAX_PATH + 16);
      if (!MoveFileW(j->tmpFile, dst)) DeleteFileW(j->tmpFile);
      SnapListRefresh();
    } else DeleteFileW(j->tmpFile);
  }
  (void)i;
  free(j);
}

static void ActSnapDelete(void)
{
  int idx[2] = { -1, -1 }, n = 0, i;
  wchar_t msg[500];
  SnapSelected(idx, &n);
  if (n < 1) return;
  if (n == 1) _snwprintf(msg, 499, L"Удалить снимок «%ls» (%ls)?\nФайл будет удалён без возможности восстановления.", g_snaps[idx[0]].name, g_snaps[idx[0]].start);
  else wcscpy(msg, L"Удалить выбранные снимки?\nФайлы будут удалены без возможности восстановления.");
  if (MessageBoxW(g_hMain, msg, APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
  {
    int sel = -1;
    wchar_t **files = (wchar_t **)calloc(g_nsnaps + 1, sizeof(wchar_t *));
    int nf = 0;
    while ((sel = ListView_GetNextItem(g_hSnapLV, sel, LVNI_SELECTED)) >= 0) files[nf++] = Dup(g_snaps[sel].file);
    for (i = 0; i < nf; i++) { DeleteFileW(files[i]); free(files[i]); }
    free(files);
  }
  SnapListRefresh();
}

static void ActSnapOpenReport(void)
{
  wchar_t arg[MAX_PATH + 24];
  if (!g_lastReport[0]) return;
  _snwprintf(arg, MAX_PATH + 23, L"\"%ls\"", g_lastReport);
  ShellExecuteW(g_hMain, L"open", L"notepad.exe", arg, NULL, SW_SHOWNORMAL);
}

static void LvCol(HWND lv, int i, const wchar_t *t, int w)
{
  LVCOLUMNW col;
  memset(&col, 0, sizeof col);
  col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
  col.pszText = (LPWSTR)t; col.cx = w; col.iSubItem = i;
  SendMessageW(lv, LVM_INSERTCOLUMNW, i, (LPARAM)&col);
}


/* ====================================================================
 *  v0.5: консоль, расширенная командная строка, «держать от изменений»,
 *        правка веток в текстовом редакторе
 * ==================================================================== */

/* ---- ключи командной строки ---- */
typedef enum {
  C_NONE = 0, C_HELP, C_VERSION, C_JUMP, C_JUMPM, C_ADD, C_GOTO, C_LIST, C_EXPORT, C_SAVETO, C_BAT, C_VBS,
  C_SNAP, C_CMP, C_SNAPS, C_WATCH, C_HOLD, C_OPEN, C_OPENWITH, C_OPENNP, C_IMPORT, C_CLEANTMP, C_LOG, C_ADDREG, C_PROBE,
  C_INSTALL, C_UNINSTALL, C_CHECKOUT
} CliCmd;

typedef struct {
  CliCmd cmd;
  BOOL bad;
  wchar_t badArg[200];
  wchar_t *pos[64];
  int npos;
  BOOL noGui, yes, excl, norec, apply, newWin, service;
  wchar_t out[MAX_PATH], cfg[MAX_PATH], serviceKey[256], serviceName[256], serviceDesc[512];
} Cli;
static Cli g_cli;
static SERVICE_STATUS g_serviceStatus;
static SERVICE_STATUS_HANDLE g_serviceStatusHandle;
static HANDLE g_serviceStopEvent;

static int RunServiceMode(void);

static void ParseCli(int argc, wchar_t **argv)
{
  static const struct { const wchar_t *name; CliCmd c; } cmds[] = {
    { L"?", C_HELP }, { L"help", C_HELP }, { L"h", C_HELP }, { L"version", C_VERSION },
    { L"jump", C_JUMP }, { L"jumpm", C_JUMPM }, { L"add", C_ADD }, { L"goto", C_GOTO }, { L"list", C_LIST },
    { L"export", C_EXPORT }, { L"saveto", C_SAVETO },
    { L"bat", C_BAT }, { L"export-bat", C_BAT }, { L"vbs", C_VBS }, { L"export-vbs", C_VBS },
    { L"snap", C_SNAP }, { L"cmp", C_CMP }, { L"snaps", C_SNAPS }, { L"watch", C_WATCH }, { L"hold", C_HOLD },
    { L"open", C_OPEN }, { L"open-with", C_OPENWITH }, { L"open-notepad", C_OPENNP }, { L"import", C_IMPORT },
    { L"clean-tmp", C_CLEANTMP }, { L"log", C_LOG }, { L"addreg", C_ADDREG }, { L"probe", C_PROBE },
    { L"install", C_INSTALL }, { L"uninstall", C_UNINSTALL }, { L"check-out", C_CHECKOUT }
  };
  int i;
  size_t k;
  memset(&g_cli, 0, sizeof g_cli);
  for (i = 1; i < argc; i++) {
    const wchar_t *a = argv[i], *nm;
    BOOL found = FALSE;
    if (a[0] != L'/' && a[0] != L'-') { if (g_cli.npos < 64) g_cli.pos[g_cli.npos++] = argv[i]; continue; }
    nm = a;
    while (*nm == L'/' || *nm == L'-') nm++;
    if (!_wcsicmp(nm, L"noui") || !_wcsicmp(nm, L"nogui")) { g_cli.noGui = TRUE; continue; }
    if (!_wcsicmp(nm, L"yes") || !_wcsicmp(nm, L"y")) { g_cli.yes = TRUE; continue; }
    if (!_wcsicmp(nm, L"excl")) { g_cli.excl = TRUE; continue; }
    if (!_wcsicmp(nm, L"norec")) { g_cli.norec = TRUE; continue; }
    if (!_wcsicmp(nm, L"apply")) { g_cli.apply = TRUE; continue; }
    if (!_wcsicmp(nm, L"new")) { g_cli.newWin = TRUE; continue; }
    if (!_wcsicmp(nm, L"service")) { g_cli.service = TRUE; continue; }
    if (!_wcsicmp(nm, L"out") && i + 1 < argc) { wcsncpy(g_cli.out, argv[++i], MAX_PATH - 1); continue; }
    if (!_wcsicmp(nm, L"cfg") && i + 1 < argc) { wcsncpy(g_cli.cfg, argv[++i], MAX_PATH - 1); continue; }
    if (!_wcsicmp(nm, L"key") && i + 1 < argc) { wcsncpy(g_cli.serviceKey, argv[++i], 255); continue; }
    if (!_wcsicmp(nm, L"name") && i + 1 < argc) { wcsncpy(g_cli.serviceName, argv[++i], 255); continue; }
    if (!_wcsicmp(nm, L"description") && i + 1 < argc) { wcsncpy(g_cli.serviceDesc, argv[++i], 511); continue; }
    for (k = 0; k < sizeof cmds / sizeof cmds[0]; k++) {
      if (!_wcsicmp(nm, cmds[k].name)) {
        found = TRUE;
        if (g_cli.cmd && g_cli.cmd != cmds[k].c) { g_cli.bad = TRUE; wcsncpy(g_cli.badArg, a, 199); }
        else g_cli.cmd = cmds[k].c;
        break;
      }
    }
    if (!found) { g_cli.bad = TRUE; wcsncpy(g_cli.badArg, a, 199); }
  }
}

/* ---- консольный вывод ---- */
static HANDLE g_hCon;
static BOOL g_conIsConsole, g_conReady;
static volatile LONG g_ctrlc;

static void ConInit(void)
{
  DWORD mode;
  HANDLE h;
  if (g_conReady) return;
  g_conReady = TRUE;
  h = GetStdHandle(STD_OUTPUT_HANDLE);
  if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN) {
    g_hCon = h;
    g_conIsConsole = GetConsoleMode(h, &mode) ? TRUE : FALSE;
    return;
  }
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    h = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { g_hCon = h; g_conIsConsole = TRUE; }
  }
}

static void ConWrite(const wchar_t *s, size_t len)
{
  DWORD w;
  if (!g_hCon || !len) return;
  if (g_conIsConsole) { WriteConsoleW(g_hCon, s, (DWORD)len, &w, NULL); return; }
  {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, (int)len, NULL, 0, NULL, NULL);
    char *u = (char *)malloc(n + 1);
    WideCharToMultiByte(CP_UTF8, 0, s, (int)len, u, n, NULL, NULL);
    WriteFile(g_hCon, u, (DWORD)n, &w, NULL);
    free(u);
  }
}

/* форматированный вывод; \n превращается в \r\n */
static void ConPrint(const wchar_t *fmt, ...)
{
  wchar_t *buf = (wchar_t *)malloc(16384 * sizeof(wchar_t)), *out = (wchar_t *)malloc(32768 * sizeof(wchar_t));
  va_list ap;
  size_t i, n = 0;
  va_start(ap, fmt);
  _vsnwprintf(buf, 16383, fmt, ap);
  va_end(ap);
  buf[16383] = 0;
  for (i = 0; buf[i] && n < 32760; i++) {
    if (buf[i] == L'\n' && (i == 0 || buf[i - 1] != L'\r')) out[n++] = L'\r';
    out[n++] = buf[i];
  }
  ConWrite(out, n);
  free(buf); free(out);
}

static void ConProgressHook(const wchar_t *t)
{
  wchar_t line[100];
  if (!g_conIsConsole) return;
  _snwprintf(line, 99, L"\r%-78.78ls", t);
  line[99] = 0;
  ConWrite(line, wcslen(line));
}

static void ConProgressEnd(void)
{
  if (g_conIsConsole && g_conProgress) ConWrite(L"\r                                                                              \r", 80);
  g_conProgress = FALSE;
}

static BOOL ConAsk(const wchar_t *q)
{
  wchar_t line[64] = L"";
  DWORD got = 0, mode;
  HANDLE in;
  if (g_cli.yes) return TRUE;
  ConPrint(L"%ls [y/N] (д/н): ", q);
  in = GetStdHandle(STD_INPUT_HANDLE);
  if (!in || in == INVALID_HANDLE_VALUE || GetFileType(in) == FILE_TYPE_UNKNOWN)
    in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
  if (!in || in == INVALID_HANDLE_VALUE) return FALSE;
  if (GetConsoleMode(in, &mode)) {
    ReadConsoleW(in, line, 63, &got, NULL);
    line[got] = 0;
  } else {
    char b[64];
    ReadFile(in, b, 63, &got, NULL);
    b[got] = 0;
    MultiByteToWideChar(CP_UTF8, 0, b, -1, line, 63);
  }
  {
    wchar_t *p = line;
    while (*p == L' ') p++;
    return *p == L'y' || *p == L'Y' || *p == 0x0434 || *p == 0x0414;
  }
}

static BOOL WINAPI CtrlHandler(DWORD t)
{
  if (t == CTRL_C_EVENT || t == CTRL_BREAK_EVENT || t == CTRL_CLOSE_EVENT) {
    InterlockedExchange(&g_ctrlc, 1);
    InterlockedExchange(&g_cancel, 1);
    return TRUE;
  }
  return FALSE;
}

static const wchar_t *HELP_TEXT =
  L"Key Shelf Reg Jumper " APP_VER_STR L" - командная строка\n"
  L"Использование: KeyShelfRegJumper.exe [ключи]   (без ключей открывается окно программы)\n"
  L"Ключи можно писать с / или с -. Ветки: HKLM\\..., HKCU\\..., HKEY_LOCAL_MACHINE\\... и т.д.\n\n"
  L"ОБЩИЕ\n"
  L"  /? | /help               эта справка          /version   версия\n"
  L"  /nogui | /noui           только консоль: окно не показывается вообще (даже для /addreg)\n"
  L"  /yes                     отвечать «да» на все вопросы\n"
  L"  /cfg файл                использовать другой файл конфигурации\n"
  L"  /log on|off              включить или выключить лог keyshelf.log\n\n"
  L"ПЕРЕХОД И ЗАКЛАДКИ\n"
  L"  /jump ветка              открыть regedit на ветке (режим NO: открытый regedit закрывается и запускается заново)\n"
  L"  /jumpm ветка             то же в новом окне regedit /m (режим NW: другие окна не трогаются)\n"
  L"  /goto \"имя|путь\" [/new]  перейти по закладке; /new - в новом окне\n"
  L"  /add ветка [\"имя\"] [\"папка/подпапка\"]   добавить ветку в закладки\n"
  L"  /list                    вывести закладки\n"
  L"  /addreg файл.reg ...     добавить ветки из .reg (без /nogui откроется окно выбора)\n\n"
  L"СОХРАНЕНИЕ И ЭКСПОРТ\n"
  L"  /export ветка... файл.reg            выгрузить ветки в один .reg-файл\n"
  L"  /saveto ветка... [\"заметка\"]         сохранить в архив Saved (дата, время и заметка в имени файла)\n"
  L"  /bat | /export-bat ветка... [NO|NW|BOTH] [папка]   скрипт-переходник, открывающий regedit на ветке\n"
  L"  /vbs | /export-vbs ветка... [NO|NW|BOTH] [папка]   то же в виде .vbs (VBScript)\n"
  L"  /install /key ключ [/name имя] [/description описание]   зарегистрировать фоновую службу\n"
  L"  /uninstall /key ключ                 удалить зарегистрированную службу\n"
  L"  /check-out                            одноразовая фоновая проверка сохранённых профилей\n"
  L"      NO   (Normal Open) - обычный способ: уже открытый regedit закрывается и запускается заново на ветке\n"
  L"      NW   (New Window)  - новое окно regedit /m: уже открытые окна не трогаются (по умолчанию)\n"
  L"      BOTH - создать оба варианта. Имена файлов: NO-HKLM_SOFTWARE_...bat и NW-HKLM_SOFTWARE_...bat\n\n"
  L"ПРАВКА В РЕДАКТОРЕ\n"
  L"  /open ветка...           выгрузить в Saved\\tmp и открыть в редакторе по умолчанию (для .reg это команда «Правка», обычно Блокнот)\n"
  L"  /open-notepad ветка...   то же в notepad.exe\n"
  L"  /open-with редактор.exe ветка...   то же в указанном редакторе\n"
  L"      Оригинал остаётся рядом (файл *.orig.reg). /apply - дождаться закрытия редактора и предложить внести правки.\n"
  L"  /import файл.reg         внести .reg в реестр (с подтверждением; /yes - без вопроса)\n"
  L"  /clean-tmp               очистить Saved\\tmp\n\n"
  L"СНИМКИ И СРАВНЕНИЕ\n"
  L"  /snap файл.ksn \"название\" ветка... [/excl]   снимок веток; /excl - без «шумных» веток\n"
  L"  /snaps                                        список снимков\n"
  L"  /cmp старый новый|current [отчёт.txt]         сравнить два снимка или снимок с текущим состоянием\n"
  L"      снимок можно указать путём, именем файла в Snapshots или частью названия\n\n"
  L"НАБЛЮДЕНИЕ И ЗАЩИТА\n"
  L"  /watch [секунды] ветка... [/out файл]   наблюдать и печатать изменения в консоль в реальном времени;\n"
  L"                                          без секунд - до Ctrl+C; /out - дополнительно писать события в файл\n"
  L"  /hold [секунды] [ветка...] [/norec]     держать от изменений: при изменении или удалении вернуть исходное и записать в лог;\n"
  L"                                          без веток - список из программы; /norec - только сам ключ без вложенных; стоп - Ctrl+C\n"
  L"  /probe                                  прочитать текущую ветку из открытого regedit\n\n"
  L"КОДЫ ВЫХОДА: 0 - успех, 1 - ошибка выполнения, 2 - неверные параметры, 3 - не найдено\n";

static void ShowHelp(void)
{
  if (g_hCon) { ConPrint(L"%ls", HELP_TEXT); return; }
  if (!g_cli.noGui) MessageBoxW(NULL, HELP_TEXT, L"Key Shelf Reg Jumper", MB_ICONINFORMATION);
}

/* ---- ветка из открытого regedit ---- */
typedef struct { wchar_t out[2048]; BOOL ok; } KeyProbe;

static BOOL CALLBACK ProbeKid(HWND h, LPARAM lp)
{
  KeyProbe *kp = (KeyProbe *)lp;
  wchar_t cls[80], text[2300];
  DWORD_PTR res = 0;
  GetClassNameW(h, cls, 80);
  if (_wcsicmp(cls, L"msctls_statusbar32") != 0 && !wcsstr(cls, L"Edit") && !wcsstr(cls, L"edit") && !wcsstr(cls, L"Combo")) return TRUE;
  text[0] = 0;
  if (SendMessageTimeoutW(h, WM_GETTEXT, 2200, (LPARAM)text, SMTO_ABORTIFHUNG | SMTO_BLOCK, 700, &res)) {
    text[2299] = 0;
    Log(L"regedit: окно %ls, текст длиной %d", cls, (int)wcslen(text));
    if (text[0] && NormalizeKey(text, kp->out, 2048)) { kp->ok = TRUE; return FALSE; }
  } else Log(L"regedit: не удалось прочитать окно %ls (ошибка %lu)", cls, GetLastError());
  return TRUE;
}

static BOOL CALLBACK FindRegeditTop(HWND h, LPARAM lp)
{
  wchar_t cls[64];
  GetClassNameW(h, cls, 64);
  if (!wcscmp(cls, L"RegEdit_RegEdit") && IsWindowVisible(h)) { *(HWND *)lp = h; return FALSE; }
  return TRUE;
}

/* 0 - успех, 1 - regedit не запущен, 2 - не удалось прочитать */
static int GetRegeditKey(wchar_t *out)
{
  HWND re = NULL;
  KeyProbe kp;
  EnumWindows(FindRegeditTop, (LPARAM)&re);
  if (!re) return 1;
  memset(&kp, 0, sizeof kp);
  EnumChildWindows(re, ProbeKid, (LPARAM)&kp);
  if (kp.ok) { wcscpy(out, kp.out); return 0; }
  return 2;
}

/* ---- диалог «что сделать с веткой» ---- */
enum { IDP_BOOK = 600, IDP_SAVE, IDP_SNAP, IDP_BAT, IDP_WATCH, IDP_HOLD, IDP_EDIT, IDP_RESTORE };

typedef struct { HWND hwnd; wchar_t path[2048]; const wchar_t *src; BOOL done; int choice; } PickDlg;

static LRESULT CALLBACK PickProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  PickDlg *d = (PickDlg *)GetWindowLongPtrW(h, GWLP_USERDATA);
  switch (m) {
    case WM_CREATE: {
      CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
      d = (PickDlg *)cs->lpCreateParams;
      SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
      d->hwnd = h;
      Mk(h, L"STATIC", d->src, 0, 10, 8, 440, 16, 90, 0);
      Mk(h, L"EDIT", d->path, ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 10, 28, 440, 46, 91, WS_EX_CLIENTEDGE);
      Mk(h, L"STATIC", L"Что сделать с этой веткой:", 0, 10, 82, 440, 16, 92, 0);
      Mk(h, L"BUTTON", L"В закладки", WS_TABSTOP | BS_DEFPUSHBUTTON, 10, 102, 218, 28, IDP_BOOK, 0);
      Mk(h, L"BUTTON", L"Сохранить в .reg…", WS_TABSTOP, 232, 102, 218, 28, IDP_SAVE, 0);
      Mk(h, L"BUTTON", L"В снимок для сравнения…", WS_TABSTOP, 10, 136, 218, 28, IDP_SNAP, 0);
      Mk(h, L"BUTTON", L"Экспорт скрипта (.bat / .vbs)…", WS_TABSTOP, 232, 136, 218, 28, IDP_BAT, 0);
      Mk(h, L"BUTTON", L"В наблюдение онлайн…", WS_TABSTOP, 10, 170, 218, 28, IDP_WATCH, 0);
      Mk(h, L"BUTTON", L"Держать от изменений", WS_TABSTOP, 232, 170, 218, 28, IDP_HOLD, 0);
      Mk(h, L"BUTTON", L"Править в Блокноте…", WS_TABSTOP, 10, 204, 218, 28, IDP_EDIT, 0);
      Mk(h, L"BUTTON", L"Отмена", WS_TABSTOP, 232, 204, 218, 28, IDCANCEL, 0);
      return 0;
    }
    case WM_COMMAND: {
      int id = LOWORD(wp);
      if (!d) break;
      if ((id >= IDP_BOOK && id <= IDP_EDIT) || id == IDCANCEL) { d->choice = id == IDCANCEL ? 0 : id; d->done = TRUE; return 0; }
      break;
    }
    case WM_CLOSE: if (d) d->done = TRUE; return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static int RunPickDlg(const wchar_t *path, const wchar_t *src)
{
  PickDlg d;
  RECT r = { 0, 0, 460, 242 }, orc;
  MSG msg;
  DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  int w, hgt, x, y;
  memset(&d, 0, sizeof d);
  wcsncpy(d.path, path, 2047);
  d.src = src;
  AdjustWindowRectEx(&r, style, FALSE, WS_EX_DLGMODALFRAME);
  w = r.right - r.left; hgt = r.bottom - r.top;
  GetWindowRect(g_hMain, &orc);
  x = orc.left + ((orc.right - orc.left) - w) / 2; y = orc.top + ((orc.bottom - orc.top) - hgt) / 2;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  EnableWindow(g_hMain, FALSE);
  d.hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, CLS_PICK, L"Ветка из regedit", style, x, y, w, hgt, g_hMain, NULL, g_hInst, &d);
  if (!d.hwnd) { EnableWindow(g_hMain, TRUE); return 0; }
  ShowWindow(d.hwnd, SW_SHOW);
  SetForegroundWindow(d.hwnd);
  while (!d.done) {
    int rc = GetMessageW(&msg, NULL, 0, 0);
    if (rc <= 0) { if (rc == 0) PostQuitMessage((int)msg.wParam); break; }
    if (!IsDialogMessageW(d.hwnd, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
  }
  EnableWindow(g_hMain, TRUE);
  DestroyWindow(d.hwnd);
  SetForegroundWindow(g_hMain);
  return d.choice;
}

static void AddBookmarkPath(const wchar_t *path)
{
  HTREEITEM parent, after, it;
  wchar_t name[300], cm[200], ts[32];
  wchar_t *sl = wcsrchr(path, L'\\');
  CommitEdits();
  GetInsertTarget(&parent, &after);
  wcsncpy(name, sl ? sl + 1 : path, 255);
  name[255] = 0;
  NowStr(ts, 32);
  _snwprintf(cm, 199, L"Добавлено из regedit: %ls", ts);
  cm[199] = 0;
  it = InsertNode(parent, after, name, FALSE, path, cm);
  if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
  TreeView_SelectItem(g_hTree, it);
  MarkDirty();
  SetFocus(g_hComment);
}

static void ActWatchStart(void);
static void ActEditInEditor(int kind);
static void ProtAddPath(const wchar_t *path, BOOL rec);

static void ActTakeBranch(void)
{
  wchar_t path[2048], clip[2048];
  int r = GetRegeditKey(path), choice;
  const wchar_t *src = L"Источник: открытый regedit";
  if (r != 0) {
    wchar_t msg[2600];
    if (GetClipboardKey(clip, 2048)) {
      _snwprintf(msg, 2599, L"%ls\n\nВ буфере обмена есть ветка:\n%ls\n\nИспользовать её?",
                 r == 1 ? L"Окно regedit не найдено." : L"Не удалось прочитать ветку из окна regedit (возможно, он запущен от администратора, а программа без этих прав).", clip);
      if (MessageBoxW(g_hMain, msg, APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
      wcscpy(path, clip);
      src = L"Источник: буфер обмена";
    } else {
      MessageBoxW(g_hMain,
        r == 1 ? L"regedit не запущен. Откройте regedit, перейдите на нужную ветку и снова выберите эту команду."
               : L"Не удалось прочитать ветку из окна regedit: возможно, он запущен от администратора, а программа без этих прав.\n\n"
                 L"Способ, который работает всегда: в regedit нажмите правой кнопкой на нужную ветку → «Копировать имя раздела», "
                 L"затем снова выберите эту команду. Либо запустите Key Shelf Reg Jumper от имени администратора.",
        APP_NAME, MB_ICONINFORMATION);
      return;
    }
  }
  Log(L"Ветка из regedit: %ls (%ls)", path, src);
  choice = RunPickDlg(path, src);
  switch (choice) {
    case IDP_BOOK: SwitchTab(0); AddBookmarkPath(path); break;
    case IDP_SAVE: wcscpy(g_extraTarget, path); ActSave(); g_extraTarget[0] = 0; break;
    case IDP_SNAP: wcscpy(g_extraTarget, path); ActSnapNew(); g_extraTarget[0] = 0; SwitchTab(2); break;
    case IDP_BAT: wcscpy(g_extraTarget, path); ActExpBat(); g_extraTarget[0] = 0; break;
    case IDP_RESTORE: wcscpy(g_extraTarget, path); ActExpRestore(); g_extraTarget[0] = 0; break;
    case IDP_WATCH: wcscpy(g_extraTarget, path); ActWatchStart(); g_extraTarget[0] = 0; SwitchTab(3); break;
    case IDP_HOLD: ProtAddPath(path, TRUE); SwitchTab(4); break;
    case IDP_EDIT: wcscpy(g_extraTarget, path); ActEditInEditor(0); g_extraTarget[0] = 0; break;
  }
}

/* ====================================================================
 *  общий движок наблюдения (kind: наблюдение) и защиты (kind: protect)
 * ==================================================================== */
typedef struct { wchar_t time[24]; DiffItem d; } WItem;
static WItem *g_wev;
static int g_nwev, g_capwev;
static wchar_t g_watchDir[MAX_PATH], g_protLog[MAX_PATH + 16];

typedef struct {
  wchar_t root[2048];
  BOOL rec, disabled;
  HKEY hkey;
  HANDLE ev;
  wchar_t base[MAX_PATH + 16], fresh[MAX_PATH + 16], basereg[MAX_PATH + 16];
  BOOL pending;
  DWORD pendTick, lastScan, lastDur, retryTick, failUntil;
} Watcher;

typedef struct {
  Watcher *w;
  int n;
  Scope scope;
  HANDLE thread;
  volatile LONG stop;
  BOOL running, protect, conPrint;
  wchar_t log[MAX_PATH + 16], start[32];
  DWORD total;
} WatchSet;
static WatchSet g_obs, g_prot;
static WatchSet *g_baseWs;

#define WNOTIFY (REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_ATTRIBUTES | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_CHANGE_SECURITY)

static void WLogAppend(const wchar_t *file, const wchar_t *line)
{
  HANDLE h;
  DWORD w;
  int n;
  char *u;
  if (!file || !file[0]) return;
  h = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) return;
  if (GetFileSize(h, NULL) == 0) { static const BYTE bom[3] = { 0xEF, 0xBB, 0xBF }; WriteFile(h, bom, 3, &w, NULL); }
  n = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
  u = (char *)malloc(n + 2);
  WideCharToMultiByte(CP_UTF8, 0, line, -1, u, n, NULL, NULL);
  u[n - 1] = '\r'; u[n] = '\n';
  WriteFile(h, u, n + 1, &w, NULL);
  free(u);
  CloseHandle(h);
}

/* многострочное представление события для консоли */
static void FmtEventBlock(WBuf *b, const wchar_t *ts, const DiffItem *d)
{
  const wchar_t *nm = d->name ? (d->name[0] ? d->name : L"(по умолчанию)") : NULL;
  wb_addc(b, L'['); wb_adds(b, ts); wb_adds(b, L"] "); wb_adds(b, KindLabel(d->kind)); wb_adds(b, L"\n");
  wb_adds(b, L"  Ветка:    "); wb_adds(b, d->key); wb_adds(b, L"\n");
  if (nm) { wb_adds(b, L"  Значение: "); wb_adds(b, nm); wb_adds(b, L"\n"); }
  if (d->o) { wb_adds(b, L"  Было:     "); wb_adds(b, d->o); wb_adds(b, L"\n"); }
  if (d->n) { wb_adds(b, L"  Стало:    "); wb_adds(b, d->n); wb_adds(b, L"\n"); }
}

static void WatchPushEvents(WatchSet *ws, DiffItem *items, int n)
{
  int i;
  wchar_t ts[32];
  NowStr(ts, 32);
  EnterCriticalSection(&g_wcs);
  for (i = 0; i < n; i++) {
    DiffItem *d = &items[i];
    WBuf b = { 0 }, cb = { 0 };
    const wchar_t *nm = d->name ? (d->name[0] ? d->name : L"(по умолчанию)") : NULL;
    wb_addc(&b, L'['); wb_adds(&b, ts); wb_adds(&b, L"] "); wb_adds(&b, KindLabel(d->kind)); wb_adds(&b, L": "); wb_adds(&b, d->key);
    if (nm) { wb_adds(&b, L"  \\  "); wb_adds(&b, nm); }
    if (d->o) { wb_adds(&b, L"  |  было: "); wb_adds(&b, d->o); }
    if (d->n) { wb_adds(&b, L"  |  стало: "); wb_adds(&b, d->n); }
    WLogAppend(ws->log, b.p);
    free(b.p);
    if (ws->conPrint) { FmtEventBlock(&cb, ts, d); ConPrint(L"%ls\n", cb.p); }
    free(cb.p);
    if (g_nwev < 200000) {
      WItem *w;
      if (g_nwev == g_capwev) { g_capwev = g_capwev ? g_capwev * 2 : 1024; g_wev = (WItem *)realloc(g_wev, g_capwev * sizeof(WItem)); }
      w = &g_wev[g_nwev++];
      wcscpy(w->time, ts);
      w->d = *d;
    } else { free(d->key); free(d->name); free(d->o); free(d->n); }
  }
  ws->total += n;
  LeaveCriticalSection(&g_wcs);
  if (g_hMain) PostMessageW(g_hMain, WM_APP_WATCH, 0, 0);
}

static void WatchArm(Watcher *w)
{
  HKEY hive;
  const wchar_t *sub;
  if (w->hkey) return;
  hive = HiveFromName(w->root);
  if (!hive) return;
  sub = wcschr(w->root, L'\\');
  sub = sub ? sub + 1 : L"";
  if (RegOpenKeyExW(hive, sub, 0, KEY_NOTIFY | KEY_READ | KEY_WOW64_64KEY, &w->hkey) != ERROR_SUCCESS) { w->hkey = NULL; return; }
  ResetEvent(w->ev);
  if (RegNotifyChangeKeyValue(w->hkey, w->rec ? TRUE : FALSE, WNOTIFY, w->ev, TRUE) != ERROR_SUCCESS) { RegCloseKey(w->hkey); w->hkey = NULL; }
}

/* ---- защита: возврат исходного состояния ---- */
static void ProtEmit(const wchar_t *line)
{
  WLogAppend(g_protLog, line);
  Log(L"Защита: %ls", line);
  if (g_prot.conPrint) ConPrint(L"%ls\n\n", line);
  if (g_hMain) PostMessageW(g_hMain, WM_APP_PROT, 0, (LPARAM)Dup(line));
}

static LONG DeleteRegValueAt(const wchar_t *key, const wchar_t *name)
{
  HKEY hive = HiveFromName(key), h;
  const wchar_t *sub;
  LONG r;
  if (!hive) return ERROR_PATH_NOT_FOUND;
  sub = wcschr(key, L'\\');
  sub = sub ? sub + 1 : L"";
  r = RegOpenKeyExW(hive, sub, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &h);
  if (r == ERROR_FILE_NOT_FOUND) return ERROR_SUCCESS;
  if (r != ERROR_SUCCESS) return r;
  r = RegDeleteValueW(h, name);
  RegCloseKey(h);
  return r == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : r;
}

static LONG DeleteRegKeyTreeAt(const wchar_t *key)
{
  wchar_t parent[2048], *sl;
  HKEY hive, h;
  const wchar_t *sub;
  LONG r;
  wcsncpy(parent, key, 2047); parent[2047] = 0;
  sl = wcsrchr(parent, L'\\');
  if (!sl) return ERROR_INVALID_PARAMETER;
  *sl = 0;
  hive = HiveFromName(parent);
  if (!hive) return ERROR_PATH_NOT_FOUND;
  sub = wcschr(parent, L'\\');
  sub = sub ? sub + 1 : L"";
  r = RegOpenKeyExW(hive, sub, 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, &h);
  if (r == ERROR_FILE_NOT_FOUND) return ERROR_SUCCESS;
  if (r != ERROR_SUCCESS) return r;
  r = RegDeleteTreeW(h, sl + 1);
  RegCloseKey(h);
  return r == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : r;
}

static void ProtectApply(Watcher *w, DiffItem *items, int n)
{
  int i;
  BOOL needImport = FALSE, failed = FALSE;
  wchar_t ts[32], msg[600];
  NowStr(ts, 32);
  g_prot.total += (DWORD)n;
  for (i = 0; i < n; i++) {
    DiffItem *d = &items[i];
    WBuf b = { 0 };
    const wchar_t *nm = d->name ? (d->name[0] ? d->name : L"(по умолчанию)") : L"";
    wchar_t *key = d->key;
    wb_addc(&b, L'['); wb_adds(&b, ts); wb_adds(&b, L"] ");
    switch (d->kind) {
      case DK_VALCHG:
        wb_adds(&b, L"Изменилось значение «"); wb_adds(&b, nm); wb_adds(&b, L"» в "); wb_adds(&b, key);
        wb_adds(&b, L": было "); wb_adds(&b, d->o ? d->o : L""); wb_adds(&b, L", стало "); wb_adds(&b, d->n ? d->n : L""); wb_adds(&b, L". Возвращаю.");
        needImport = TRUE;
        break;
      case DK_VALDEL:
        wb_adds(&b, L"Удалено значение «"); wb_adds(&b, nm); wb_adds(&b, L"» в "); wb_adds(&b, key);
        wb_adds(&b, L" (было "); wb_adds(&b, d->o ? d->o : L""); wb_adds(&b, L"). Возвращаю.");
        needImport = TRUE;
        break;
      case DK_VALADD:
        wb_adds(&b, L"Добавлено значение «"); wb_adds(&b, nm); wb_adds(&b, L"» в "); wb_adds(&b, key);
        wb_adds(&b, L" ("); wb_adds(&b, d->n ? d->n : L""); wb_adds(&b, L"). Удаляю.");
        break;
      case DK_KEYADD:
        wb_adds(&b, L"Добавлена ветка "); wb_adds(&b, key); wb_adds(&b, L". Удаляю.");
        break;
      case DK_KEYDEL:
        wb_adds(&b, L"Удалена ветка "); wb_adds(&b, key); wb_adds(&b, L". Возвращаю.");
        needImport = TRUE;
        break;
    }
    ProtEmit(b.p);
    free(b.p);
    if (d->kind == DK_VALADD) {
      LONG r = DeleteRegValueAt(d->key, d->name ? d->name : L"");
      if (r != ERROR_SUCCESS) { failed = TRUE; _snwprintf(msg, 599, L"    Не удалось удалить значение (код %ld). Нужны права администратора?", r); ProtEmit(msg); }
    } else if (d->kind == DK_KEYADD) {
      LONG r = DeleteRegKeyTreeAt(d->key);
      if (r != ERROR_SUCCESS) { failed = TRUE; _snwprintf(msg, 599, L"    Не удалось удалить ветку (код %ld). Нужны права администратора?", r); ProtEmit(msg); }
    }
  }
  if (needImport) {
    wchar_t em[500];
    int rc = RunRegImport(w->basereg, em, 500);
    if (rc == 0) ProtEmit(L"    Исходные значения возвращены.");
    else { failed = TRUE; _snwprintf(msg, 599, L"    Не удалось вернуть исходное (reg import, код %d): %ls Нужны права администратора?", rc, em); ProtEmit(msg); }
  }
  if (failed) { w->failUntil = GetTickCount() + 30000; ProtEmit(L"    Повторю попытку через 30 секунд."); }
  for (i = 0; i < n; i++) { free(items[i].key); free(items[i].name); free(items[i].o); free(items[i].n); }
}

static void WatchProcess(WatchSet *ws, Watcher *w)
{
  ScanJob *sj = (ScanJob *)calloc(1, sizeof *sj);
  Reader ra, rb;
  int i;
  DWORD t0 = GetTickCount();
  BOOL ok;
  ScAddRoot(&sj->scope, w->root);
  for (i = 0; i < ws->scope.nexcl; i++) ScAddExcl(&sj->scope, ws->scope.excl[i]);
  wcscpy(sj->file, w->fresh);
  wcscpy(sj->name, L"watch");
  sj->quiet = TRUE;
  sj->shallow = !w->rec;
  sj->cancel = &ws->stop;
  if (DoScanToFile(sj)) {
    DiffItem *items = NULL;
    int n = 0;
    memset(&ra, 0, sizeof ra); memset(&rb, 0, sizeof rb);
    ok = RdOpen(&ra, w->base);
    if (ok) ok = RdOpen(&rb, w->fresh);
    if (ok) {
      EnterCriticalSection(&g_mergeCs);
      g_nsink = 0;
      g_sinkActive = TRUE;
      MergeDiff(&ra, &rb, &sj->scope, &sj->scope);
      g_sinkActive = FALSE;
      items = g_sink; n = g_nsink;
      g_sink = NULL; g_nsink = g_capsink = 0;
      LeaveCriticalSection(&g_mergeCs);
      RdClose(&ra); RdClose(&rb);
      if (n > 0) { if (ws->protect) ProtectApply(w, items, n); else WatchPushEvents(ws, items, n); }
      free(items);
      if (ws->protect) DeleteFileW(w->fresh);
      else { DeleteFileW(w->base); MoveFileExW(w->fresh, w->base, MOVEFILE_REPLACE_EXISTING); }
    } else {
      RdClose(&ra); RdClose(&rb);
      DeleteFileW(w->fresh);
    }
  }
  ScFree(&sj->scope);
  free(sj);
  w->lastDur = GetTickCount() - t0;
}

static DWORD WINAPI WatchThread(LPVOID p)
{
  WatchSet *ws = (WatchSet *)p;
  while (!ws->stop) {
    int i;
    for (i = 0; i < ws->n && !ws->stop; i++) {
      Watcher *w = &ws->w[i];
      DWORD now = GetTickCount(), minGap;
      if (w->disabled) continue;
      if (!w->hkey) {
        if (now - w->retryTick >= 1000) {
          w->retryTick = now;
          WatchArm(w);
          if (w->hkey && !w->pending) { w->pending = TRUE; w->pendTick = now; }
        }
      } else if (WaitForSingleObject(w->ev, 0) == WAIT_OBJECT_0) {
        ResetEvent(w->ev);
        if (RegNotifyChangeKeyValue(w->hkey, w->rec ? TRUE : FALSE, WNOTIFY, w->ev, TRUE) != ERROR_SUCCESS) { RegCloseKey(w->hkey); w->hkey = NULL; }
        if (!w->pending) { w->pending = TRUE; w->pendTick = now; }
      }
      minGap = w->lastDur * 2 > 1000 ? w->lastDur * 2 : 1000;
      if (w->pending && now - w->pendTick >= 600 && now - w->lastScan >= minGap && (LONG)(now - w->failUntil) >= 0) {
        w->pending = FALSE;
        WatchProcess(ws, w);
        w->lastScan = GetTickCount();
      }
    }
    Sleep(150);
  }
  return 0;
}

static void WatchAddRoot(WatchSet *ws, const wchar_t *root, BOOL rec)
{
  Watcher *w;
  if (ws->n >= 300) return;
  ws->w = (Watcher *)realloc(ws->w, (ws->n + 1) * sizeof(Watcher));
  w = &ws->w[ws->n];
  memset(w, 0, sizeof *w);
  wcsncpy(w->root, root, 2047);
  w->rec = rec;
  w->ev = CreateEventW(NULL, TRUE, FALSE, NULL);
  ws->n++;
}

static void WatchFreeAll(WatchSet *ws, BOOL delFiles)
{
  int i;
  for (i = 0; i < ws->n; i++) {
    if (ws->w[i].hkey) RegCloseKey(ws->w[i].hkey);
    if (ws->w[i].ev) CloseHandle(ws->w[i].ev);
    if (delFiles) { DeleteFileW(ws->w[i].base); DeleteFileW(ws->w[i].fresh); DeleteFileW(ws->w[i].basereg); }
  }
  free(ws->w);
  ws->w = NULL; ws->n = 0;
}

typedef struct { int canceled, failed; } WBaseRes;

static DWORD WINAPI WatchBaseWorker(LPVOID p)
{
  WBaseRes *r = (WBaseRes *)p;
  WatchSet *ws = g_baseWs;
  int i, k;
  for (i = 0; i < ws->n; i++) {
    ScanJob *sj;
    Watcher *w = &ws->w[i];
    if (g_cancel) { r->canceled = 1; break; }
    SetBusy(L"Исходное состояние %d из %d: %ls", i + 1, ws->n, w->root);
    if (ws->protect) {
      wchar_t em[500], line[900];
      int rc = RunRegExport(w->root, w->basereg, em, 500);
      if (rc != 0) {
        w->disabled = TRUE;
        _snwprintf(line, 899, L"Не удалось взять исходное состояние ветки %ls (%ls): защита для неё не включена.", w->root, em);
        ProtEmit(line);
        continue;
      }
    }
    sj = (ScanJob *)calloc(1, sizeof *sj);
    ScAddRoot(&sj->scope, w->root);
    for (k = 0; k < ws->scope.nexcl; k++) ScAddExcl(&sj->scope, ws->scope.excl[k]);
    wcscpy(sj->file, w->base);
    wcscpy(sj->name, L"watch");
    sj->quiet = TRUE;
    sj->shallow = !w->rec;
    if (!DoScanToFile(sj)) { if (g_cancel) r->canceled = 1; else r->failed++; ScFree(&sj->scope); free(sj); if (r->canceled) break; continue; }
    ScFree(&sj->scope); free(sj);
  }
  SetBusy(L"Готово");
  return 0;
}

/* общий запуск: открыть ключи, взять исходное состояние, стартовать поток */
static BOOL WatchLaunch(WatchSet *ws, BOOL ui)
{
  int i, active = 0;
  wchar_t ts[32], tsf[32], hdr[400];
  WBaseRes res;
  EnsureDir(g_watchDir);
  MakeTimestamp(tsf, 32);
  for (i = 0; i < ws->n; i++) {
    Watcher *w = &ws->w[i];
    _snwprintf(w->base, MAX_PATH + 15, L"%ls\\%lc%ls_%d_base.tmp", g_watchDir, ws->protect ? L'p' : L'w', tsf, i);
    _snwprintf(w->fresh, MAX_PATH + 15, L"%ls\\%lc%ls_%d_new.tmp", g_watchDir, ws->protect ? L'p' : L'w', tsf, i);
    _snwprintf(w->basereg, MAX_PATH + 15, L"%ls\\%lc%ls_%d_base.reg", g_watchDir, ws->protect ? L'p' : L'w', tsf, i);
    WatchArm(w);
    if (!w->hkey) Log(L"Слежение: не удалось открыть для слежения %ls", w->root);
  }
  g_baseWs = ws;
  memset(&res, 0, sizeof res);
  if (ui) RunBusy(WatchBaseWorker, &res, ws->protect ? L"Защита: исходное состояние" : L"Наблюдение: исходное состояние");
  else { InterlockedExchange(&g_cancel, 0); WatchBaseWorker(&res); }
  if (res.canceled) { WatchFreeAll(ws, TRUE); ScFree(&ws->scope); return FALSE; }
  for (i = 0; i < ws->n; i++) if (!ws->w[i].disabled) active++;
  if (active == 0) { WatchFreeAll(ws, TRUE); ScFree(&ws->scope); return FALSE; }
  NowStr(ts, 32);
  wcscpy(ws->start, ts);
  ws->total = 0;
  if (!ws->protect && !ws->log[0]) _snwprintf(ws->log, MAX_PATH + 15, L"%ls\\watch_%ls.log", g_watchDir, tsf);
  _snwprintf(hdr, 399, L"[%ls] %ls. Областей: %d", ts, ws->protect ? L"Защита от изменений включена" : L"Наблюдение начато", active);
  WLogAppend(ws->log, hdr);
  for (i = 0; i < ws->n && i < 50; i++) {
    if (ws->w[i].disabled) continue;
    _snwprintf(hdr, 399, L"    %ls%ls", ws->w[i].root, ws->protect && !ws->w[i].rec ? L"  (только сам ключ)" : L"");
    WLogAppend(ws->log, hdr);
  }
  ws->stop = 0;
  ws->running = TRUE;
  ws->thread = CreateThread(NULL, 0, WatchThread, ws, 0, NULL);
  Log(L"%ls: областей %d, лог %ls", ws->protect ? L"Защита включена" : L"Наблюдение начато", active, ws->log);
  return TRUE;
}

static void WatchStopSet(WatchSet *ws)
{
  wchar_t ts[32], line[300];
  if (!ws->running) return;
  InterlockedExchange(&ws->stop, 1);
  if (ws->thread) { WaitForSingleObject(ws->thread, 20000); CloseHandle(ws->thread); ws->thread = NULL; }
  NowStr(ts, 32);
  _snwprintf(line, 299, L"[%ls] %ls. Событий: %lu", ts, ws->protect ? L"Защита остановлена" : L"Наблюдение остановлено", ws->total);
  WLogAppend(ws->log, line);
  WatchFreeAll(ws, TRUE);
  ScFree(&ws->scope);
  ws->running = FALSE;
  Log(L"%ls, событий %lu", ws->protect ? L"Защита остановлена" : L"Наблюдение остановлено", ws->total);
  if (g_hMain) PostMessageW(g_hMain, WM_APP_WATCH, 0, 0);
}

static void WatchStop(void) { WatchStopSet(&g_obs); }
static void WatchStopAll(void) { WatchStopSet(&g_obs); WatchStopSet(&g_prot); }

/* наблюдение за областью; целые разделы дробятся на крупные подветки */
static BOOL ObsBegin(const Scope *user, BOOL ui, const wchar_t *logOverride, BOOL conPrint)
{
  int i, k;
  WatchSet *ws = &g_obs;
  memset(ws, 0, sizeof *ws);
  ws->conPrint = conPrint;
  if (logOverride && logOverride[0]) wcsncpy(ws->log, logOverride, MAX_PATH + 15);
  for (i = 0; i < user->nexcl; i++) ScAddExcl(&ws->scope, user->excl[i]);
  for (i = 0; i < user->nroots; i++) {
    const wchar_t *root = user->roots[i];
    if (!wcschr(root, L'\\')) {
      HKEY hive = HiveFromName(root), h;
      DWORD nsub = 0, maxsub = 0, j;
      if (hive && RegOpenKeyExW(hive, L"", 0, KEY_READ | KEY_WOW64_64KEY, &h) == ERROR_SUCCESS) {
        if (RegQueryInfoKeyW(h, NULL, NULL, NULL, &nsub, &maxsub, NULL, NULL, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
          wchar_t *nm = (wchar_t *)malloc((maxsub + 2) * sizeof(wchar_t));
          for (j = 0; j < nsub; j++) {
            DWORD nl = maxsub + 1;
            wchar_t sub[2100];
            BOOL excl = FALSE;
            if (RegEnumKeyExW(h, j, nm, &nl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) continue;
            _snwprintf(sub, 2099, L"%ls\\%ls", root, nm);
            sub[2099] = 0;
            for (k = 0; k < ws->scope.nexcl; k++) if (IsUnderPath(sub, ws->scope.excl[k])) excl = TRUE;
            if (_wcsicmp(sub, L"HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet") == 0) excl = TRUE;
            if (!excl) WatchAddRoot(ws, sub, TRUE);
          }
          free(nm);
        }
        RegCloseKey(h);
      }
    } else WatchAddRoot(ws, root, TRUE);
  }
  if (ws->n == 0) { ScFree(&ws->scope); return FALSE; }
  return WatchLaunch(ws, ui);
}

/* ---- список защиты (хранится в конфигурации) ---- */
typedef struct { wchar_t path[2048]; BOOL rec; } ProtItem;
static ProtItem *g_pitems;
static int g_npitems, g_cappitems;
static BOOL g_protAuto;

static void ProtLoad(void)
{
  int i, n = (int)CfgGetInt(L"Protect", L"Count", 0);
  g_protAuto = CfgGetInt(L"Protect", L"AutoStart", 0) != 0;
  free(g_pitems);
  g_pitems = NULL; g_npitems = g_cappitems = 0;
  for (i = 0; i < n && i < 500; i++) {
    wchar_t key[32], val[2100], norm[2048];
    _snwprintf(key, 31, L"Item%d", i + 1);
    CfgGetStr(L"Protect", key, L"", val, 2100);
    if (!val[0]) continue;
    if (g_npitems == g_cappitems) { g_cappitems = g_cappitems ? g_cappitems * 2 : 16; g_pitems = (ProtItem *)realloc(g_pitems, g_cappitems * sizeof(ProtItem)); }
    if (val[1] == L'|' && NormalizeKey(val + 2, norm, 2048)) {
      wcscpy(g_pitems[g_npitems].path, norm);
      g_pitems[g_npitems].rec = val[0] != L'0';
      g_npitems++;
    }
  }
}

static void ProtSaveCfg(void)
{
  int i;
  wchar_t key[32], val[2100], num[16];
  CfgDeleteSection(L"Protect");
  _snwprintf(num, 15, L"%d", g_npitems);
  CfgSet(L"Protect", L"Count", num);
  CfgSet(L"Protect", L"AutoStart", g_protAuto ? L"1" : L"0");
  for (i = 0; i < g_npitems; i++) {
    _snwprintf(key, 31, L"Item%d", i + 1);
    _snwprintf(val, 2099, L"%c|%ls", g_pitems[i].rec ? L'1' : L'0', g_pitems[i].path);
    CfgSet(L"Protect", key, val);
  }
}

static void ProtRefreshUI(void)
{
  int i;
  if (!g_hProtLV) return;
  ListView_DeleteAllItems(g_hProtLV);
  for (i = 0; i < g_npitems; i++) {
    LVITEMW it;
    memset(&it, 0, sizeof it);
    it.mask = LVIF_TEXT; it.iItem = i; it.pszText = g_pitems[i].path;
    ListView_InsertItem(g_hProtLV, &it);
    ListView_SetItemText(g_hProtLV, i, 1, g_pitems[i].rec ? (LPWSTR)L"вся ветка" : (LPWSTR)L"только ключ");
    ListView_SetItemText(g_hProtLV, i, 2, g_prot.running ? (LPWSTR)L"защищается" : (LPWSTR)L"");
  }
  if (g_tab == 4) {
    wchar_t cnt[120];
    _snwprintf(cnt, 119, L"В списке: %d. Защита: %ls. Автозапуск: %ls", g_npitems, g_prot.running ? L"ВКЛ" : L"выкл", g_protAuto ? L"да" : L"нет");
    SetWindowTextW(g_hCount, cnt);
    SetWindowTextW(g_hBtnX[0], g_prot.running ? L"Остановить защиту" : L"Запустить защиту");
    SetWindowTextW(g_hBtnX[2], g_protAuto ? L"Автозапуск: вкл" : L"Автозапуск: выкл");
    EnableWindow(g_hBtnX[0], TRUE);
    EnableWindow(g_hBtnX[1], g_protLog[0] != 0);
    EnableWindow(g_hBtnX[2], TRUE);
    EnableWindow(g_hBtnJump, TRUE);
    EnableWindow(g_hBtnJumpNew, g_npitems > 0);
  }
}

static void ProtAddPath(const wchar_t *path, BOOL rec)
{
  wchar_t norm[2048];
  int i;
  if (!NormalizeKey(path, norm, 2048) || !wcschr(norm, L'\\')) {
    MessageBoxW(g_hMain, L"Защита целого раздела (HKEY_...) не поддерживается: укажите конкретную ветку.", APP_NAME, MB_ICONINFORMATION);
    return;
  }
  for (i = 0; i < g_npitems; i++) if (_wcsicmp(g_pitems[i].path, norm) == 0) { g_pitems[i].rec = rec; ProtSaveCfg(); ProtRefreshUI(); return; }
  if (g_npitems == g_cappitems) { g_cappitems = g_cappitems ? g_cappitems * 2 : 16; g_pitems = (ProtItem *)realloc(g_pitems, g_cappitems * sizeof(ProtItem)); }
  wcscpy(g_pitems[g_npitems].path, norm);
  g_pitems[g_npitems].rec = rec;
  g_npitems++;
  ProtSaveCfg();
  ProtRefreshUI();
  if (g_prot.running) MessageBoxW(g_hMain, L"Ветка добавлена в список. Чтобы она стала защищаться, остановите и снова запустите защиту (исходным состоянием будет считаться текущее).", APP_NAME, MB_ICONINFORMATION);
}

/* запуск защиты по списку; ui - окно прогресса */
static BOOL ProtBegin(const ProtItem *items, int n, BOOL ui, BOOL conPrint)
{
  int i;
  WatchSet *ws = &g_prot;
  memset(ws, 0, sizeof *ws);
  ws->protect = TRUE;
  ws->conPrint = conPrint;
  wcsncpy(ws->log, g_protLog, MAX_PATH + 15);
  for (i = 0; i < n; i++) {
    if (!wcschr(items[i].path, L'\\')) { Log(L"Защита: пропущен целый раздел %ls", items[i].path); continue; }
    WatchAddRoot(ws, items[i].path, items[i].rec);
  }
  if (ws->n == 0) { ScFree(&ws->scope); return FALSE; }
  return WatchLaunch(ws, ui);
}

/* ---- правка веток в текстовом редакторе ---- */
static void ClearTmpDir(void)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wchar_t pat[MAX_PATH + 8], full[MAX_PATH + 8];
  _snwprintf(pat, MAX_PATH + 7, L"%ls\\*", g_tmpDir);
  h = FindFirstFileW(pat, &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
      _snwprintf(full, MAX_PATH + 7, L"%ls\\%ls", g_tmpDir, fd.cFileName);
      SetFileAttributesW(full, FILE_ATTRIBUTE_NORMAL);
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(full); else DeleteFileW(full);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  RemoveDirectoryW(g_tmpDir);
}

/* выгрузка веток в Saved\tmp; рядом кладётся неизменяемая копия оригинала *.orig.reg */
static BOOL EditExport(TargetList *tl, BOOL ui, wchar_t *editFile, wchar_t *origFile, wchar_t *err)
{
  SaveJob *job = (SaveJob *)calloc(1, sizeof *job);
  BOOL ok = FALSE;
  err[0] = 0;
  EnsureDir(g_tmpDir);
  job->tl = tl;
  wcsncpy(job->dir, g_tmpDir, MAX_PATH - 1);
  MakeTimestamp(job->ts, 32);
  job->useTag = TRUE;
  job->combine = tl->n > 1;
  if (ui) RunBusy(SaveWorker, job, L"Выгрузка для правки");
  else { InterlockedExchange(&g_cancel, 0); SaveWorker(job); }
  if (job->ok > 0 && job->firstFile[0]) {
    size_t l;
    wcscpy(editFile, job->firstFile);
    wcscpy(origFile, job->firstFile);
    l = wcslen(origFile);
    if (l > 4) wcscpy(origFile + l - 4, L".orig.reg");
    if (CopyFileW(editFile, origFile, FALSE)) { SetFileAttributesW(origFile, FILE_ATTRIBUTE_READONLY); ok = TRUE; }
    else wcscpy(err, L"не удалось сохранить копию оригинала");
  } else wcsncpy(err, job->firstErr[0] ? job->firstErr : L"не удалось выгрузить ветку", 299);
  free(job);
  return ok;
}

/* kind: 0 - редактор по умолчанию («Правка» для .reg), 1 - указанный exe, 2 - notepad.exe */
static BOOL LaunchEditor(int kind, const wchar_t *exe, const wchar_t *file, HANDLE *hp)
{
  SHELLEXECUTEINFOW si;
  wchar_t args[MAX_PATH + 8];
  BOOL ok;
  *hp = NULL;
  memset(&si, 0, sizeof si);
  si.cbSize = sizeof si;
  si.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
  si.nShow = SW_SHOWNORMAL;
  if (kind == 0) {
    si.lpVerb = L"edit";
    si.lpFile = file;
    if (ShellExecuteExW(&si)) { *hp = si.hProcess; return TRUE; }
    Log(L"Правка: у .reg нет команды «Правка», открываю в notepad.exe");
    kind = 2;
    memset(&si, 0, sizeof si);
    si.cbSize = sizeof si;
    si.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    si.nShow = SW_SHOWNORMAL;
  }
  _snwprintf(args, MAX_PATH + 7, L"\"%ls\"", file);
  si.lpFile = kind == 1 ? exe : L"notepad.exe";
  si.lpParameters = args;
  ok = ShellExecuteExW(&si);
  if (ok) *hp = si.hProcess;
  return ok;
}

static void ActEditInEditor(int kind)
{
  TargetList tl;
  wchar_t editF[MAX_PATH + 16], origF[MAX_PATH + 16], err[300], exe[MAX_PATH] = L"", msg[1500];
  HANDLE hp = NULL;
  if (g_tab != 0 && !g_extraTarget[0]) { MessageBoxW(g_hMain, L"Откройте вкладку «Закладки» и выберите или отметьте ветки.", APP_NAME, MB_ICONINFORMATION); return; }
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  if (tl.n == 0) { MessageBoxW(g_hMain, L"Нечего править: выберите ветку (или папку с ветками) либо отметьте ветки флажками.", APP_NAME, MB_ICONINFORMATION); free(tl.t); return; }
  if (kind == 1) {
    OPENFILENAMEW o;
    memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = g_hMain;
    o.lpstrFilter = L"Программы (*.exe)\0*.exe\0Все файлы\0*.*\0";
    o.lpstrFile = exe; o.nMaxFile = MAX_PATH; o.lpstrTitle = L"Выберите текстовый редактор";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&o)) { free(tl.t); return; }
  }
  if (!EditExport(&tl, TRUE, editF, origF, err)) {
    _snwprintf(msg, 1499, L"Не удалось выгрузить ветку для правки: %ls", err);
    MessageBoxW(g_hMain, msg, APP_NAME, MB_ICONERROR);
    free(tl.t);
    return;
  }
  free(tl.t);
  if (!LaunchEditor(kind, exe, editF, &hp)) { MessageBoxW(g_hMain, L"Не удалось запустить редактор.", APP_NAME, MB_ICONERROR); return; }
  if (hp) CloseHandle(hp);
  SavedRefresh(editF);
  SwitchTab(1);
  _snwprintf(msg, 1499, L"Файл открыт в редакторе:\n%ls\n\nОригинал сохранён (его можно вернуть в реестр при ошибке):\n%ls\n\n"
             L"Когда закончите правки и сохраните файл: вкладка «Сохранённые» → папка tmp → выберите файл → «Восстановить в реестр». "
             L"Временная папка очищается при выходе из программы%ls.", editF, origF, g_clearTmp ? L"" : L" (сейчас очистка выключена в настройках)");
  MessageBoxW(g_hMain, msg, APP_NAME, MB_ICONINFORMATION);
}

/* ---- интерфейс вкладки «Наблюдение» ---- */
static void WatchClearEvents(void)
{
  int i;
  EnterCriticalSection(&g_wcs);
  for (i = 0; i < g_nwev; i++) { free(g_wev[i].d.key); free(g_wev[i].d.name); free(g_wev[i].d.o); free(g_wev[i].d.n); }
  free(g_wev);
  g_wev = NULL; g_nwev = g_capwev = 0;
  LeaveCriticalSection(&g_wcs);
}

static void WatchRefreshUI(void)
{
  WBuf b = { 0 };
  wchar_t tmp[700];
  int i;
  if (!g_hWatchInfo) return;
  wb_adds(&b, g_obs.running ? L"Состояние: ИДЁТ НАБЛЮДЕНИЕ\r\n" : L"Состояние: наблюдение не запущено\r\n");
  if (g_obs.start[0]) { _snwprintf(tmp, 699, L"Начато: %ls\r\n", g_obs.start); wb_adds(&b, tmp); }
  if (g_obs.running) { _snwprintf(tmp, 699, L"Областей слежения: %d\r\n", g_obs.n); wb_adds(&b, tmp); }
  _snwprintf(tmp, 699, L"Событий за сеанс: %lu\r\n", g_obs.total);
  wb_adds(&b, tmp);
  if (g_obs.log[0]) { wb_adds(&b, L"\r\nЛог наблюдения:\r\n"); wb_adds(&b, g_obs.log); wb_adds(&b, L"\r\n"); }
  if (g_obs.running) {
    wb_adds(&b, L"\r\nСлежу за:\r\n");
    for (i = 0; i < g_obs.n && i < 40; i++) { wb_adds(&b, g_obs.w[i].root); wb_adds(&b, g_obs.w[i].hkey ? L"\r\n" : L"   (нет доступа или ветки нет, повторяю попытки)\r\n"); }
    if (g_obs.n > 40) wb_adds(&b, L"...\r\n");
  } else {
    wb_adds(&b, L"\r\nКак пользоваться: нажмите «Начать наблюдение», выберите ветки (из закладок, целые разделы или свои). "
                L"Затем изменяйте систему как обычно: каждое изменение в этих ветках появится в списке справа и в логе.\r\n\r\n"
                L"Windows сообщает «в ветке что-то изменилось», но не называет процесс, поэтому программа пересчитывает ветку и показывает разницу. "
                L"Для целых разделов это тяжело: выбирайте конкретные ветки там, где возможно.");
  }
  SetWindowTextW(g_hWatchInfo, b.p ? b.p : L"");
  free(b.p);
  if (g_tab == 3) {
    wchar_t cnt[100];
    _snwprintf(cnt, 99, L"Событий в списке: %d", g_nwev);
    SetWindowTextW(g_hCount, cnt);
    EnableWindow(g_hBtnJump, !g_obs.running);
    EnableWindow(g_hBtnJumpNew, g_obs.running);
    EnableWindow(g_hBtnX[1], g_obs.log[0] != 0);
  }
  if (g_tab == 4) ProtRefreshUI();
}

static LRESULT WatchLvNotify(NMHDR *nh, LPARAM lp)
{
  if (nh->code == LVN_GETDISPINFOW) {
    NMLVDISPINFOW *di = (NMLVDISPINFOW *)lp;
    int i = di->item.iItem;
    EnterCriticalSection(&g_wcs);
    if ((di->item.mask & LVIF_TEXT) && i >= 0 && i < g_nwev) {
      WItem *w = &g_wev[i];
      switch (di->item.iSubItem) {
        case 0: di->item.pszText = w->time; break;
        case 1: di->item.pszText = (LPWSTR)KindLabel(w->d.kind); break;
        case 2: di->item.pszText = w->d.key; break;
        case 3: di->item.pszText = w->d.name ? (w->d.name[0] ? w->d.name : (LPWSTR)L"(по умолчанию)") : (LPWSTR)L""; break;
        case 4: di->item.pszText = w->d.o ? w->d.o : (LPWSTR)L""; break;
        case 5: di->item.pszText = w->d.n ? w->d.n : (LPWSTR)L""; break;
      }
    }
    LeaveCriticalSection(&g_wcs);
  }
  return 0;
}

static void WatchViewRefresh(void)
{
  ListView_SetItemCountEx(g_hWatchLV, g_nwev, LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
  if (g_nwev > 0) ListView_EnsureVisible(g_hWatchLV, g_nwev - 1, FALSE);
  InvalidateRect(g_hWatchLV, NULL, FALSE);
  WatchRefreshUI();
}

static void ActWatchStart(void)
{
  TargetList tl;
  SnapDlg d;
  Scope sc;
  int bad = 0;
  if (g_obs.running) { MessageBoxW(g_hMain, L"Наблюдение уже идёт. Сначала остановите его.", APP_NAME, MB_ICONINFORMATION); return; }
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  memset(&d, 0, sizeof d);
  d.nBook = tl.n;
  d.mode = 1;
  if (!RunSnapDlg(&d)) { free(tl.t); free(d.manual); return; }
  memset(&sc, 0, sizeof sc);
  if (d.useBook) { int i; for (i = 0; i < tl.n; i++) ScAddRoot(&sc, tl.t[i].path); }
  if (d.hklm) ScAddRoot(&sc, L"HKEY_LOCAL_MACHINE");
  if (d.hkcu) ScAddRoot(&sc, L"HKEY_CURRENT_USER");
  if (d.hku) ScAddRoot(&sc, L"HKEY_USERS");
  AddManualRoots(&sc, d.manual ? d.manual : L"", &bad);
  free(d.manual);
  free(tl.t);
  ScNormalizeRoots(&sc);
  if (sc.nroots == 0) {
    MessageBoxW(g_hMain, bad ? L"Не удалось распознать ни одной ветки." : L"Не выбрано ни одной ветки для наблюдения.", APP_NAME, MB_ICONINFORMATION);
    ScFree(&sc);
    return;
  }
  if (d.hklm || d.hkcu || d.hku) {
    if (MessageBoxW(g_hMain, L"Наблюдение за целым разделом создаёт заметную нагрузку: при любом изменении в нём соответствующая часть реестра пересканируется. "
                    L"Для точечного слежения выберите конкретные ветки.\n\nПродолжить?", APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) { ScFree(&sc); return; }
  }
  if (d.useExcl) LoadExclusions(&sc);
  if (!ObsBegin(&sc, TRUE, NULL, FALSE)) MessageBoxW(g_hMain, L"Наблюдение не запущено (отменено или нет доступных веток).", APP_NAME, MB_ICONINFORMATION);
  ScFree(&sc);
  SwitchTab(3);
  WatchViewRefresh();
}

static void ActWatchStop(void)
{
  if (!g_obs.running) return;
  WatchStop();
  WatchViewRefresh();
}

static void ActWatchOpenLog(void)
{
  wchar_t arg[MAX_PATH + 24];
  if (!g_obs.log[0]) return;
  _snwprintf(arg, MAX_PATH + 23, L"\"%ls\"", g_obs.log);
  ShellExecuteW(g_hMain, L"open", L"notepad.exe", arg, NULL, SW_SHOWNORMAL);
}

/* ---- интерфейс вкладки «Защита» (держать от изменений) ---- */
static void ProtGuiAppend(const wchar_t *line)
{
  int len;
  if (!g_hProtLog) return;
  len = GetWindowTextLengthW(g_hProtLog);
  if (len > 1500000) { SetWindowTextW(g_hProtLog, L""); len = 0; }
  SendMessageW(g_hProtLog, EM_SETSEL, len, len);
  SendMessageW(g_hProtLog, EM_REPLACESEL, FALSE, (LPARAM)line);
  SendMessageW(g_hProtLog, EM_REPLACESEL, FALSE, (LPARAM)L"\r\n");
}

static void ActProtAdd(void)
{
  TargetList tl;
  SnapDlg d;
  Scope sc;
  int i, bad = 0;
  memset(&tl, 0, sizeof tl);
  CollectTargets(&tl);
  memset(&d, 0, sizeof d);
  d.nBook = tl.n;
  d.mode = 2;
  if (!RunSnapDlg(&d)) { free(tl.t); free(d.manual); return; }
  memset(&sc, 0, sizeof sc);
  if (d.useBook) for (i = 0; i < tl.n; i++) ScAddRoot(&sc, tl.t[i].path);
  AddManualRoots(&sc, d.manual ? d.manual : L"", &bad);
  free(d.manual);
  free(tl.t);
  if (sc.nroots == 0) MessageBoxW(g_hMain, bad ? L"Не удалось распознать ни одной ветки." : L"Не выбрано ни одной ветки.", APP_NAME, MB_ICONINFORMATION);
  for (i = 0; i < sc.nroots; i++) ProtAddPath(sc.roots[i], d.useExcl);
  ScFree(&sc);
}

static void ActProtDel(void)
{
  int sel = -1, i, j;
  BOOL *del = (BOOL *)calloc(g_npitems + 1, sizeof(BOOL));
  while ((sel = ListView_GetNextItem(g_hProtLV, sel, LVNI_SELECTED)) >= 0) if (sel < g_npitems) del[sel] = TRUE;
  for (i = 0, j = 0; i < g_npitems; i++) if (!del[i]) g_pitems[j++] = g_pitems[i];
  if (j != g_npitems) { g_npitems = j; ProtSaveCfg(); ProtRefreshUI(); }
  free(del);
}

static void ActProtToggle(void)
{
  if (g_prot.running) {
    WatchStopSet(&g_prot);
    ProtRefreshUI();
    return;
  }
  if (g_npitems == 0) { MessageBoxW(g_hMain, L"Список пуст. Добавьте ветки кнопкой «Добавить…».", APP_NAME, MB_ICONINFORMATION); return; }
  if (MessageBoxW(g_hMain, L"Исходным состоянием будет считаться ТЕКУЩЕЕ состояние выбранных веток. При любом изменении или удалении программа "
                  L"вернёт его и запишет это в лог защиты.\n\nДля веток HKLM нужны права администратора (иначе вернуть не получится, "
                  L"и это будет записано в лог).\n\nЗапустить защиту?", APP_NAME, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  if (!ProtBegin(g_pitems, g_npitems, TRUE, FALSE)) MessageBoxW(g_hMain, L"Защита не запущена (отменена или нет доступных веток).", APP_NAME, MB_ICONINFORMATION);
  ProtRefreshUI();
}

static void ActProtOpenLog(void)
{
  wchar_t arg[MAX_PATH + 24];
  _snwprintf(arg, MAX_PATH + 23, L"\"%ls\"", g_protLog);
  ShellExecuteW(g_hMain, L"open", L"notepad.exe", arg, NULL, SW_SHOWNORMAL);
}

static void ActProtAutoToggle(void)
{
  g_protAuto = !g_protAuto;
  ProtSaveCfg();
  ProtRefreshUI();
}

/* ---- закладки без окна: модель для командной строки ---- */
typedef struct { int depth; BOOL folder; wchar_t *name, *path, *comment; } BEnt;
typedef struct { BEnt *e; int n, cap; } BModel;

static void BmInsert(BModel *m, int at, int depth, BOOL folder, const wchar_t *name, const wchar_t *path, const wchar_t *comment)
{
  BEnt *e;
  if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 32; m->e = (BEnt *)realloc(m->e, m->cap * sizeof(BEnt)); }
  memmove(&m->e[at + 1], &m->e[at], (size_t)(m->n - at) * sizeof(BEnt));
  e = &m->e[at];
  e->depth = depth; e->folder = folder;
  e->name = Dup(name); e->path = Dup(path); e->comment = Dup(comment);
  m->n++;
}

static void BmFree(BModel *m)
{
  int i;
  for (i = 0; i < m->n; i++) { free(m->e[i].name); free(m->e[i].path); free(m->e[i].comment); }
  free(m->e);
  memset(m, 0, sizeof *m);
}

static void BmParse(BModel *m, const wchar_t *text)
{
  const wchar_t *p = text;
  while (*p) {
    const wchar_t *eol = p, *f[5], *q, *fs;
    size_t fl[5];
    int nf = 0, i;
    while (*eol && *eol != L'\n') eol++;
    for (i = 0; i < 5; i++) { f[i] = NULL; fl[i] = 0; }
    fs = p;
    for (q = p; q <= eol; q++) {
      if (q == eol || (*q == L'|' && nf < 4)) {
        size_t l = (size_t)(q - fs);
        if (l && fs[l - 1] == L'\r') l--;
        f[nf] = fs; fl[nf] = l; nf++;
        fs = q + 1;
        if (q == eol) break;
      }
    }
    if (nf >= 3 && fl[0] == 1 && (f[0][0] == L'F' || f[0][0] == L'K')) {
      wchar_t dn[16], *name, *path, *cm;
      size_t dl = fl[1] < 15 ? fl[1] : 15;
      int depth;
      wcsncpy(dn, f[1], dl); dn[dl] = 0;
      depth = _wtoi(dn);
      name = Unesc(f[2], fl[2]);
      path = nf > 3 ? Unesc(f[3], fl[3]) : Dup(L"");
      cm = nf > 4 ? Unesc(f[4], fl[4]) : Dup(L"");
      BmInsert(m, m->n, depth, f[0][0] == L'F', name, path, cm);
      free(name); free(path); free(cm);
    }
    p = *eol ? eol + 1 : eol;
  }
}

static void BmText(BModel *m, WBuf *b)
{
  int i;
  wchar_t num[16];
  for (i = 0; i < m->n; i++) {
    wb_addc(b, m->e[i].folder ? L'F' : L'K');
    wb_addc(b, L'|');
    _snwprintf(num, 15, L"%d", m->e[i].depth);
    wb_adds(b, num);
    wb_addc(b, L'|'); wb_esc(b, m->e[i].name);
    wb_addc(b, L'|'); wb_esc(b, m->e[i].path);
    wb_addc(b, L'|'); wb_esc(b, m->e[i].comment);
    wb_adds(b, L"\r\n");
  }
}

static int BmSubtreeEnd(BModel *m, int idx)
{
  int d, i;
  if (idx < 0) return m->n;
  d = m->e[idx].depth;
  for (i = idx + 1; i < m->n && m->e[i].depth > d; i++) {}
  return i;
}

static int BmFindChildFolder(BModel *m, int parent, const wchar_t *name)
{
  int i, end = BmSubtreeEnd(m, parent), start = parent < 0 ? 0 : parent + 1, depth = parent < 0 ? 0 : m->e[parent].depth + 1;
  for (i = start; i < end; i++) if (m->e[i].depth == depth && m->e[i].folder && !_wcsicmp(m->e[i].name, name)) return i;
  return -1;
}

/* разбор «A/B\\C» на части (вместо wcstok: у него разная сигнатура в разных версиях mingw) */
static wchar_t *TokNext(wchar_t **state)
{
  wchar_t *q = *state, *start;
  if (!q) return NULL;
  while (*q == L'/' || *q == L'\\') q++;
  if (!*q) { *state = NULL; return NULL; }
  start = q;
  while (*q && *q != L'/' && *q != L'\\') q++;
  if (*q) { *q = 0; *state = q + 1; } else *state = NULL;
  return start;
}

/* найти или создать цепочку папок «A/B/C»; возвращает индекс последней папки (-1 - корень) */
static int BmEnsureFolders(BModel *m, const wchar_t *folderPath)
{
  wchar_t buf[600], *tok, *st;
  int parent = -1;
  if (!folderPath || !folderPath[0]) return -1;
  wcsncpy(buf, folderPath, 599); buf[599] = 0;
  for (st = buf, tok = TokNext(&st); tok; tok = TokNext(&st)) {
    int idx;
    if (!tok[0]) continue;
    idx = BmFindChildFolder(m, parent, tok);
    if (idx < 0) {
      int at = parent < 0 ? m->n : BmSubtreeEnd(m, parent);
      BmInsert(m, at, parent < 0 ? 0 : m->e[parent].depth + 1, TRUE, tok, L"", L"");
      idx = at;
    }
    parent = idx;
  }
  return parent;
}

static void BmAddKey(BModel *m, const wchar_t *folderPath, const wchar_t *name, const wchar_t *path, const wchar_t *comment)
{
  int parent = BmEnsureFolders(m, folderPath);
  int at = parent < 0 ? m->n : BmSubtreeEnd(m, parent);
  BmInsert(m, at, parent < 0 ? 0 : m->e[parent].depth + 1, FALSE, name, path, comment);
}

static void BmLoad(BModel *m) { memset(m, 0, sizeof *m); BmParse(m, g_cfgBook ? g_cfgBook : L""); }

static BOOL BmSave(BModel *m)
{
  WBuf b = { 0 };
  BOOL ok;
  BmText(m, &b);
  ok = SaveConfigWith(b.p ? b.p : L"", TRUE);
  free(b.p);
  return ok;
}

/* добавление закладки в запущенном окне (команда передаётся из командной строки) */
static HTREEITEM FindChildFolderGui(HTREEITEM parent, const wchar_t *name)
{
  HTREEITEM it;
  wchar_t t[300];
  for (it = FirstChild(parent); it; it = TreeView_GetNextSibling(g_hTree, it)) {
    NodeData *nd = GetNode(it);
    if (!nd || !nd->folder) continue;
    GetItemTextW2(it, t, 300);
    if (!_wcsicmp(t, name)) return it;
  }
  return NULL;
}

static void GuiAddBookmark(const wchar_t *key, const wchar_t *name, const wchar_t *folder)
{
  HTREEITEM parent = TVI_ROOT, it;
  wchar_t buf[600], *tok, *st, nm[300], cm[200], ts[32];
  const wchar_t *sl = wcsrchr(key, L'\\');
  CommitEdits();
  if (folder && folder[0]) {
    wcsncpy(buf, folder, 599); buf[599] = 0;
    for (st = buf, tok = TokNext(&st); tok; tok = TokNext(&st)) {
      HTREEITEM f = FindChildFolderGui(parent, tok);
      if (!f) f = InsertNode(parent, TVI_LAST, tok, TRUE, L"", L"");
      parent = f;
    }
  }
  wcsncpy(nm, name && name[0] ? name : (sl ? sl + 1 : key), 255); nm[255] = 0;
  NowStr(ts, 32);
  _snwprintf(cm, 199, L"Добавлено из командной строки: %ls", ts);
  it = InsertNode(parent, TVI_LAST, nm, FALSE, key, cm);
  if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
  (void)it;
  MarkDirty();
}

/* ====================================================================
 *  команды командной строки (без окна)
 * ==================================================================== */
static int UsageErr(const wchar_t *msg)
{
  ConPrint(L"Ошибка: %ls\nСправка: KeyShelfRegJumper.exe /?\n", msg);
  return 2;
}

static void CliSplit(TargetList *tl, wchar_t **others, int *nother)
{
  int i;
  *nother = 0;
  for (i = 0; i < g_cli.npos; i++) {
    wchar_t norm[2048];
    if (NormalizeKey(g_cli.pos[i], norm, 2048)) tl_add(tl, norm);
    else others[(*nother)++] = g_cli.pos[i];
  }
}

static BOOL IsGuiRunning(void) { return FindWindowW(CLS_MAIN, NULL) != NULL; }

static int CliJumpKey(const wchar_t *key, BOOL newWin)
{
  JumpReq *r = (JumpReq *)calloc(1, sizeof *r);
  wchar_t norm[2048];
  if (!NormalizeKey(key, norm, 2048)) { free(r); return UsageErr(L"не удалось распознать ветку реестра."); }
  wcscpy(r->path, norm);
  r->newWin = newWin;
  if (!g_jumpMutex) g_jumpMutex = CreateMutexW(NULL, FALSE, NULL);
  ConPrint(L"Открываю regedit на ветке %ls (%ls)...\n", norm, newWin ? L"новое окно /m" : L"обычный режим");
  JumpThread(r);
  if (g_jumpRc == 0) { ConPrint(L"Готово.\n"); return 0; }
  ConPrint(L"Не удалось открыть regedit (код %d). Подробности в логе.\n", g_jumpRc);
  return 1;
}

static void PrintBookmarks(BModel *m)
{
  int i;
  for (i = 0; i < m->n; i++) {
    wchar_t indent[80];
    int k, pos = 0;
    for (k = 0; k < m->e[i].depth * 2 && pos < 70; k++) indent[pos++] = L' ';
    indent[pos] = 0;
    if (m->e[i].folder) ConPrint(L"%ls%ls/\n", indent, m->e[i].name);
    else ConPrint(L"%ls%ls  ->  %ls%ls%ls\n", indent, m->e[i].name, m->e[i].path, m->e[i].comment[0] ? L"   # " : L"", m->e[i].comment);
  }
  if (m->n == 0) ConPrint(L"Закладок нет.\n");
}

static int CliAdd(void)
{
  TargetList tl;
  wchar_t *others[64], cm[200], ts[32], nm[300];
  int nother, rc = 0;
  BModel m;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (tl.n < 1) { free(tl.t); return UsageErr(L"/add: укажите ветку реестра."); }
  NowStr(ts, 32);
  _snwprintf(cm, 199, L"Добавлено из командной строки: %ls", ts);
  if (IsGuiRunning()) {
    HWND w = FindWindowW(CLS_MAIN, NULL);
    wchar_t pl[3000];
    COPYDATASTRUCT cd;
    _snwprintf(pl, 2999, L"%ls\x01%ls\x01%ls", tl.t[0].path, nother > 0 ? others[0] : L"", nother > 1 ? others[1] : L"");
    pl[2999] = 0;
    cd.dwData = 2; cd.cbData = (DWORD)((wcslen(pl) + 1) * sizeof(wchar_t)); cd.lpData = pl;
    AllowSetForegroundWindow(ASFW_ANY);
    SendMessageW(w, WM_COPYDATA, 0, (LPARAM)&cd);
    ConPrint(L"Закладка передана в открытое окно программы: %ls\n", tl.t[0].path);
    free(tl.t);
    return 0;
  }
  {
    const wchar_t *sl = wcsrchr(tl.t[0].path, L'\\');
    wcsncpy(nm, nother > 0 && others[0][0] ? others[0] : (sl ? sl + 1 : tl.t[0].path), 255);
    nm[255] = 0;
  }
  BmLoad(&m);
  BmAddKey(&m, nother > 1 ? others[1] : L"", nm, tl.t[0].path, cm);
  if (BmSave(&m)) ConPrint(L"Закладка добавлена: %ls  ->  %ls\n", nm, tl.t[0].path);
  else { ConPrint(L"Не удалось записать конфигурацию %ls\n", g_cfgFile); rc = 1; }
  BmFree(&m);
  free(tl.t);
  return rc;
}

static int CliGoto(void)
{
  BModel m;
  int i, found = -1, rc;
  wchar_t norm[2048];
  if (g_cli.npos < 1) return UsageErr(L"/goto: укажите имя закладки или путь.");
  BmLoad(&m);
  for (i = 0; i < m.n && found < 0; i++) if (!m.e[i].folder && !_wcsicmp(m.e[i].name, g_cli.pos[0])) found = i;
  if (found < 0 && NormalizeKey(g_cli.pos[0], norm, 2048)) {
    for (i = 0; i < m.n && found < 0; i++) if (!m.e[i].folder && !_wcsicmp(m.e[i].path, norm)) found = i;
  }
  if (found < 0) {
    for (i = 0; i < m.n && found < 0; i++) if (!m.e[i].folder && StrStrIW(m.e[i].name, g_cli.pos[0])) found = i;
  }
  if (found < 0) { ConPrint(L"Закладка не найдена: %ls\n", g_cli.pos[0]); BmFree(&m); return 3; }
  ConPrint(L"Закладка: %ls\n", m.e[found].name);
  rc = CliJumpKey(m.e[found].path, g_cli.newWin);
  BmFree(&m);
  return rc;
}

static int CliList(void)
{
  BModel m;
  BmLoad(&m);
  PrintBookmarks(&m);
  BmFree(&m);
  return 0;
}

static void EnsureParentDir(const wchar_t *file)
{
  wchar_t d[MAX_PATH + 8], *sl;
  wcsncpy(d, file, MAX_PATH + 7); d[MAX_PATH + 7] = 0;
  sl = wcsrchr(d, L'\\');
  if (sl && sl > d) { *sl = 0; EnsureDir(d); }
}

/* выгрузка нескольких веток в один файл */
static int ExportKeysToFile(TargetList *tl, const wchar_t *file, wchar_t *msg, size_t cap)
{
  EnsureParentDir(file);
  if (tl->n == 1) return RunRegExport(tl->t[0].path, file, msg, cap);
  {
    WBuf all = { 0 };
    wchar_t tmp[MAX_PATH + 40], tdir[MAX_PATH], *text;
    int i, ok = 0, rc = 0;
    GetTempPathW(MAX_PATH, tdir);
    for (i = 0; i < tl->n; i++) {
      wchar_t em[400];
      SetBusy(L"Экспорт %d из %d: %ls", i + 1, tl->n, tl->t[i].path);
      _snwprintf(tmp, MAX_PATH + 39, L"%lskeyshelf_%lu_%d.reg", tdir, GetTickCount(), i);
      if (RunRegExport(tl->t[i].path, tmp, em, 400) == 0) { AppendRegBody(&all, tmp); ok++; }
      else { rc = 1; _snwprintf(msg, cap - 1, L"%ls: %ls", tl->t[i].path, em); }
      DeleteFileW(tmp);
    }
    if (ok == 0) { free(all.p); return rc ? rc : 1; }
    text = (wchar_t *)malloc(((all.p ? wcslen(all.p) : 0) + 64) * sizeof(wchar_t));
    wcscpy(text, L"Windows Registry Editor Version 5.00\r\n\r\n");
    if (all.p) wcscat(text, all.p);
    if (!WriteUtf16File(file, text)) rc = 1;
    free(text); free(all.p);
    return rc;
  }
}

static int CliExport(void)
{
  TargetList tl;
  wchar_t *others[64], msg[500];
  int nother, rc;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (tl.n < 1 || nother < 1) { free(tl.t); return UsageErr(L"/export: укажите ветку (или несколько) и имя файла .reg."); }
  msg[0] = 0;
  g_conProgress = g_conIsConsole;
  rc = ExportKeysToFile(&tl, others[0], msg, 500);
  ConProgressEnd();
  if (rc == 0) ConPrint(L"Сохранено: %ls (веток: %d)\n", others[0], tl.n);
  else ConPrint(L"Не удалось выгрузить: %ls\n", msg);
  free(tl.t);
  return rc == 0 ? 0 : 1;
}

static int CliSaveTo(void)
{
  TargetList tl;
  wchar_t *others[64];
  int nother, rc;
  SaveJob *job;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (tl.n < 1) { free(tl.t); return UsageErr(L"/saveto: укажите ветку (и, при желании, заметку)."); }
  EnsureDir(g_savedDir);
  job = (SaveJob *)calloc(1, sizeof *job);
  job->tl = &tl;
  wcsncpy(job->dir, g_savedDir, MAX_PATH - 1);
  MakeTimestamp(job->ts, 32);
  if (nother > 0) wcsncpy(job->note, others[0], 199);
  job->useTag = TRUE;
  g_conProgress = g_conIsConsole;
  InterlockedExchange(&g_cancel, 0);
  SaveWorker(job);
  ConProgressEnd();
  rc = job->fail == 0 ? 0 : 1;
  if (job->ok > 0) ConPrint(L"Сохранено файлов: %d. %ls%ls\n", job->ok, tl.n == 1 ? L"Файл: " : L"Первый файл: ", job->firstFile);
  if (job->fail > 0) ConPrint(L"Не удалось: %d.\n%ls\n", job->fail, job->firstErr);
  free(job);
  free(tl.t);
  return rc;
}

static int CliScript(BOOL vbs)
{
  TargetList tl;
  wchar_t *others[64], dir[MAX_PATH];
  int nother, i, mode = 1, made = 0, failed = 0;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (tl.n < 1) { free(tl.t); return UsageErr(vbs ? L"/vbs: укажите ветку." : L"/bat: укажите ветку."); }
  wcsncpy(dir, g_batDir, MAX_PATH - 1); dir[MAX_PATH - 1] = 0;
  for (i = 0; i < nother; i++) {
    if (!_wcsicmp(others[i], L"NO") || !_wcsicmp(others[i], L"normal")) mode = 0;
    else if (!_wcsicmp(others[i], L"NW") || !_wcsicmp(others[i], L"new")) mode = 1;
    else if (!_wcsicmp(others[i], L"BOTH") || !_wcsicmp(others[i], L"all")) mode = 2;
    else { wcsncpy(dir, others[i], MAX_PATH - 1); dir[MAX_PATH - 1] = 0; }
  }
  if (!EnsureDir(dir)) { free(tl.t); ConPrint(L"Не удалось создать папку: %ls\n", dir); return 1; }
  for (i = 0; i < tl.n; i++) {
    int md;
    for (md = 0; md < 2; md++) {
      wchar_t name[400], full[MAX_PATH + 16], *text;
      BOOL nw = (md == 1);
      BOOL ok;
      if (mode == 0 && nw) continue;
      if (mode == 1 && !nw) continue;
      MakeBatName(name, 400, 250 - (int)wcslen(dir) - 1 - 4, nw, tl.t[i].path);
      _snwprintf(full, MAX_PATH + 15, L"%ls\\%ls", dir, name);
      if (vbs) {
        wcscpy(full + wcslen(full) - 4, L".vbs");
        text = BuildVbs(tl.t[i].path, nw);
        ok = text && WriteUtf16File(full, text);
      } else {
        text = BuildBat(tl.t[i].path, nw);
        ok = text && WriteUtf8File(full, text);
      }
      free(text);
      if (ok) { made++; ConPrint(L"Создан: %ls\n", full); } else { failed++; ConPrint(L"Не удалось создать: %ls\n", full); }
    }
  }
  free(tl.t);
  return failed ? 1 : 0;
}

/* ---- снимки ---- */
static void SnapEnumToArray(void)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wchar_t pat[MAX_PATH + 8], full[MAX_PATH + 24];
  int cap = 0;
  free(g_snaps);
  g_snaps = NULL;
  g_nsnaps = 0;
  _snwprintf(pat, MAX_PATH + 7, L"%ls\\*.ksn", g_snapDir);
  h = FindFirstFileW(pat, &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      SnapInfo si;
      if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
      _snwprintf(full, MAX_PATH + 23, L"%ls\\%ls", g_snapDir, fd.cFileName);
      if (!ReadSnapInfo(full, &si)) continue;
      if (g_nsnaps == cap) { cap = cap ? cap * 2 : 32; g_snaps = (SnapInfo *)realloc(g_snaps, cap * sizeof(SnapInfo)); }
      g_snaps[g_nsnaps++] = si;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  if (g_nsnaps > 1) qsort(g_snaps, g_nsnaps, sizeof(SnapInfo), QsCmpSnap);
}

/* снимок можно задать путём, именем файла в Snapshots или частью названия (берётся самый свежий) */
static BOOL ResolveSnap(const wchar_t *arg, wchar_t *out)
{
  wchar_t t[MAX_PATH + 24];
  int i;
  DWORD a = GetFileAttributesW(arg);
  if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) { wcsncpy(out, arg, MAX_PATH + 15); out[MAX_PATH + 15] = 0; return TRUE; }
  _snwprintf(t, MAX_PATH + 23, L"%ls\\%ls", g_snapDir, arg);
  a = GetFileAttributesW(t);
  if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) { wcsncpy(out, t, MAX_PATH + 15); out[MAX_PATH + 15] = 0; return TRUE; }
  _snwprintf(t, MAX_PATH + 23, L"%ls\\%ls.ksn", g_snapDir, arg);
  a = GetFileAttributesW(t);
  if (a != INVALID_FILE_ATTRIBUTES) { wcsncpy(out, t, MAX_PATH + 15); out[MAX_PATH + 15] = 0; return TRUE; }
  SnapEnumToArray();
  for (i = g_nsnaps - 1; i >= 0; i--) {
    if (StrStrIW(g_snaps[i].name, arg) || StrStrIW(PathFindFileNameW(g_snaps[i].file), arg)) { wcscpy(out, g_snaps[i].file); return TRUE; }
  }
  return FALSE;
}

static int CliSnapCmd(void)
{
  ScanJob *sj;
  int i, bad = 0;
  wchar_t *file = NULL, *name = NULL;
  if (g_cli.npos < 3) return UsageErr(L"/snap: нужны файл снимка, название и хотя бы одна ветка.");
  file = g_cli.pos[0]; name = g_cli.pos[1];
  sj = (ScanJob *)calloc(1, sizeof *sj);
  for (i = 2; i < g_cli.npos; i++) {
    wchar_t norm[2048];
    if (NormalizeKey(g_cli.pos[i], norm, 2048)) ScAddRoot(&sj->scope, norm); else bad++;
  }
  ScNormalizeRoots(&sj->scope);
  if (sj->scope.nroots == 0) { ScFree(&sj->scope); free(sj); return UsageErr(L"/snap: не удалось распознать ни одной ветки."); }
  if (g_cli.excl) LoadExclusions(&sj->scope);
  if (!wcschr(file, L'\\') && !wcschr(file, L'/') && !wcschr(file, L':')) {
    EnsureDir(g_snapDir);
    _snwprintf(sj->file, MAX_PATH + 15, L"%ls\\%ls%ls", g_snapDir, file, wcsrchr(file, L'.') ? L"" : L".ksn");
  } else { wcsncpy(sj->file, file, MAX_PATH + 15); EnsureParentDir(sj->file); }
  wcsncpy(sj->name, name, 199);
  g_conProgress = g_conIsConsole;
  InterlockedExchange(&g_cancel, 0);
  DoScanToFile(sj);
  ConProgressEnd();
  if (sj->ok) { ConPrint(L"Снимок готов: %ls\nНазвание: %ls\nДата и время: %ls\nВеток: %lu, значений: %lu, без доступа: %lu\n", sj->file, sj->name, sj->start, sj->keys, sj->vals, sj->errs); if (bad) ConPrint(L"Нераспознанных веток пропущено: %d\n", bad); }
  else ConPrint(L"%ls\n", sj->canceled ? L"Снимок отменён." : L"Не удалось создать снимок.");
  i = sj->ok ? 0 : 1;
  ScFree(&sj->scope);
  free(sj);
  return i;
}

static int CliSnapsList(void)
{
  int i;
  SnapEnumToArray();
  if (g_nsnaps == 0) { ConPrint(L"Снимков нет (папка %ls).\n", g_snapDir); return 0; }
  for (i = 0; i < g_nsnaps; i++)
    ConPrint(L"%ls  %-30ls веток %lu, значений %lu%ls\n  %ls\n", g_snaps[i].start, g_snaps[i].name, g_snaps[i].keys, g_snaps[i].vals, g_snaps[i].complete ? L"" : L"  (не завершён)", g_snaps[i].file);
  return 0;
}

static int CliCmpCmd(void)
{
  CmpJob *j;
  wchar_t a[MAX_PATH + 16], b[MAX_PATH + 16], ts[32], when[32], rp[MAX_PATH + 16];
  BOOL cur;
  if (g_cli.npos < 2) return UsageErr(L"/cmp: укажите два снимка (или снимок и current) и, при желании, файл отчёта.");
  if (!ResolveSnap(g_cli.pos[0], a)) { ConPrint(L"Снимок не найден: %ls\n", g_cli.pos[0]); return 3; }
  cur = !_wcsicmp(g_cli.pos[1], L"current");
  if (!cur && !ResolveSnap(g_cli.pos[1], b)) { ConPrint(L"Снимок не найден: %ls\n", g_cli.pos[1]); return 3; }
  j = (CmpJob *)calloc(1, sizeof *j);
  wcscpy(j->fileA, a);
  if (cur) {
    j->vsCurrent = TRUE;
    EnsureDir(g_snapDir);
    _snwprintf(j->tmpFile, MAX_PATH + 15, L"%ls\\_current.tmp", g_snapDir);
    wcscpy(j->curName, L"Текущее состояние реестра");
    wcscpy(g_cmpB, L"Текущее состояние реестра");
  } else wcscpy(j->fileB, b);
  g_conProgress = g_conIsConsole;
  InterlockedExchange(&g_cancel, 0);
  FreeDiff();
  CompareWorker(j);
  ConProgressEnd();
  if (j->vsCurrent) DeleteFileW(j->tmpFile);
  if (j->result != 1) { ConPrint(L"%ls\n", j->result == 2 ? L"Сравнение отменено." : (j->err[0] ? j->err : L"Не удалось выполнить сравнение.")); free(j); return 1; }
  NowStr(when, 32);
  wcscpy(g_cmpWhen, when);
  BuildSummary(g_cmpSummary, 900);
  if (g_cli.npos >= 3) wcsncpy(rp, g_cli.pos[2], MAX_PATH + 15);
  else {
    wchar_t nm2[600];
    EnsureDir(g_repDir);
    MakeTimestamp(ts, 32);
    MakeRegName(nm2, 600, 150, ts, L"сравнение", L"");
    _snwprintf(rp, MAX_PATH + 15, L"%ls\\%ls.txt", g_repDir, nm2);
    UniquePath(rp, MAX_PATH + 16);
  }
  EnsureParentDir(rp);
  ConPrint(L"Было:  %ls (%ls)\nСтало: %ls (%ls)\n%ls\n", g_cmpA, g_cmpTimeA, g_cmpB, g_cmpTimeB, g_cmpSummary);
  if (WriteReport(rp)) ConPrint(L"Отчёт: %ls\n", rp);
  else { ConPrint(L"Не удалось записать отчёт: %ls\n", rp); free(j); return 1; }
  free(j);
  return 0;
}

/* ---- наблюдение и защита в консоли ---- */
static void CliWait(int secs)
{
  DWORD t0 = GetTickCount();
  SetConsoleCtrlHandler(CtrlHandler, TRUE);
  while (!g_ctrlc) {
    Sleep(200);
    if (secs > 0 && GetTickCount() - t0 >= (DWORD)secs * 1000) break;
  }
}

static int CliWatchCmd(void)
{
  Scope sc;
  int i, secs = 0, first = 0;
  memset(&sc, 0, sizeof sc);
  if (g_cli.npos > 0) {
    BOOL num = g_cli.pos[0][0] != 0;
    const wchar_t *c;
    for (c = g_cli.pos[0]; *c; c++) if (*c < L'0' || *c > L'9') num = FALSE;
    if (num) { secs = _wtoi(g_cli.pos[0]); first = 1; }
  }
  for (i = first; i < g_cli.npos; i++) { wchar_t norm[2048]; if (NormalizeKey(g_cli.pos[i], norm, 2048)) ScAddRoot(&sc, norm); }
  ScNormalizeRoots(&sc);
  if (sc.nroots == 0) { ScFree(&sc); return UsageErr(L"/watch: укажите хотя бы одну ветку."); }
  if (g_cli.excl) LoadExclusions(&sc);
  g_conProgress = g_conIsConsole;
  SetConsoleCtrlHandler(CtrlHandler, TRUE);
  if (!ObsBegin(&sc, FALSE, g_cli.out[0] ? g_cli.out : NULL, TRUE)) { ConProgressEnd(); ConPrint(L"Наблюдение не запущено.\n"); ScFree(&sc); return 1; }
  ConProgressEnd();
  ScFree(&sc);
  ConPrint(L"Наблюдение запущено (областей: %d). %ls\nЛог: %ls\n\n", g_obs.n, secs > 0 ? L"Остановится само." : L"Остановить: Ctrl+C.", g_obs.log);
  CliWait(secs);
  WatchStop();
  ConPrint(L"Наблюдение остановлено. Событий: %lu\n", g_obs.total);
  return 0;
}

static int CliHoldCmd(void)
{
  TargetList tl;
  wchar_t *others[64];
  int nother, i, n = 0, rc;
  ProtItem *items;
  int secs = 0;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (nother > 0) {
    const wchar_t *c;
    BOOL num = others[0][0] != 0;
    for (c = others[0]; *c; c++) if (*c < L'0' || *c > L'9') num = FALSE;
    if (num) secs = _wtoi(others[0]);
  }
  items = (ProtItem *)calloc((tl.n > 0 ? tl.n : (g_npitems > 0 ? g_npitems : 1)) + 1, sizeof(ProtItem));
  if (tl.n > 0) {
    for (i = 0; i < tl.n; i++) { wcscpy(items[n].path, tl.t[i].path); items[n].rec = !g_cli.norec; n++; }
  } else {
    for (i = 0; i < g_npitems; i++) items[n++] = g_pitems[i];
  }
  free(tl.t);
  if (n == 0) { free(items); return UsageErr(L"/hold: укажите ветки или добавьте их в список защиты в программе."); }
  g_conProgress = g_conIsConsole;
  SetConsoleCtrlHandler(CtrlHandler, TRUE);
  if (!ProtBegin(items, n, FALSE, TRUE)) { ConProgressEnd(); ConPrint(L"Защита не запущена.\n"); free(items); return 1; }
  ConProgressEnd();
  ConPrint(L"Защита от изменений включена (веток: %d). %ls\nЛог: %ls\nДля веток HKLM нужны права администратора.\n\n", g_prot.n, secs > 0 ? L"Остановится само." : L"Остановить: Ctrl+C.", g_protLog);
  CliWait(secs);
  WatchStopSet(&g_prot);
  ConPrint(L"Защита остановлена. Событий: %lu\n", g_prot.total);
  free(items);
  rc = 0;
  return rc;
}

/* ---- правка в редакторе, импорт, очистка ---- */
static int CliOpenCmd(int kind)
{
  TargetList tl;
  wchar_t *others[64], editF[MAX_PATH + 16], origF[MAX_PATH + 16], err[300], exe[MAX_PATH] = L"";
  int nother;
  HANDLE hp = NULL;
  memset(&tl, 0, sizeof tl);
  CliSplit(&tl, others, &nother);
  if (kind == 1) {
    if (nother < 1) { free(tl.t); return UsageErr(L"/open-with: укажите путь к редактору и ветку."); }
    wcsncpy(exe, others[0], MAX_PATH - 1);
  }
  if (tl.n < 1) { free(tl.t); return UsageErr(L"/open: укажите ветку."); }
  g_conProgress = g_conIsConsole;
  if (!EditExport(&tl, FALSE, editF, origF, err)) { ConProgressEnd(); ConPrint(L"Не удалось выгрузить ветку: %ls\n", err); free(tl.t); return 1; }
  ConProgressEnd();
  free(tl.t);
  ConPrint(L"Файл для правки: %ls\nОригинал (не меняется): %ls\n", editF, origF);
  if (!LaunchEditor(kind, exe, editF, &hp)) { ConPrint(L"Не удалось запустить редактор.\n"); return 1; }
  if (g_cli.apply) {
    if (!hp) { ConPrint(L"Редактор не позволяет дождаться закрытия. Внести правки позже: /import \"%ls\"\n", editF); return 0; }
    ConPrint(L"Жду закрытия редактора...\n");
    WaitForSingleObject(hp, INFINITE);
    CloseHandle(hp);
    if (ConAsk(L"Внести изменённый файл в реестр?")) {
      wchar_t em[500];
      int rc = RunRegImport(editF, em, 500);
      if (rc == 0) ConPrint(L"Внесено в реестр. Оригинал для отката: %ls\n", origF);
      else { ConPrint(L"Не удалось внести (код %d): %ls\nНужны права администратора?\n", rc, em); return 1; }
    } else ConPrint(L"Не внесено. Позже: /import \"%ls\"\n", editF);
  } else {
    if (hp) CloseHandle(hp);
    ConPrint(L"Внести правки в реестр после редактирования: /import \"%ls\"\nОткатить к оригиналу: /import \"%ls\"\n", editF, origF);
  }
  return 0;
}

static int CliImportCmd(void)
{
  wchar_t em[500];
  int rc;
  if (g_cli.npos < 1) return UsageErr(L"/import: укажите .reg-файл.");
  if (GetFileAttributesW(g_cli.pos[0]) == INVALID_FILE_ATTRIBUTES) { ConPrint(L"Файл не найден: %ls\n", g_cli.pos[0]); return 3; }
  {
    wchar_t q[MAX_PATH + 80];
    _snwprintf(q, MAX_PATH + 79, L"Внести %ls в реестр? Значения в указанных ветках изменятся или будут созданы.", g_cli.pos[0]);
    if (!ConAsk(q)) { ConPrint(L"Отменено.\n"); return 1; }
  }
  rc = RunRegImport(g_cli.pos[0], em, 500);
  if (rc == 0) { ConPrint(L"Внесено в реестр.\n"); return 0; }
  ConPrint(L"Не удалось внести (код %d): %ls\n", rc, em);
  return 1;
}

static int CliLogCmd(void)
{
  BOOL on;
  if (g_cli.npos < 1) return UsageErr(L"/log: укажите on или off.");
  if (!_wcsicmp(g_cli.pos[0], L"on") || !_wcsicmp(g_cli.pos[0], L"1")) on = TRUE;
  else if (!_wcsicmp(g_cli.pos[0], L"off") || !_wcsicmp(g_cli.pos[0], L"0")) on = FALSE;
  else return UsageErr(L"/log: допустимые значения on и off.");
  if (IsGuiRunning()) { ConPrint(L"Программа открыта в окне: измените лог в «Настройки», иначе при закрытии окна настройка перезапишется.\n"); return 1; }
  CfgSet(L"Options", L"LogEnabled", on ? L"1" : L"0");
  if (!SaveConfigWith(g_cfgBook ? g_cfgBook : L"", g_cfgHasBook)) { ConPrint(L"Не удалось записать конфигурацию.\n"); return 1; }
  ConPrint(L"Лог %ls.\n", on ? L"включён" : L"выключен");
  return 0;
}

static int CliAddRegCmd(void)
{
  int f, rc = 0;
  BModel m;
  if (g_cli.npos < 1) return UsageErr(L"/addreg: укажите .reg-файл.");
  if (IsGuiRunning()) { ConPrint(L"Программа открыта в окне: используйте /addreg без /nogui или закройте окно.\n"); return 1; }
  BmLoad(&m);
  for (f = 0; f < g_cli.npos; f++) {
    KeyList kl;
    wchar_t folder[300], cm[300];
    int i;
    memset(&kl, 0, sizeof kl);
    if (!ParseRegFile(g_cli.pos[f], &kl) || kl.n == 0) { ConPrint(L"В файле нет веток: %ls\n", g_cli.pos[f]); kl_free(&kl); rc = 1; continue; }
    wcsncpy(folder, PathFindFileNameW(g_cli.pos[f]), 299); folder[299] = 0;
    _snwprintf(cm, 299, L"Из файла: %ls", folder);
    PathRemoveExtensionW(folder);
    for (i = 0; i < kl.n; i++) {
      wchar_t *sl = wcsrchr(kl.keys[i], L'\\');
      BmAddKey(&m, folder, sl ? sl + 1 : kl.keys[i], kl.keys[i], cm);
    }
    ConPrint(L"Из %ls добавлено веток: %d (папка «%ls»)\n", g_cli.pos[f], kl.n, folder);
    kl_free(&kl);
  }
  if (!BmSave(&m)) { ConPrint(L"Не удалось записать конфигурацию.\n"); rc = 1; }
  BmFree(&m);
  return rc;
}

static int CliProbeCmd(void)
{
  wchar_t path[2048];
  int r = GetRegeditKey(path);
  if (r == 0) { ConPrint(L"Ветка в regedit: %ls\n", path); return 0; }
  ConPrint(L"%ls\n", r == 1 ? L"regedit не запущен." : L"Не удалось прочитать ветку из окна regedit (возможно, он запущен от администратора). Подробности в логе.");
  return r;
}

static BOOL ValidServicePart(const wchar_t *s)
{
  const wchar_t *p;
  if (!s || !s[0] || wcslen(s) >= 240) return FALSE;
  for (p = s; *p; p++) if (*p == L'"' || *p == L'\\' || *p < 32) return FALSE;
  return TRUE;
}

static int CliInstallService(void)
{
  SC_HANDLE scm, svc;
  SERVICE_DESCRIPTIONW sd;
  wchar_t bin[MAX_PATH + 600], msg[500];
  if (!ValidServicePart(g_cli.serviceKey)) return UsageErr(L"/install: укажите корректное имя ключа через /key.");
  if (!g_cli.serviceName[0]) wcscpy(g_cli.serviceName, g_cli.serviceKey);
  if (!g_cli.serviceDesc[0]) wcscpy(g_cli.serviceDesc, L"Key Shelf Reg Jumper background registry monitor");
  GetModuleFileNameW(NULL, g_exe, MAX_PATH);
  _snwprintf(bin, MAX_PATH + 599, L"\"%ls\" /service /key \"%ls\"", g_exe, g_cli.serviceKey);
  scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
  if (!scm) { ConPrint(L"Не удалось открыть SCM (ошибка %lu). Нужны права администратора.\n", GetLastError()); return 1; }
  svc = CreateServiceW(scm, g_cli.serviceKey, g_cli.serviceName, SERVICE_ALL_ACCESS,
                       SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
                       bin, NULL, NULL, NULL, NULL, NULL);
  if (!svc) {
    DWORD e = GetLastError();
    CloseServiceHandle(scm);
    if (e == ERROR_SERVICE_EXISTS) ConPrint(L"Служба уже существует: %ls\n", g_cli.serviceKey);
    else ConPrint(L"Не удалось создать службу (ошибка %lu). Нужны права администратора.\n", e);
    return 1;
  }
  sd.lpDescription = g_cli.serviceDesc;
  ChangeServiceConfig2W(svc, SERVICE_CONFIG_DESCRIPTION, &sd);
  CloseServiceHandle(svc); CloseServiceHandle(scm);
  _snwprintf(msg, 499, L"Служба установлена: %ls\nИмя: %ls\nОписание: %ls", g_cli.serviceKey, g_cli.serviceName, g_cli.serviceDesc);
  ConPrint(L"%ls\n", msg);
  return 0;
}

static int CliUninstallService(void)
{
  SC_HANDLE scm, svc;
  if (!ValidServicePart(g_cli.serviceKey)) return UsageErr(L"/uninstall: укажите имя службы через /key.");
  scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
  if (!scm) { ConPrint(L"Не удалось открыть SCM (ошибка %lu).\n", GetLastError()); return 1; }
  svc = OpenServiceW(scm, g_cli.serviceKey, DELETE | SERVICE_STOP | SERVICE_QUERY_STATUS);
  if (!svc) { DWORD e = GetLastError(); CloseServiceHandle(scm); ConPrint(L"Служба не найдена (ошибка %lu).\n", e); return 3; }
  DeleteService(svc);
  CloseServiceHandle(svc); CloseServiceHandle(scm);
  ConPrint(L"Запрос на удаление службы отправлен: %ls\n", g_cli.serviceKey);
  return 0;
}

static void WINAPI KsServiceHandler(DWORD control)
{
  if (control == SERVICE_CONTROL_STOP || control == SERVICE_CONTROL_SHUTDOWN) {
    g_serviceStatus.dwCurrentState = SERVICE_STOP_PENDING;
    SetServiceStatus(g_serviceStatusHandle, &g_serviceStatus);
    if (g_serviceStopEvent) SetEvent(g_serviceStopEvent);
  }
}

static void WINAPI KsServiceMain(DWORD argc, LPWSTR *argv)
{
  (void)argc; (void)argv;
  g_serviceStatusHandle = RegisterServiceCtrlHandlerW(g_cli.serviceKey[0] ? g_cli.serviceKey : L"", KsServiceHandler);
  if (!g_serviceStatusHandle) return;
  memset(&g_serviceStatus, 0, sizeof g_serviceStatus);
  g_serviceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
  g_serviceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
  g_serviceStatus.dwCurrentState = SERVICE_START_PENDING;
  SetServiceStatus(g_serviceStatusHandle, &g_serviceStatus);
  g_serviceStopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
  if (!g_serviceStopEvent || g_npitems == 0 || !ProtBegin(g_pitems, g_npitems, FALSE, FALSE)) {
    g_serviceStatus.dwCurrentState = SERVICE_STOPPED;
    g_serviceStatus.dwWin32ExitCode = ERROR_SERVICE_NOT_FOUND;
    SetServiceStatus(g_serviceStatusHandle, &g_serviceStatus);
    return;
  }
  g_serviceStatus.dwCurrentState = SERVICE_RUNNING;
  SetServiceStatus(g_serviceStatusHandle, &g_serviceStatus);
  WaitForSingleObject(g_serviceStopEvent, INFINITE);
  WatchStopSet(&g_prot);
  g_serviceStatus.dwCurrentState = SERVICE_STOPPED;
  SetServiceStatus(g_serviceStatusHandle, &g_serviceStatus);
}

static int RunServiceMode(void)
{
  SERVICE_TABLE_ENTRYW table[2];
  memset(table, 0, sizeof table);
  table[0].lpServiceName = g_cli.serviceKey[0] ? g_cli.serviceKey : L"KeyShelfRegJumper";
  table[0].lpServiceProc = KsServiceMain;
  if (!StartServiceCtrlDispatcherW(table)) {
    ConPrint(L"Не удалось запустить службу (ошибка %lu). Запускайте программу через SCM.\n", GetLastError());
    return 1;
  }
  return 0;
}

/* главный диспетчер консольных команд */
static int RunCli(void)
{
  if (g_cli.bad) { wchar_t m[300]; _snwprintf(m, 299, L"неизвестный или конфликтующий ключ: %ls", g_cli.badArg); return UsageErr(m); }
  if (g_cli.cmd == C_NONE) { ShowHelp(); return 1; }
  switch (g_cli.cmd) {
    case C_HELP: ShowHelp(); return 0;
    case C_VERSION: ConPrint(L"Key Shelf Reg Jumper %ls\n", APP_VER); return 0;
    case C_JUMP: case C_JUMPM:
      if (g_cli.npos < 1) return UsageErr(L"укажите ветку реестра.");
      return CliJumpKey(g_cli.pos[0], g_cli.cmd == C_JUMPM);
    case C_ADD: return CliAdd();
    case C_GOTO: return CliGoto();
    case C_LIST: return CliList();
    case C_EXPORT: return CliExport();
    case C_SAVETO: return CliSaveTo();
    case C_BAT: return CliScript(FALSE);
    case C_VBS: return CliScript(TRUE);
    case C_SNAP: return CliSnapCmd();
    case C_CMP: return CliCmpCmd();
    case C_SNAPS: return CliSnapsList();
    case C_WATCH: return CliWatchCmd();
    case C_HOLD: return CliHoldCmd();
    case C_OPEN: return CliOpenCmd(0);
    case C_OPENNP: return CliOpenCmd(2);
    case C_OPENWITH: return CliOpenCmd(1);
    case C_IMPORT: return CliImportCmd();
    case C_CLEANTMP: ClearTmpDir(); ConPrint(L"Временная папка очищена: %ls\n", g_tmpDir); return 0;
    case C_LOG: return CliLogCmd();
    case C_ADDREG: return CliAddRegCmd();
    case C_PROBE: return CliProbeCmd();
    case C_INSTALL: return CliInstallService();
    case C_UNINSTALL: return CliUninstallService();
    case C_CHECKOUT: return UsageErr(L"/check-out пока требует сохранённых областей наблюдения; режим будет подключён вместе с профилями наблюдения.");
    default: break;
  }
  return 2;
}

/* ---- главное окно ---- */
static void ApplyOptions(void)
{
  HMENU m = GetMenu(g_hMain);
  CheckMenuItem(m, IDM_OPT_NEWWIN, MF_BYCOMMAND | (g_newWin ? MF_CHECKED : MF_UNCHECKED));
  CheckMenuItem(m, IDM_OPT_ONTOP, MF_BYCOMMAND | (g_onTop ? MF_CHECKED : MF_UNCHECKED));
  CheckMenuItem(m, IDM_OPT_SHELL, MF_BYCOMMAND | (ShellMenuRegistered() ? MF_CHECKED : MF_UNCHECKED));
  CheckMenuItem(m, IDM_LOGTOGGLE, MF_BYCOMMAND | (g_logOn ? MF_CHECKED : MF_UNCHECKED));
  CheckMenuItem(m, IDM_OPT_CLEARTMP, MF_BYCOMMAND | (g_clearTmp ? MF_CHECKED : MF_UNCHECKED));
  CheckMenuItem(m, IDM_OPT_PAUTO, MF_BYCOMMAND | (g_protAuto ? MF_CHECKED : MF_UNCHECKED));
  SendMessageW(g_hChkNew, BM_SETCHECK, g_newWin ? BST_CHECKED : BST_UNCHECKED, 0);
  SetWindowPos(g_hMain, g_onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void SaveSettings(void)
{
  WINDOWPLACEMENT wp;
  wchar_t b[32];
  wp.length = sizeof wp;
  if (GetWindowPlacement(g_hMain, &wp)) {
    RECT r = wp.rcNormalPosition;
    _snwprintf(b, 31, L"%ld", r.left);   WritePrivateProfileStringW(L"Window", L"X", b, g_iniFile);
    _snwprintf(b, 31, L"%ld", r.top);    WritePrivateProfileStringW(L"Window", L"Y", b, g_iniFile);
    _snwprintf(b, 31, L"%ld", r.right - r.left);  WritePrivateProfileStringW(L"Window", L"W", b, g_iniFile);
    _snwprintf(b, 31, L"%ld", r.bottom - r.top);  WritePrivateProfileStringW(L"Window", L"H", b, g_iniFile);
  }
  WritePrivateProfileStringW(L"Options", L"NewWindow", g_newWin ? L"1" : L"0", g_iniFile);
  WritePrivateProfileStringW(L"Options", L"AlwaysOnTop", g_onTop ? L"1" : L"0", g_iniFile);
  WritePrivateProfileStringW(L"Options", L"LogEnabled", g_logOn ? L"1" : L"0", g_iniFile);
  WritePrivateProfileStringW(L"Options", L"ClearTmp", g_clearTmp ? L"1" : L"0", g_iniFile);
}

static void Layout(int cw, int ch)
{
  int m = 8, tw = cw * 42 / 100, x, rw, y = m, cmTop, y1, y2, ychk, tabH = 26, cntH = 18, treeTop, treeH, bw, bw3;
  if (tw < 200) tw = 200;
  if (tw > cw - 260) tw = cw - 260;
  MoveWindow(g_hTab, m, m, tw, tabH, TRUE);
  treeTop = m + tabH;
  treeH = ch - treeTop - m - cntH - 2;
  MoveWindow(g_hTree, m, treeTop, tw, treeH, TRUE);
  MoveWindow(g_hSaved, m, treeTop, tw, treeH, TRUE);
  MoveWindow(g_hCount, m, ch - m - cntH, tw, cntH, TRUE);
  x = tw + 2 * m;
  rw = cw - x - m;
  if (rw < 100) rw = 100;
  MoveWindow(g_hLbl[0], x, y, rw, 16, TRUE); y += 18;
  MoveWindow(g_hName, x, y, rw, 22, TRUE);   y += 28;
  MoveWindow(g_hLbl[1], x, y, rw, 16, TRUE); y += 18;
  MoveWindow(g_hPath, x, y, rw, 22, TRUE);   y += 28;
  MoveWindow(g_hLbl[2], x, y, rw, 16, TRUE); y += 18;
  cmTop = y;
  y2 = ch - m - 28;
  y1 = y2 - 6 - 28;
  ychk = y1 - 6 - 20;
  MoveWindow(g_hComment, x, cmTop, rw, ychk - 6 - cmTop, TRUE);
  MoveWindow(g_hChkNew, x, ychk, rw, 20, TRUE);
  bw = (rw - 8) / 2;
  MoveWindow(g_hBtnJump, x, y1, bw, 28, TRUE);
  MoveWindow(g_hBtnJumpNew, x + bw + 8, y1, bw, 28, TRUE);
  bw3 = (rw - 16) / 3;
  MoveWindow(g_hBtnX[0], x, y2, bw3, 28, TRUE);
  MoveWindow(g_hBtnX[1], x + bw3 + 8, y2, bw3, 28, TRUE);
  MoveWindow(g_hBtnX[2], x + 2 * (bw3 + 8), y2, bw3, 28, TRUE);
  MoveWindow(g_hSnapLV, m, treeTop, tw, treeH, TRUE);
  MoveWindow(g_hSnapInfo, x, m, rw, 76, TRUE);
  MoveWindow(g_hDiffLV, x, m + 82, rw, y1 - 6 - (m + 82), TRUE);
  MoveWindow(g_hWatchInfo, m, treeTop, tw, treeH, TRUE);
  MoveWindow(g_hWatchLV, x, m, rw, y1 - 6 - m, TRUE);
  MoveWindow(g_hProtLV, m, treeTop, tw, treeH, TRUE);
  MoveWindow(g_hProtLog, x, m, rw, y1 - 6 - m, TRUE);
}

static void ShowTreeMenu(void)
{
  HMENU pm = CreatePopupMenu();
  POINT pt;
  NodeData *nd = GetNode(g_cur);
  GetCursorPos(&pt);
  if (nd && !nd->folder) {
    AppendMenuW(pm, MF_STRING, IDM_JUMP, L"Перейти в regedit");
    AppendMenuW(pm, MF_STRING, IDM_JUMPNEW, L"Перейти в новом окне (/m)");
    AppendMenuW(pm, MF_STRING, IDM_COPYPATH, L"Копировать путь");
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
    SetMenuDefaultItem(pm, IDM_JUMP, FALSE);
  }
  if (nd) {
    AppendMenuW(pm, MF_STRING, IDM_SAVE, L"Сохранить ветку(и) в .reg...\tCtrl+S");
    AppendMenuW(pm, MF_STRING, IDM_EXPBAT, L"Экспорт в .bat...");
    AppendMenuW(pm, MF_STRING, IDM_EXPRESTORE, L"Экспорт восстановления (.reg + .bat + .vbs)...");
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
  }
  AppendMenuW(pm, MF_STRING, IDM_TAKE, L"Взять ветку из открытого regedit...\tCtrl+G");
  AppendMenuW(pm, MF_STRING, IDM_NEWKEY, L"Добавить ветку\tCtrl+N");
  AppendMenuW(pm, MF_STRING, IDM_NEWFOLDER, L"Добавить папку (на этом уровне)\tCtrl+Shift+N");
  if (nd && nd->folder) AppendMenuW(pm, MF_STRING, IDM_NEWSUBFOLDER, L"Добавить подпапку (внутри)");
  AppendMenuW(pm, MF_STRING, IDM_NEWROOTFOLDER, L"Добавить папку в корень");
  if (nd) {
    AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
    AppendMenuW(pm, MF_STRING, IDM_RENAME, L"Переименовать\tF2");
    AppendMenuW(pm, MF_STRING, IDM_DELETE, L"Удалить\tDel");
  }
  AppendMenuW(pm, MF_SEPARATOR, 0, NULL);
  AppendMenuW(pm, MF_STRING, IDM_CHECKALL, L"Отметить все ветки");
  AppendMenuW(pm, MF_STRING, IDM_UNCHECKALL, L"Снять все отметки");
  TrackPopupMenu(pm, TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hMain, NULL);
  DestroyMenu(pm);
}

/* Позиция вставки при перетаскивании: 0 - внутрь папки, 1 - перед элементом, 2 - после, 3 - в конец корня */
typedef struct { HTREEITEM target; int mode; } DropPos;

static BOOL ComputeDrop(DropPos *dp)
{
  POINT pt;
  TVHITTESTINFO hi;
  RECT rc, ir;
  NodeData *tn;
  int h, rel;
  dp->target = NULL;
  dp->mode = 3;
  GetCursorPos(&pt);
  GetWindowRect(g_hTree, &rc);
  if (!PtInRect(&rc, pt)) return FALSE;
  ScreenToClient(g_hTree, &pt);
  memset(&hi, 0, sizeof hi);
  hi.pt = pt;
  TreeView_HitTest(g_hTree, &hi);
  if (!hi.hItem) return TRUE; /* пустое место: в конец корня */
  dp->target = hi.hItem;
  if (dp->target == g_drag || IsDescendant(dp->target, g_drag)) return FALSE;
  if (!TreeView_GetItemRect(g_hTree, dp->target, &ir, FALSE)) { dp->mode = 2; return TRUE; }
  h = ir.bottom - ir.top;
  if (h < 4) h = 4;
  rel = pt.y - ir.top;
  tn = GetNode(dp->target);
  if (tn && tn->folder) dp->mode = (rel < h / 4) ? 1 : (rel > h * 3 / 4) ? 2 : 0;
  else dp->mode = (rel < h / 2) ? 1 : 2;
  return TRUE;
}

static void DropFeedback(const DropPos *dp)
{
  if (!dp) { TreeView_SelectDropTarget(g_hTree, NULL); TreeView_SetInsertMark(g_hTree, NULL, FALSE); return; }
  if (dp->mode == 0) { TreeView_SetInsertMark(g_hTree, NULL, FALSE); TreeView_SelectDropTarget(g_hTree, dp->target); }
  else if (dp->mode == 1 || dp->mode == 2) { TreeView_SelectDropTarget(g_hTree, NULL); TreeView_SetInsertMark(g_hTree, dp->target, dp->mode == 2); }
  else { TreeView_SelectDropTarget(g_hTree, NULL); TreeView_SetInsertMark(g_hTree, NULL, FALSE); }
}

static void DragAutoScroll(void)
{
  POINT pt;
  RECT rc;
  GetCursorPos(&pt);
  GetClientRect(g_hTree, &rc);
  ScreenToClient(g_hTree, &pt);
  if (pt.x < 0 || pt.x >= rc.right) return;
  if (pt.y >= 0 && pt.y < 18) SendMessageW(g_hTree, WM_VSCROLL, SB_LINEUP, 0);
  else if (pt.y > rc.bottom - 18 && pt.y <= rc.bottom) SendMessageW(g_hTree, WM_VSCROLL, SB_LINEDOWN, 0);
}

static void DoDrop(const DropPos *dp)
{
  HTREEITEM parent = TVI_ROOT, after = TVI_LAST, n, prev, t = dp->target;
  CommitEdits();
  if (dp->mode == 0) { parent = t; after = TVI_LAST; }
  else if (dp->mode == 1 || dp->mode == 2) {
    parent = TreeView_GetParent(g_hTree, t);
    if (!parent) parent = TVI_ROOT;
    if (dp->mode == 2) after = t;
    else { prev = TreeView_GetPrevSibling(g_hTree, t); after = prev ? prev : TVI_FIRST; }
  }
  n = CopySub(g_drag, parent, after);
  g_cur = NULL;
  TreeView_DeleteItem(g_hTree, g_drag);
  if (parent != TVI_ROOT) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
  TreeView_SelectItem(g_hTree, n);
  InvalidateRect(g_hTree, NULL, TRUE);
  MarkDirty();
}

static void SeedDefaults(void)
{
  HTREEITEM f1 = InsertNode(TVI_ROOT, TVI_LAST, L"Автозагрузка", TRUE, L"", L"Где программы запускаются вместе с Windows");
  HTREEITEM f2 = InsertNode(TVI_ROOT, TVI_LAST, L"Контекстное меню", TRUE, L"", L"Пункты правой кнопки мыши");
  InsertNode(f1, TVI_LAST, L"Run (пользователь)", FALSE, L"HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"Автозапуск для текущего пользователя");
  InsertNode(f1, TVI_LAST, L"Run (все пользователи)", FALSE, L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run", L"Автозапуск для всех пользователей");
  InsertNode(f2, TVI_LAST, L"Меню для всех файлов", FALSE, L"HKEY_CLASSES_ROOT\\*\\shell", L"Команды, которые видны для любого файла");
  InsertNode(f2, TVI_LAST, L"Меню для папок", FALSE, L"HKEY_CLASSES_ROOT\\Directory\\shell", L"Команды для папок");
  ExpandAll(TVI_ROOT);
}

static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
  switch (m) {
    case WM_CREATE: {
      HIMAGELIST il;
      SHFILEINFOW sfi;
      wchar_t win[MAX_PATH], rg[MAX_PATH];
      HWND *all[] = { &g_hTree, &g_hName, &g_hPath, &g_hComment, &g_hBtnJump, &g_hBtnJumpNew, &g_hChkNew, &g_hTab, &g_hSaved, &g_hCount, &g_hBtnX[0], &g_hBtnX[1], &g_hBtnX[2], &g_hSnapLV, &g_hDiffLV, &g_hSnapInfo, &g_hWatchInfo, &g_hWatchLV, &g_hProtLV, &g_hProtLog };
      size_t i;
      g_hMain = h;
      g_hTree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES |
                                TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_INFOTIP | TVS_EDITLABELS | TVS_CHECKBOXES, 0, 0, 10, 10, h, (HMENU)IDC_TREE, g_hInst, NULL);
      g_hLbl[0] = CreateWindowExW(0, L"STATIC", L"Название:", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, h, (HMENU)-1, g_hInst, NULL);
      g_hName = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_NAME, g_hInst, NULL);
      g_hLbl[1] = CreateWindowExW(0, L"STATIC", L"Путь в реестре:", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, h, (HMENU)-1, g_hInst, NULL);
      g_hPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_PATH, g_hInst, NULL);
      g_hLbl[2] = CreateWindowExW(0, L"STATIC", L"Комментарий:", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, h, (HMENU)-1, g_hInst, NULL);
      g_hComment = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
                                   ES_AUTOVSCROLL | ES_WANTRETURN, 0, 0, 10, 10, h, (HMENU)IDC_COMMENT, g_hInst, NULL);
      g_hChkNew = CreateWindowExW(0, L"BUTTON", L"Открывать в отдельном окне regedit (/m)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                  0, 0, 10, 10, h, (HMENU)IDC_NEWWIN, g_hInst, NULL);
      g_hBtnJump = CreateWindowExW(0, L"BUTTON", L"Перейти", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)IDC_JUMP, g_hInst, NULL);
      g_hBtnJumpNew = CreateWindowExW(0, L"BUTTON", L"Перейти в новом окне", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)IDC_JUMPNEW, g_hInst, NULL);
      {
        TCITEMW ti;
        int k;
        g_hTab = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | TCS_FOCUSNEVER, 0, 0, 10, 10, h, (HMENU)IDC_TAB, g_hInst, NULL);
        memset(&ti, 0, sizeof ti);
        ti.mask = TCIF_TEXT;
        ti.pszText = (LPWSTR)L"Закладки";
        TabCtrl_InsertItem(g_hTab, 0, &ti);
        ti.pszText = (LPWSTR)L"Сохранённые";
        TabCtrl_InsertItem(g_hTab, 1, &ti);
        ti.pszText = (LPWSTR)L"Сравнение";
        TabCtrl_InsertItem(g_hTab, 2, &ti);
        ti.pszText = (LPWSTR)L"Наблюдение";
        TabCtrl_InsertItem(g_hTab, 3, &ti);
        ti.pszText = (LPWSTR)L"Защита";
        TabCtrl_InsertItem(g_hTab, 4, &ti);
        g_hSaved = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"", WS_CHILD | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES |
                                   TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_EDITLABELS, 0, 0, 10, 10, h, (HMENU)IDC_SAVED, g_hInst, NULL);
        g_hCount = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ENDELLIPSIS, 0, 0, 10, 10, h, (HMENU)IDC_COUNT, g_hInst, NULL);
        for (k = 0; k < 3; k++)
          g_hBtnX[k] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, h, (HMENU)(INT_PTR)(IDC_X1 + k), g_hInst, NULL);
        g_hSnapLV = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS, 0, 0, 10, 10, h, (HMENU)IDC_SNAPLV, g_hInst, NULL);
        ListView_SetExtendedListViewStyle(g_hSnapLV, LVS_EX_FULLROWSELECT);
        LvCol(g_hSnapLV, 0, L"Дата и время", 118); LvCol(g_hSnapLV, 1, L"Название", 120); LvCol(g_hSnapLV, 2, L"Веток", 52); LvCol(g_hSnapLV, 3, L"Значений", 62);
        g_hDiffLV = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_OWNERDATA, 0, 0, 10, 10, h, (HMENU)IDC_DIFFLV, g_hInst, NULL);
        ListView_SetExtendedListViewStyle(g_hDiffLV, LVS_EX_FULLROWSELECT);
        LvCol(g_hDiffLV, 0, L"Что", 120); LvCol(g_hDiffLV, 1, L"Ветка", 280); LvCol(g_hDiffLV, 2, L"Значение", 110); LvCol(g_hDiffLV, 3, L"Было", 190); LvCol(g_hDiffLV, 4, L"Стало", 190);
        g_hSnapInfo = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT, 0, 0, 10, 10, h, (HMENU)IDC_SNAPINFO, g_hInst, NULL);
        g_hWatchInfo = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_WATCHINFO, g_hInst, NULL);
        g_hWatchLV = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_OWNERDATA, 0, 0, 10, 10, h, (HMENU)IDC_WATCHLV, g_hInst, NULL);
        ListView_SetExtendedListViewStyle(g_hWatchLV, LVS_EX_FULLROWSELECT);
        LvCol(g_hWatchLV, 0, L"Время", 125); LvCol(g_hWatchLV, 1, L"Что", 120); LvCol(g_hWatchLV, 2, L"Ветка", 250); LvCol(g_hWatchLV, 3, L"Значение", 100); LvCol(g_hWatchLV, 4, L"Было", 170); LvCol(g_hWatchLV, 5, L"Стало", 170);
        g_hProtLV = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS, 0, 0, 10, 10, h, (HMENU)IDC_PROTLV, g_hInst, NULL);
        ListView_SetExtendedListViewStyle(g_hProtLV, LVS_EX_FULLROWSELECT);
        LvCol(g_hProtLV, 0, L"Ветка (держим от изменений)", 185); LvCol(g_hProtLV, 1, L"Режим", 80); LvCol(g_hProtLV, 2, L"Состояние", 85);
        g_hProtLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_PROTLOG, g_hInst, NULL);
        SendMessageW(g_hProtLog, EM_SETLIMITTEXT, 4000000, 0);
      }
      for (i = 0; i < sizeof all / sizeof all[0]; i++) DlgSetFont(*all[i]);
      for (i = 0; i < 3; i++) DlgSetFont(g_hLbl[i]);
      SendMessageW(g_hName, EM_LIMITTEXT, 255, 0);
      SendMessageW(g_hPath, EM_LIMITTEXT, 2000, 0);
      /* значки: системный список иконок */
      GetWindowsDirectoryW(win, MAX_PATH);
      _snwprintf(rg, MAX_PATH - 1, L"%ls\\regedit.exe", win);
      rg[MAX_PATH - 1] = 0;
      memset(&sfi, 0, sizeof sfi);
      il = (HIMAGELIST)SHGetFileInfoW(L"folder", FILE_ATTRIBUTE_DIRECTORY, &sfi, sizeof sfi,
                                      SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
      g_imgFolder = sfi.iIcon;
      memset(&sfi, 0, sizeof sfi);
      SHGetFileInfoW(rg, 0, &sfi, sizeof sfi, SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
      g_imgKey = sfi.iIcon;
      if (il) TreeView_SetImageList(g_hTree, il, TVSIL_NORMAL);
      memset(&sfi, 0, sizeof sfi);
      SHGetFileInfoW(L"x.reg", FILE_ATTRIBUTE_NORMAL, &sfi, sizeof sfi, SHGFI_USEFILEATTRIBUTES | SHGFI_SYSICONINDEX | SHGFI_SMALLICON);
      g_imgReg = sfi.iIcon;
      if (il) TreeView_SetImageList(g_hSaved, il, TVSIL_NORMAL);
      return 0;
    }
    case WM_SIZE:
      if (wp != SIZE_MINIMIZED) Layout(LOWORD(lp), HIWORD(lp));
      return 0;
    case WM_GETMINMAXINFO: {
      MINMAXINFO *mi = (MINMAXINFO *)lp;
      mi->ptMinTrackSize.x = 640; mi->ptMinTrackSize.y = 400;
      return 0;
    }
    case WM_SETFOCUS: SetFocus(g_tab == 0 ? g_hTree : g_hSaved); return 0;
    case WM_COMMAND: {
      int id = LOWORD(wp), code = HIWORD(wp);
      if ((id == IDC_NAME || id == IDC_PATH || id == IDC_COMMENT) && code == EN_CHANGE) {
        if (!g_loading && g_tab == 0) {
          if (id == IDC_NAME && g_cur) {
            wchar_t nb[300];
            GetWindowTextW(g_hName, nb, 300);
            Trim(nb);
            if (nb[0]) SetItemTextW2(g_cur, nb);
          }
          MarkDirty();
        }
        return 0;
      }
      switch (id) {
        case IDOK: if (GetFocus() == g_hTree) ActJump(FALSE); else if (GetFocus() == g_hSaved) SavedJump(FALSE); break;
        case IDC_JUMP: case IDM_JUMP:
          if (g_tab == 0) ActJump(FALSE); else if (g_tab == 1) SavedJump(FALSE); else if (g_tab == 2) { if (id == IDC_JUMP) ActSnapNew(); } else if (g_tab == 3) { if (id == IDC_JUMP) ActWatchStart(); } else if (id == IDC_JUMP) ActProtAdd();
          break;
        case IDC_JUMPNEW: case IDM_JUMPNEW:
          if (g_tab == 0) ActJump(TRUE); else if (g_tab == 1) SavedJump(TRUE); else if (g_tab == 2) { if (id == IDC_JUMPNEW) ActSnapCompare(); } else if (g_tab == 3) { if (id == IDC_JUMPNEW) ActWatchStop(); } else if (id == IDC_JUMPNEW) ActProtDel();
          break;
        case IDC_NEWWIN:
          g_newWin = SendMessageW(g_hChkNew, BM_GETCHECK, 0, 0) == BST_CHECKED;
          ApplyOptions();
          break;
        case IDM_OPT_NEWWIN: g_newWin = !g_newWin; ApplyOptions(); break;
        case IDM_OPT_ONTOP:  g_onTop = !g_onTop; ApplyOptions(); break;
        case IDM_OPT_SHELL:
          if (!SetShellMenu(!ShellMenuRegistered()))
            MessageBoxW(h, L"Не удалось изменить пункт контекстного меню.", APP_NAME, MB_ICONERROR);
          ApplyOptions();
          break;
        case IDM_NEWKEY: if (g_tab == 0) ActNewKey(); break;
        case IDM_NEWFOLDER: if (g_tab == 0) ActNewFolder(0); else SavedNewFolder(0); break;
        case IDM_NEWSUBFOLDER: if (g_tab == 0) ActNewFolder(1); else SavedNewFolder(1); break;
        case IDM_NEWROOTFOLDER: if (g_tab == 0) ActNewFolder(2); else SavedNewFolder(2); break;
        case IDM_RENAME:
          if (g_tab == 0) ActRename();
          else if (g_curS) { SetFocus(g_hSaved); TreeView_EditLabel(g_hSaved, g_curS); }
          break;
        case IDM_DELETE: if (g_tab == 0) ActDelete(); else SavedDelete(); break;
        case IDM_COPYPATH: ActCopyPath(); break;
        case IDM_ADDREG: ActAddReg(); break;
        case IDM_SAVE: ActSave(); break;
        case IDM_EXPBAT: ActExpBat(); break;
        case IDM_EXPRESTORE: ActExpRestore(); break;
        case IDM_OPENREG_N: OpenRegedit(FALSE); break;
        case IDM_OPENREG_W: OpenRegedit(TRUE); break;
        case IDM_CHECKALL: if (g_tab == 0) { SetCheckAll(TRUE); UpdateCount(); } break;
        case IDM_UNCHECKALL: if (g_tab == 0) { SetCheckAll(FALSE); UpdateCount(); } break;
        case IDM_REFRESH: SavedRefresh(NULL); break;
        case IDM_OPENARCH: CreateDirectoryW(g_savedDir, NULL); ShellExecuteW(h, L"open", g_savedDir, NULL, NULL, SW_SHOWNORMAL); break;
        case IDM_NOTEPAD: SavedNotepad(); break;
        case IDM_SNAPNEW: ActSnapNew(); SwitchTab(2); break;
        case IDM_SNAPCMP: if (g_tab != 2) SwitchTab(2); else ActSnapCompare(); break;
        case IDM_SNAPDEL: if (g_tab != 2) SwitchTab(2); else ActSnapDelete(); break;
        case IDM_SNAPEXCL: {
          wchar_t a[MAX_PATH + 8];
          EnsureExclFile();
          _snwprintf(a, MAX_PATH + 7, L"\"%ls\"", g_exclFile);
          ShellExecuteW(h, L"open", L"notepad.exe", a, NULL, SW_SHOWNORMAL);
          break;
        }
        case IDM_SNAPDIR: CreateDirectoryW(g_snapDir, NULL); ShellExecuteW(h, L"open", g_snapDir, NULL, NULL, SW_SHOWNORMAL); break;
        case IDM_REPDIR: CreateDirectoryW(g_repDir, NULL); ShellExecuteW(h, L"open", g_repDir, NULL, NULL, SW_SHOWNORMAL); break;
        case IDM_REPOPEN: ActSnapOpenReport(); break;
        case IDM_TAKE: ActTakeBranch(); break;
        case IDM_WSTART: ActWatchStart(); break;
        case IDM_WSTOP: ActWatchStop(); break;
        case IDM_WCLEAR: WatchClearEvents(); WatchViewRefresh(); break;
        case IDM_WLOG: ActWatchOpenLog(); break;
        case IDM_WDIR: EnsureDir(g_watchDir); ShellExecuteW(h, L"open", g_watchDir, NULL, NULL, SW_SHOWNORMAL); break;
        case IDM_PADD: ActProtAdd(); break;
        case IDM_PDEL: ActProtDel(); break;
        case IDM_PSTART: ActProtToggle(); break;
        case IDM_PLOG: ActProtOpenLog(); break;
        case IDM_EDIT_DEF: ActEditInEditor(0); break;
        case IDM_EDIT_NP: ActEditInEditor(2); break;
        case IDM_EDIT_OTHER: ActEditInEditor(1); break;
        case IDM_OPT_CLEARTMP: g_clearTmp = !g_clearTmp; ApplyOptions(); break;
        case IDM_OPT_PAUTO: ActProtAutoToggle(); ApplyOptions(); break;
        case IDM_LOGTOGGLE: g_logOn = !g_logOn; ApplyOptions(); break;
        case IDM_SHOWFILE: SavedShow(); break;
        case IDM_RESTORE: SavedRestore(); break;
        case IDC_X1: PostMessageW(h, WM_COMMAND, g_tab == 0 ? IDM_SAVE : g_tab == 1 ? IDM_NOTEPAD : g_tab == 2 ? IDM_REPOPEN : g_tab == 3 ? IDM_WCLEAR : IDM_PSTART, 0); break;
        case IDC_X2: PostMessageW(h, WM_COMMAND, g_tab == 0 ? IDM_EXPBAT : g_tab == 1 ? IDM_SHOWFILE : g_tab == 2 ? IDM_SNAPDIR : g_tab == 3 ? IDM_WLOG : IDM_PLOG, 0); break;
        case IDC_X3:
          if (g_tab == 0) OpenRegedit(g_newWin); else if (g_tab == 1) SavedRestore(); else if (g_tab == 2) ActSnapDelete(); else if (g_tab == 3) PostMessageW(h, WM_COMMAND, IDM_WDIR, 0); else ActProtAutoToggle();
          break;
        case IDM_IMPORT: ActImport(); break;
        case IDM_EXPORT: ActExport(); break;
        case IDM_EXIT: SendMessageW(h, WM_CLOSE, 0, 0); break;
        case IDM_ABOUT: {
          wchar_t b[900];
          _snwprintf(b, 899, L"%ls %ls\n\nЗакладки веток реестра с папками и комментариями.\n"
                     L"Переход в regedit, в том числе в отдельном окне (/m).\n\nДанные:\n%ls\n\nЛог:\n%ls",
                     APP_NAME, APP_VER, g_cfgFile, g_logFile);
          b[899] = 0;
          MessageBoxW(h, b, L"О программе", MB_ICONINFORMATION);
          break;
        }
      }
      return 0;
    }
    case WM_NOTIFY: {
      NMHDR *nh = (NMHDR *)lp;
      if (nh->hwndFrom == g_hTab) { if (nh->code == TCN_SELCHANGE) SwitchTab(TabCtrl_GetCurSel(g_hTab)); return 0; }
      if (nh->hwndFrom == g_hWatchLV) return WatchLvNotify(nh, lp);
      if (nh->hwndFrom == g_hSnapLV) return SnapLvNotify(nh, lp);
      if (nh->hwndFrom == g_hDiffLV) return DiffLvNotify(nh, lp);
      if (nh->hwndFrom == g_hSaved) return SavedNotify(nh, lp);
      if (nh->hwndFrom != g_hTree) break;
      switch (nh->code) {
        case TVN_SELCHANGINGW: CommitEdits(); return FALSE;
        case TVN_SELCHANGEDW: {
          NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
          g_cur = n->itemNew.hItem;
          ShowNode(g_cur);
          return 0;
        }
        case TVN_DELETEITEMW: {
          NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
          NodeData *nd = (NodeData *)n->itemOld.lParam;
          if (n->itemOld.hItem == g_cur) g_cur = NULL;
          if (nd) { free(nd->path); free(nd->comment); free(nd); }
          return 0;
        }
        case TVN_ITEMEXPANDEDW: {
          NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
          NodeData *nd = GetNode(n->itemNew.hItem);
          if (nd && nd->folder) {
            TVITEMW tv;
            memset(&tv, 0, sizeof tv);
            tv.mask = TVIF_IMAGE | TVIF_SELECTEDIMAGE;
            tv.hItem = n->itemNew.hItem;
            tv.iImage = tv.iSelectedImage = g_imgFolder;
            TreeView_SetItem(g_hTree, &tv);
          }
          return 0;
        }
        case TVN_GETINFOTIPW: {
          NMTVGETINFOTIPW *t = (NMTVGETINFOTIPW *)lp;
          NodeData *nd = GetNode(t->hItem);
          wchar_t tip[2600];
          if (nd && t->pszText && t->cchTextMax > 1) {
            tip[0] = 0;
            if (!nd->folder && nd->path[0]) wcsncat(tip, nd->path, 1200);
            if (!nd->folder && nd->path[0] && nd->comment[0]) wcscat(tip, L"\r\n");
            if (nd->comment[0]) wcsncat(tip, nd->comment, 1200);
            wcsncpy(t->pszText, tip, t->cchTextMax - 1);
            t->pszText[t->cchTextMax - 1] = 0;
          }
          return 0;
        }
        case TVN_BEGINLABELEDITW: {
          HWND e = TreeView_GetEditControl(g_hTree);
          if (e) SendMessageW(e, EM_LIMITTEXT, 255, 0);
          return FALSE;
        }
        case TVN_ENDLABELEDITW: {
          NMTVDISPINFOW *di = (NMTVDISPINFOW *)lp;
          wchar_t nb[300];
          if (!di->item.pszText) return FALSE;
          wcsncpy(nb, di->item.pszText, 299); nb[299] = 0;
          Trim(nb);
          if (!nb[0]) return FALSE;
          if (di->item.hItem == g_cur) {
            g_loading = TRUE;
            SetWindowTextW(g_hName, nb);
            g_loading = FALSE;
          }
          SetItemTextW2(di->item.hItem, nb);
          MarkDirty();
          return FALSE; /* текст уже применён вручную (с обрезкой пробелов) */
        }
        case TVN_KEYDOWN: {
          NMTVKEYDOWN *k = (NMTVKEYDOWN *)lp;
          if (k->wVKey == VK_ESCAPE && g_dragging) ReleaseCapture();
          else if (k->wVKey == VK_DELETE) ActDelete();
          else if (k->wVKey == VK_RETURN) ActJump(FALSE);
          else if (k->wVKey == VK_SPACE && g_cur) PostMessageW(h, WM_APP_CHECK, (WPARAM)g_cur, 0);
          return 0;
        }
        case NM_CLICK: {
          POINT pt;
          TVHITTESTINFO hi;
          GetCursorPos(&pt);
          ScreenToClient(g_hTree, &pt);
          memset(&hi, 0, sizeof hi);
          hi.pt = pt;
          TreeView_HitTest(g_hTree, &hi);
          if (hi.hItem && (hi.flags & TVHT_ONITEMSTATEICON)) PostMessageW(h, WM_APP_CHECK, (WPARAM)hi.hItem, 0);
          return 0;
        }
        case NM_DBLCLK: {
          NodeData *nd = GetNode(g_cur);
          if (nd && !nd->folder) { ActJump(FALSE); return TRUE; }
          return 0;
        }
        case NM_RCLICK: {
          POINT pt;
          TVHITTESTINFO hi;
          GetCursorPos(&pt);
          ScreenToClient(g_hTree, &pt);
          memset(&hi, 0, sizeof hi);
          hi.pt = pt;
          TreeView_HitTest(g_hTree, &hi);
          if (hi.flags & TVHT_ONITEM) TreeView_SelectItem(g_hTree, hi.hItem);
          ShowTreeMenu();
          return 0;
        }
        case TVN_BEGINDRAGW: {
          NMTREEVIEWW *n = (NMTREEVIEWW *)lp;
          g_drag = n->itemNew.hItem;
          g_dragging = TRUE;
          SetCapture(h);
          return 0;
        }
      }
      break;
    }
    case WM_MOUSEMOVE:
      if (g_dragging) {
        if (g_dragSaved) {
          wchar_t dest[MAX_PATH];
          HTREEITEM hl;
          BOOL ok = SavedComputeDrop(dest, &hl);
          TreeView_SelectDropTarget(g_hSaved, ok ? hl : NULL);
          SetCursor(LoadCursorW(NULL, ok ? IDC_ARROW : IDC_NO));
        } else {
          DropPos dp;
          BOOL ok = ComputeDrop(&dp);
          DropFeedback(ok ? &dp : NULL);
          SetCursor(LoadCursorW(NULL, ok ? IDC_ARROW : IDC_NO));
          DragAutoScroll();
        }
      }
      return 0;
    case WM_LBUTTONUP:
      if (g_dragging) {
        if (g_dragSaved) {
          wchar_t dest[MAX_PATH];
          HTREEITEM hl;
          BOOL ok = SavedComputeDrop(dest, &hl);
          ReleaseCapture();
          if (ok) SavedDoDrop(dest);
        } else {
          DropPos dp;
          BOOL ok = ComputeDrop(&dp);
          ReleaseCapture();
          if (ok) DoDrop(&dp);
        }
      }
      return 0;
    case WM_CAPTURECHANGED:
      if (g_dragging) {
        g_dragging = FALSE;
        if (g_dragSaved) { TreeView_SelectDropTarget(g_hSaved, NULL); g_dragSaved = FALSE; }
        else DropFeedback(NULL);
      }
      return 0;
    case WM_TIMER:
      if (wp == TIMER_SAVE) { KillTimer(h, TIMER_SAVE); if (g_dirty) SaveAll(); }
      return 0;
    case WM_COPYDATA: {
      COPYDATASTRUCT *cd = (COPYDATASTRUCT *)lp;
      if (cd->dwData == 2 && cd->lpData && cd->cbData >= 2) {
        wchar_t *s2 = (wchar_t *)malloc(cd->cbData + 4), *nm2, *fo2;
        memcpy(s2, cd->lpData, cd->cbData);
        s2[cd->cbData / 2] = 0; s2[cd->cbData / 2 + 1] = 0;
        nm2 = wcschr(s2, 1);
        if (nm2) { *nm2++ = 0; fo2 = wcschr(nm2, 1); if (fo2) *fo2++ = 0; } else fo2 = NULL;
        GuiAddBookmark(s2, nm2, fo2);
        free(s2);
        return TRUE;
      }
      if (cd->dwData == 1 && cd->lpData && cd->cbData >= 2) {
        wchar_t *s = (wchar_t *)malloc(cd->cbData + 4);
        memcpy(s, cd->lpData, cd->cbData);
        s[cd->cbData / 2] = 0;
        s[cd->cbData / 2 + 1] = 0;
        EnqueueFile(s);
        free(s);
        if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
        SetForegroundWindow(h);
        return TRUE;
      }
      return FALSE;
    }
    case WM_DROPFILES: {
      HDROP hd = (HDROP)wp;
      UINT i, n = DragQueryFileW(hd, 0xFFFFFFFF, NULL, 0);
      for (i = 0; i < n; i++) {
        wchar_t f[MAX_PATH];
        if (DragQueryFileW(hd, i, f, MAX_PATH)) EnqueueFile(f);
      }
      DragFinish(hd);
      return 0;
    }
    case WM_APP_WATCH: WatchViewRefresh(); return 0;
    case WM_APP_PROT: {
      wchar_t *t = (wchar_t *)lp;
      if (t) { ProtGuiAppend(t); free(t); }
      if (g_tab == 4) ProtRefreshUI();
      return 0;
    }
    case WM_APP_CHECK: {
      HTREEITEM it = (HTREEITEM)wp;
      NodeData *nd = GetNode(it);
      if (nd && nd->folder) {
        BOOL st = TreeView_GetCheckState(g_hTree, it) == 1;
        HTREEITEM c;
        for (c = TreeView_GetChild(g_hTree, it); c; c = TreeView_GetNextSibling(g_hTree, c)) SetCheckRec(c, st);
      }
      UpdateCount();
      return 0;
    }
    case WM_APP_SAVEDREFRESH:
      SavedRefresh(g_pendingSelect[0] ? g_pendingSelect : NULL);
      g_pendingSelect[0] = 0;
      return 0;
    case WM_APP_QUEUE: ProcessQueue(); return 0;
    case WM_APP_JUMPFAIL:
      if (wp == 1) MessageBoxW(h, L"Не удалось записать параметр LastKey в реестр (HKCU\\...\\Applets\\Regedit).", APP_NAME, MB_ICONERROR);
      else MessageBoxW(h, L"Не удалось запустить regedit.exe (возможно, вы отменили запрос UAC).", APP_NAME, MB_ICONWARNING);
      return 0;
    case WM_ENDSESSION:
      if (wp) { WatchStopAll(); if (g_clearTmp) ClearTmpDir(); SaveSettings(); SaveAll(); }
      return 0;
    case WM_CLOSE:
      WatchStopAll();
      if (g_clearTmp) ClearTmpDir();
      SaveSettings();
      SaveAll();
      DestroyWindow(h);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, wp, lp);
}

static void InitPaths(void)
{
  wchar_t *sl, test[MAX_PATH + 24];
  HANDLE t;
  GetModuleFileNameW(NULL, g_exe, MAX_PATH);
  wcscpy(g_dataDir, g_exe);
  sl = wcsrchr(g_dataDir, L'\\');
  if (sl) *sl = 0;
  _snwprintf(test, MAX_PATH + 23, L"%ls\\keyshelf.wtest", g_dataDir);
  t = CreateFileW(test, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
  if (t != INVALID_HANDLE_VALUE) CloseHandle(t);
  else {
    wchar_t ad[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", ad, MAX_PATH)) {
      _snwprintf(g_dataDir, MAX_PATH - 1, L"%ls\\KeyShelf", ad);
      g_dataDir[MAX_PATH - 1] = 0;
      CreateDirectoryW(g_dataDir, NULL);
    }
  }
  _snwprintf(g_dataFile, MAX_PATH - 1, L"%ls\\keyshelf.ksl", g_dataDir);
  _snwprintf(g_iniFile, MAX_PATH - 1, L"%ls\\keyshelf.ini", g_dataDir);
  _snwprintf(g_logFile, MAX_PATH - 1, L"%ls\\keyshelf.log", g_dataDir);
  {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(g_logFile, GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 256 * 1024) DeleteFileW(g_logFile);
  }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmd, int show)
{
  INITCOMMONCONTROLSEX icc;
  WNDCLASSEXW wc;
  NONCLIENTMETRICSW ncm;
  int argc = 0, i, x, y, w, hgt;
  wchar_t **argv;
  HANDLE mtx;
  BOOL already;
  MSG msg;
  HACCEL acc;
  ACCEL ac[7];
  HMENU mb, mf, ms, mh;
  RECT vs;
  (void)hPrev; (void)cmd;
  g_hInst = hInst;
  InitPaths();
  argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) ParseCli(argc, argv);
  _snwprintf(g_cfgFile, MAX_PATH - 1, L"%ls\\keyshelf.cfg", g_dataDir);
  if (g_cli.cfg[0]) GetFullPathNameW(g_cli.cfg, MAX_PATH, g_cfgFile, NULL);
  LoadConfig();
  _snwprintf(g_savedDir, MAX_PATH - 1, L"%ls\\Saved", g_dataDir);
  {
    wchar_t defbat[MAX_PATH];
    _snwprintf(defbat, MAX_PATH - 1, L"%ls\\Bat", g_dataDir);
    GetPrivateProfileStringW(L"Paths", L"BatDir", defbat, g_batDir, MAX_PATH, g_iniFile);
  }
  InitializeCriticalSection(&g_cs);
  InitializeCriticalSection(&g_mergeCs);
  InitializeCriticalSection(&g_wcs);
  OleInitialize(NULL);
  _snwprintf(g_watchDir, MAX_PATH - 1, L"%ls\\Watch", g_dataDir);
  _snwprintf(g_snapDir, MAX_PATH - 1, L"%ls\\Snapshots", g_dataDir);
  _snwprintf(g_repDir, MAX_PATH - 1, L"%ls\\Reports", g_dataDir);
  _snwprintf(g_exclFile, MAX_PATH - 1, L"%ls\\snapshot_exclude.txt", g_dataDir);

  _snwprintf(g_tmpDir, MAX_PATH - 1, L"%ls\\tmp", g_savedDir);
  _snwprintf(g_protLog, MAX_PATH + 15, L"%ls\\protect.log", g_watchDir);
  g_logOn = GetPrivateProfileIntW(L"Options", L"LogEnabled", 1, g_iniFile) != 0;
  g_clearTmp = GetPrivateProfileIntW(L"Options", L"ClearTmp", 1, g_iniFile) != 0;
  ProtLoad();
  if (g_cli.service) {
    ConInit();
    return RunServiceMode();
  }
  if (argc > 1) ConInit();
  if (g_cli.bad || (g_cli.cmd != C_NONE && !(g_cli.cmd == C_ADDREG && !g_cli.noGui)) || (g_cli.noGui && g_cli.cmd == C_NONE)) return RunCli();
#ifdef KS_CONSOLE
  { DWORD pl[2]; if (GetConsoleProcessList(pl, 2) <= 1) FreeConsole(); }
#endif
  mtx = CreateMutexW(NULL, FALSE, MUTEX_NAME);
  already = (GetLastError() == ERROR_ALREADY_EXISTS);
  if (already) {
    HWND other = NULL;
    for (i = 0; i < 80 && !other; i++) { other = FindWindowW(CLS_MAIN, NULL); if (!other) Sleep(100); }
    if (other) {
      AllowSetForegroundWindow(ASFW_ANY);
      if (argc >= 3 && _wcsicmp(argv[1], L"/addreg") == 0) {
        int k;
        for (k = 2; k < argc; k++) {
          COPYDATASTRUCT cd;
          cd.dwData = 1;
          cd.cbData = (DWORD)((wcslen(argv[k]) + 1) * sizeof(wchar_t));
          cd.lpData = argv[k];
          SendMessageW(other, WM_COPYDATA, 0, (LPARAM)&cd);
        }
      } else {
        if (IsIconic(other)) ShowWindow(other, SW_RESTORE);
        SetForegroundWindow(other);
      }
    }
    return 0;
  }

  g_logOn = GetPrivateProfileIntW(L"Options", L"LogEnabled", 1, g_iniFile) != 0;
  Log(L"==== запуск %ls %ls, данные: %ls ====", APP_NAME, APP_VER, g_dataDir);
  g_jumpMutex = CreateMutexW(NULL, FALSE, NULL);
  g_newWin = GetPrivateProfileIntW(L"Options", L"NewWindow", 1, g_iniFile) != 0;
  g_onTop = GetPrivateProfileIntW(L"Options", L"AlwaysOnTop", 0, g_iniFile) != 0;

  icc.dwSize = sizeof icc;
  icc.dwICC = ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES | ICC_PROGRESS_CLASS;
  InitCommonControlsEx(&icc);
  memset(&ncm, 0, sizeof ncm);
  ncm.cbSize = sizeof ncm;
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
  g_font = CreateFontIndirectW(&ncm.lfMessageFont);

  memset(&wc, 0, sizeof wc);
  wc.cbSize = sizeof wc;
  wc.lpfnWndProc = MainProc;
  wc.hInstance = hInst;
  wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.hIcon = wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(1));
  if (!wc.hIcon) wc.hIcon = wc.hIconSm = LoadIconW(NULL, IDI_APPLICATION);
  wc.lpszClassName = CLS_MAIN;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = DlgProc;
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  wc.lpszClassName = CLS_DLG;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = ExpProc;
  wc.lpszClassName = CLS_EXP;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = BusyProc;
  wc.lpszClassName = CLS_BUSY;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = SnapProc;
  wc.lpszClassName = CLS_SNAP;
  RegisterClassExW(&wc);
  wc.lpfnWndProc = PickProc;
  wc.lpszClassName = CLS_PICK;
  RegisterClassExW(&wc);

  mb = CreateMenu(); mf = CreatePopupMenu(); ms = CreatePopupMenu(); mh = CreatePopupMenu();
  AppendMenuW(mf, MF_STRING, IDM_NEWKEY, L"Добавить &ветку\tCtrl+N");
  AppendMenuW(mf, MF_STRING, IDM_NEWFOLDER, L"Добавить &папку (на этом уровне)\tCtrl+Shift+N");
  AppendMenuW(mf, MF_STRING, IDM_NEWSUBFOLDER, L"Добавить &подпапку (внутри выбранной)");
  AppendMenuW(mf, MF_STRING, IDM_NEWROOTFOLDER, L"Добавить папку в &корень");
  AppendMenuW(mf, MF_STRING, IDM_RENAME, L"&Переименовать\tF2");
  AppendMenuW(mf, MF_STRING, IDM_DELETE, L"&Удалить\tDel");
  AppendMenuW(mf, MF_SEPARATOR, 0, NULL);
  AppendMenuW(mf, MF_STRING, IDM_ADDREG, L"Добавить ветки из &.reg-файла...\tCtrl+O");
  AppendMenuW(mf, MF_STRING, IDM_IMPORT, L"&Импорт списка...");
  AppendMenuW(mf, MF_STRING, IDM_EXPORT, L"&Экспорт списка...");
  AppendMenuW(mf, MF_SEPARATOR, 0, NULL);
  AppendMenuW(mf, MF_STRING, IDM_EXIT, L"В&ыход");
  AppendMenuW(ms, MF_STRING, IDM_OPT_NEWWIN, L"Открывать в отдельном окне regedit (/m)");
  AppendMenuW(ms, MF_STRING, IDM_OPT_ONTOP, L"Поверх всех окон");
  AppendMenuW(ms, MF_SEPARATOR, 0, NULL);
  AppendMenuW(ms, MF_STRING, IDM_OPT_SHELL, L"Пункт «Добавить в Key Shelf Reg Jumper» в меню .reg-файлов");
  AppendMenuW(ms, MF_STRING, IDM_LOGTOGGLE, L"Вести лог (keyshelf.log)");
  AppendMenuW(ms, MF_STRING, IDM_OPT_CLEARTMP, L"Очищать временную папку Saved\\tmp при выходе");
  AppendMenuW(mh, MF_STRING, IDM_ABOUT, L"&О программе");
  AppendMenuW(mb, MF_POPUP, (UINT_PTR)mf, L"&Файл");
  {
    HMENU mv = CreatePopupMenu(), mc = CreatePopupMenu(), ma = CreatePopupMenu();
    AppendMenuW(mv, MF_STRING, IDM_TAKE, L"Взять ветку из открытого regedit...\tCtrl+G");
    AppendMenuW(mv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mv, MF_STRING, IDM_JUMP, L"Перейти\tEnter");
    AppendMenuW(mv, MF_STRING, IDM_JUMPNEW, L"Перейти в новом окне (/m)");
    AppendMenuW(mv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mv, MF_STRING, IDM_OPENREG_N, L"Открыть regedit (где был закрыт)");
    AppendMenuW(mv, MF_STRING, IDM_OPENREG_W, L"Открыть regedit в новом окне (/m)");
    AppendMenuW(mv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mv, MF_STRING, IDM_SAVE, L"Сохранить ветку(и) в .reg...\tCtrl+S");
    AppendMenuW(mv, MF_STRING, IDM_EXPBAT, L"Экспорт запускалки в .bat / .vbs...");
    AppendMenuW(mv, MF_STRING, IDM_EXPRESTORE, L"Экспорт восстановления (.reg + .bat + .vbs)...");
    AppendMenuW(mv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mv, MF_STRING, IDM_EDIT_DEF, L"Править в текстовом редакторе по умолчанию...");
    AppendMenuW(mv, MF_STRING, IDM_EDIT_NP, L"Править в Блокноте (notepad.exe)...");
    AppendMenuW(mv, MF_STRING, IDM_EDIT_OTHER, L"Править в другом редакторе...");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)mv, L"&Ветка");
    AppendMenuW(mc, MF_STRING, IDM_CHECKALL, L"Отметить все ветки");
    AppendMenuW(mc, MF_STRING, IDM_UNCHECKALL, L"Снять все отметки");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)mc, L"&Выбор");
    AppendMenuW(ma, MF_STRING, IDM_REFRESH, L"Обновить\tF5");
    AppendMenuW(ma, MF_STRING, IDM_OPENARCH, L"Открыть папку архива в Проводнике");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)ma, L"&Архив");
  }
  {
    HMENU mn = CreatePopupMenu();
    AppendMenuW(mn, MF_STRING, IDM_SNAPNEW, L"Сделать снимок реестра...");
    AppendMenuW(mn, MF_STRING, IDM_SNAPCMP, L"Сравнить выбранный снимок");
    AppendMenuW(mn, MF_STRING, IDM_SNAPDEL, L"Удалить снимок");
    AppendMenuW(mn, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mn, MF_STRING, IDM_SNAPEXCL, L"Изменить список исключений (шум)...");
    AppendMenuW(mn, MF_STRING, IDM_SNAPDIR, L"Открыть папку снимков");
    AppendMenuW(mn, MF_STRING, IDM_REPDIR, L"Открыть папку отчётов");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)mn, L"С&равнение");
  }
  {
    HMENU mw = CreatePopupMenu();
    AppendMenuW(mw, MF_STRING, IDM_WSTART, L"Начать наблюдение...");
    AppendMenuW(mw, MF_STRING, IDM_WSTOP, L"Остановить наблюдение");
    AppendMenuW(mw, MF_STRING, IDM_WCLEAR, L"Очистить список событий");
    AppendMenuW(mw, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mw, MF_STRING, IDM_WLOG, L"Открыть лог наблюдения");
    AppendMenuW(mw, MF_STRING, IDM_WDIR, L"Открыть папку логов наблюдения");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)mw, L"&Наблюдение");
  }
  {
    HMENU mp = CreatePopupMenu();
    AppendMenuW(mp, MF_STRING, IDM_PADD, L"Добавить ветки в список защиты...");
    AppendMenuW(mp, MF_STRING, IDM_PDEL, L"Убрать выбранные из списка");
    AppendMenuW(mp, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mp, MF_STRING, IDM_PSTART, L"Запустить / остановить защиту");
    AppendMenuW(mp, MF_STRING, IDM_PLOG, L"Открыть лог защиты");
    AppendMenuW(mp, MF_STRING, IDM_OPT_PAUTO, L"Запускать защиту при старте программы");
    AppendMenuW(mb, MF_POPUP, (UINT_PTR)mp, L"&Защита");
  }
  AppendMenuW(mb, MF_POPUP, (UINT_PTR)ms, L"&Настройки");
  AppendMenuW(mb, MF_POPUP, (UINT_PTR)mh, L"&Справка");

  w = GetPrivateProfileIntW(L"Window", L"W", 900, g_iniFile);
  hgt = GetPrivateProfileIntW(L"Window", L"H", 560, g_iniFile);
  x = GetPrivateProfileIntW(L"Window", L"X", CW_USEDEFAULT, g_iniFile);
  y = GetPrivateProfileIntW(L"Window", L"Y", CW_USEDEFAULT, g_iniFile);
  if (w < 640) w = 640;
  if (hgt < 400) hgt = 400;
  vs.left = GetSystemMetrics(SM_XVIRTUALSCREEN); vs.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
  vs.right = vs.left + GetSystemMetrics(SM_CXVIRTUALSCREEN); vs.bottom = vs.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
  if (x != CW_USEDEFAULT && (x < vs.left - 50 || x > vs.right - 100 || y < vs.top - 10 || y > vs.bottom - 100)) x = y = CW_USEDEFAULT;

  g_hMain = CreateWindowExW(0, CLS_MAIN, L"Key Shelf Reg Jumper — закладки веток реестра", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                            x, y, w, hgt, NULL, mb, hInst, NULL);
  if (!g_hMain) { Log(L"ОШИБКА: не создано окно (%lu)", GetLastError()); return 1; }

  if (g_cfgBook && g_cfgBook[0]) LoadFromText(g_cfgBook, TVI_ROOT);
  if (!g_cfgHasBook && !TreeView_GetRoot(g_hTree)) SeedDefaults(); else ExpandAll(TVI_ROOT);
  free(g_cfgBook);
  g_cfgBook = NULL;
  g_dirty = FALSE;
  if (g_migrated) { SaveAll(); FinishMigration(); }
  ShowNode(NULL);
  SavedRefresh(NULL);
  SnapListRefresh();
  SwitchTab(0);
  if (ShellMenuRegistered()) SetShellMenu(TRUE); /* обновить путь к exe, если файл переместили */
  DragAcceptFiles(g_hMain, TRUE);
  ApplyOptions();
  ShowWindow(g_hMain, show);
  UpdateWindow(g_hMain);
  ProtRefreshUI();
  if (g_protAuto && g_npitems > 0) {
    if (!ProtBegin(g_pitems, g_npitems, TRUE, FALSE)) Log(L"Защита: автозапуск не удался");
    ProtRefreshUI();
  }
  {
    HTREEITEM first = TreeView_GetRoot(g_hTree);
    if (first) TreeView_SelectItem(g_hTree, first);
  }
  UpdateCount();

  ac[0].fVirt = FCONTROL | FVIRTKEY; ac[0].key = 'N'; ac[0].cmd = IDM_NEWKEY;
  ac[1].fVirt = FCONTROL | FSHIFT | FVIRTKEY; ac[1].key = 'N'; ac[1].cmd = IDM_NEWFOLDER;
  ac[2].fVirt = FCONTROL | FVIRTKEY; ac[2].key = 'O'; ac[2].cmd = IDM_ADDREG;
  ac[3].fVirt = FVIRTKEY; ac[3].key = VK_F2; ac[3].cmd = IDM_RENAME;
  ac[4].fVirt = FCONTROL | FVIRTKEY; ac[4].key = 'S'; ac[4].cmd = IDM_SAVE;
  ac[5].fVirt = FVIRTKEY; ac[5].key = VK_F5; ac[5].cmd = IDM_REFRESH;
  ac[6].fVirt = FCONTROL | FVIRTKEY; ac[6].key = 'G'; ac[6].cmd = IDM_TAKE;
  acc = CreateAcceleratorTableW(ac, 7);

  if (argc >= 3 && _wcsicmp(argv[1], L"/addreg") == 0) {
    for (i = 2; i < argc; i++) EnqueueFile(argv[i]);
  }
  if (argv) LocalFree(argv);

  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    {
      HWND ed = TreeView_GetEditControl(g_hTree), ed2 = TreeView_GetEditControl(g_hSaved);
      if ((ed && msg.hwnd == ed) || (ed2 && msg.hwnd == ed2)) { TranslateMessage(&msg); DispatchMessageW(&msg); continue; }
    }
    if (TranslateAcceleratorW(g_hMain, acc, &msg)) continue;
    if (IsDialogMessageW(g_hMain, &msg)) continue;
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  CloseHandle(mtx);
  return (int)msg.wParam;
}

#ifdef KS_CONSOLE
int wmain(void) { return wWinMain(GetModuleHandleW(NULL), NULL, GetCommandLineW(), SW_SHOWDEFAULT); }
#endif
