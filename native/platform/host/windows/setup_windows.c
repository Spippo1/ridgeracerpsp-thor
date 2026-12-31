/* setup_windows.c: the first launch's window on Windows (Win32, common controls 6: game.manifest); the work is
 * setup/setup.c.
 *
 *   1 the image of the player's disc, checked by MD5 as it is chosen
 *   2 the data made from it, with progress
 *   3 ready: the image can be put away; Play
 *
 * After an update, or in a copy of the game unpacked in a new place, there is only 2, and the game starts by itself. The
 * game's own window comes after this one, in the same run of the program. RR_SNAPSHOT=1 starts by itself with a good
 * disc. */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host/host.h"
#include "setup.h"

#define WM_SETUP_PROGRESS (WM_APP + 1)
#define WM_SETUP_CHECKED  (WM_APP + 2)
#define WM_SETUP_DONE     (WM_APP + 3)
#define WM_SETUP_CHECKING (WM_APP + 4)

enum { ID_BACK = 100, ID_GO, ID_CANCEL, ID_PLAY, ID_QUIT, ID_PICK };
#define WIDTH 588
#define BOTTOM 330                       /* the buttons' row */
#define LONG_PATH 4096

/* The game starts no other program, and a release cannot: the two calls that do are in SDL (its processes, its web pages:
 * the game uses it for controllers alone), and are answered here, so that the program does not even ask Windows for them */
static BOOL WINAPI no_process(LPCWSTR a, LPWSTR b, LPSECURITY_ATTRIBUTES c, LPSECURITY_ATTRIBUTES d, BOOL e, DWORD f, LPVOID g, LPCWSTR h,
                              LPSTARTUPINFOW i, LPPROCESS_INFORMATION j)
{
    (void)a, (void)b, (void)c, (void)d, (void)e, (void)f, (void)g, (void)h, (void)i, (void)j;
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
static HINSTANCE WINAPI no_shell(HWND a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, INT f)
{
    (void)a, (void)b, (void)c, (void)d, (void)e, (void)f;
    return (HINSTANCE)(INT_PTR)SE_ERR_ACCESSDENIED;
}
void *const __imp_CreateProcessW = (void *)no_process;
void *const __imp_ShellExecuteW = (void *)no_shell;

static HWND s_wnd, s_bar, s_status, s_go, s_line, s_red;
static HFONT s_font, s_bold, s_title, s_mono;
static HWND s_ctl[64];
static int s_nctl, s_why, s_working, s_leaving, s_answer;       /* s_answer: -1 while it is open */
static wchar_t s_disc[LONG_PATH];
static int s_ok, s_checking, s_check;   /* s_check: the check that counts, by number */
static volatile int s_drop;             /* stops it */
static volatile int s_cancel;
static CRITICAL_SECTION s_lock;         /* over the next two */
static wchar_t s_status_text[256];
static double s_fraction;
static char s_err[1024];
static UINT s_dpi = 96;

static void to8(const wchar_t *w, char *out, int n) { if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL)) out[0] = 0; }
static void to16(const char *s, wchar_t *out, int n) { if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n)) out[0] = 0; }

const char *setup_beside(void) { return host_game_dir(); }
const char *setup_home(void) { return host_own_dir(); }

/* ---- layout ------------------------------------------------------------------------------------ */
static int px(int v) { return MulDiv(v, (int)s_dpi, 96); }

static void clear_page(void)
{
    int i;
    for (i = 0; i < s_nctl; i++)
        DestroyWindow(s_ctl[i]);
    s_nctl = 0;
    s_bar = s_status = s_go = s_red = s_line = NULL;
}

static HWND add(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, HFONT font)
{
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), s_wnd,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    if (s_nctl < 64)
        s_ctl[s_nctl++] = c;
    return c;
}

static HWND text(const char *s, int y, int h, HFONT f)
{
    wchar_t t[2048];
    to16(s, t, 2048);
    return add(L"STATIC", t, SS_LEFT | SS_NOPREFIX, 24, y, WIDTH - 48, h, 0, f);
}

static HWND button(const wchar_t *s, int x, int y, int id, int def)
{
    return add(L"BUTTON", s, WS_TABSTOP | (def ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), x, y, 100, 28, id, s_font);
}

/* ---- 1: the disc ---------------------------------------------------------------------------------- */
static void start_check(void);
static void setup(int why);

static void ready(void)
{
    if (s_go)
        EnableWindow(s_go, s_ok && !s_checking);
}

static void page_ask(void)
{
    clear_page();
    text(SETUP_ASK_TITLE, 16, 32, s_title);
    text(SETUP_ASK_TEXT, 50, 76, s_font);
    text(SETUP_DISC_TITLE, 140, 22, s_bold);
    SetWindowPos(s_ctl[s_nctl - 1], NULL, 0, 0, px(430), px(22), SWP_NOMOVE | SWP_NOZORDER);
    button(L"Choose...", WIDTH - 124, 137, ID_PICK, 0);
    text("Expected MD5  " SETUP_DISC_MD5, 166, 20, s_mono);
    SetWindowPos(s_ctl[s_nctl - 1], NULL, 0, 0, px(430), px(20), SWP_NOMOVE | SWP_NOZORDER);
    s_line = text(s_disc[0] ? "" : "No file chosen", 188, 126, s_mono);
    button(L"Quit", WIDTH - 236, BOTTOM, ID_QUIT, 0);
    s_go = button(L"Set Up", WIDTH - 124, BOTTOM, ID_GO, 1);
    if (s_disc[0])
        start_check();
    ready();
    SetFocus(s_go);
}

typedef struct check_job { int number, percent; wchar_t path[LONG_PATH]; setup_check c; } check_job;

static const wchar_t *name_of(const wchar_t *path) { return wcsrchr(path, L'\\') ? wcsrchr(path, L'\\') + 1 : path; }

static void checking(void *ctx, double f, const char *s)
{
    check_job *j = ctx;
    int now = (int)(f * 100);
    (void)s;
    if (now != j->percent)
        PostMessageW(s_wnd, WM_SETUP_CHECKING, (WPARAM)j->number, now);
    j->percent = now;
}

static DWORD WINAPI check_thread(LPVOID p)
{
    static SRWLOCK one = SRWLOCK_INIT;          /* one after another: the one before is stopped */
    check_job *j = (check_job *)p;
    char *path = malloc(LONG_PATH * 3);
    AcquireSRWLockExclusive(&one);
    if (j->number == s_check)
        s_drop = 0;
    if (path) {
        to8(j->path, path, LONG_PATH * 3);
        setup_check_disc(path, &j->c, checking, j, &s_drop);
        free(path);
    }
    ReleaseSRWLockExclusive(&one);
    PostMessageW(s_wnd, WM_SETUP_CHECKED, 0, (LPARAM)j);
    return 0;
}

static void say_checking(int percent)
{
    wchar_t t[512];
    swprintf(t, 512, L"%.400ls\r\nChecking, %d%%", name_of(s_disc), percent);
    if (s_line)
        SetWindowTextW(s_line, t);
}

static void start_check(void)
{
    check_job *j = calloc(1, sizeof *j);
    HANDLE h;
    if (!j)
        return;
    s_drop = 1;
    j->number = ++s_check;
    j->percent = -1;
    wcscpy(j->path, s_disc);
    s_ok = 0;
    s_checking++;
    say_checking(0);
    ready();
    if ((h = CreateThread(NULL, SETUP_STACK, check_thread, j, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL)) != NULL)
        CloseHandle(h);
}

static void checked(check_job *j)
{
    s_checking--;
    if (j->number == s_check) {                 /* (else another was chosen since) */
        wchar_t t[1200], note[400];
        to16(j->c.note, note, 400);
        s_ok = j->c.ok;
        swprintf(t, 1200, L"%.400ls\r\nYour file's MD5  %hs  %ls\r\n%ls", name_of(j->path), j->c.md5,
                 j->c.match ? L"\x2713 matches" : L"\x2717 does not match", note);
        if (s_line) {
            SetWindowTextW(s_line, t);
            InvalidateRect(s_line, NULL, TRUE);
        }
    }
    free(j);
    ready();
    if (getenv("RR_SNAPSHOT") && s_go && IsWindowEnabled(s_go))
        setup(SETUP_ASK);
}

static void pick(void)
{
    static const COMDLG_FILTERSPEC k[2] = { { L"Disc image (*.iso)", L"*.iso" }, { L"All files", L"*.*" } };
    IFileOpenDialog *d;
    IShellItem *it;
    PWSTR p;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d)))
        return;
    IFileOpenDialog_SetFileTypes(d, 2, k);
    if (SUCCEEDED(IFileOpenDialog_Show(d, s_wnd)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) {
        if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
            if (wcslen(p) < LONG_PATH) {
                wcscpy(s_disc, p);
                start_check();
            }
            CoTaskMemFree(p);
        }
        IShellItem_Release(it);
    }
    IFileOpenDialog_Release(d);
}

/* ---- 2: the data ------------------------------------------------------------------------------------ */
static void progress(void *ctx, double f, const char *s)
{
    (void)ctx;
    EnterCriticalSection(&s_lock);
    s_fraction = f;
    if (s)
        to16(s, s_status_text, 256);
    LeaveCriticalSection(&s_lock);
    PostMessageW(s_wnd, WM_SETUP_PROGRESS, 0, 0);
}

static DWORD WINAPI work_thread(LPVOID p)
{
    static char disc[LONG_PATH * 3];
    int ok;
    (void)p;
    to8(s_disc, disc, sizeof disc);
    ok = setup_work(s_why, disc, progress, NULL, &s_cancel, s_err, sizeof s_err);
    PostMessageW(s_wnd, WM_SETUP_DONE, (WPARAM)ok, 0);
    return 0;
}

static void setup(int why)
{
    HANDLE h;
    s_why = why;
    s_cancel = 0;
    s_working = 1;
    clear_page();
    text(why == SETUP_ASK ? SETUP_WORK_TITLE : SETUP_AGAIN_TITLE, 20, 32, s_title);
    s_bar = add(PROGRESS_CLASSW, L"", 0, 24, 76, WIDTH - 48, 22, 0, s_font);
    SendMessageW(s_bar, PBM_SETRANGE32, 0, 1000);
    s_status = text("Starting", 108, 44, s_font);
    if (why == SETUP_ASK)
        button(L"Cancel", WIDTH - 124, BOTTOM, ID_CANCEL, 0);
    h = CreateThread(NULL, SETUP_STACK, work_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (h)
        CloseHandle(h);
    else
        PostMessageW(s_wnd, WM_SETUP_DONE, 0, 0);
}

static void stop(void)
{
    s_cancel = 1;
    if (s_status)
        SetWindowTextW(s_status, L"Stopping...");
}

/* ---- 3: the result ------------------------------------------------------------------------------------ */
static void done(int ok)
{
    wchar_t t[LONG_PATH];
    s_working = 0;
    if (s_leaving) {
        s_answer = 0;
    } else if (ok && s_why != SETUP_ASK) {
        s_answer = 1;
    } else if (ok) {
        clear_page();
        text(SETUP_DONE_TITLE, 20, 32, s_title);
        text(SETUP_DONE_TEXT, 60, 42, s_bold);
        text("New versions of the game do not need it either. The game's data is in this folder:", 108, 22, s_font);
        to16(setup_data_dir(), t, LONG_PATH);
        add(L"STATIC", t, SS_LEFT | SS_NOPREFIX | SS_PATHELLIPSIS, 24, 132, WIDTH - 48, 22, 0, s_mono);
        text("Your saves and settings are in this one. Deleting it deletes them:", 162, 22, s_font);
        to16(host_save_dir(), t, LONG_PATH);
        add(L"STATIC", t, SS_LEFT | SS_NOPREFIX | SS_PATHELLIPSIS, 24, 186, WIDTH - 48, 22, 0, s_mono);
        text("Alt+Enter or F11 switches to full screen and back. Game controllers work as they are connected. Escape, or both "
             "sticks pressed in, opens the menu where the controls are, and where they can be changed.", 220, 80, s_font);
        button(L"Quit", WIDTH - 236, BOTTOM, ID_QUIT, 0);
        SetFocus(button(L"Play", WIDTH - 124, BOTTOM, ID_PLAY, 1));
    } else if (s_cancel) {
        page_ask();
    } else {
        clear_page();
        text(SETUP_FAIL_TITLE, 20, 32, s_title);
        s_red = text(s_err[0] ? s_err : "There is not enough memory.", 64, 120, s_font);
        button(L"Quit", WIDTH - 236, BOTTOM, ID_QUIT, 0);
        SetFocus(button(s_why == SETUP_ASK ? L"Back" : L"Choose Disc", WIDTH - 124, BOTTOM, ID_BACK, 1));
    }
}

/* the window closed: a setup under way is stopped first, and cleans up after itself */
static void leave(void)
{
    if (s_working) {
        s_leaving = 1;
        stop();
    } else {
        s_answer = 0;
    }
}

/* ---- the window -------------------------------------------------------------------------------------- */
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        if ((HWND)lp == s_line && s_disc[0] && !s_checking)
            SetTextColor((HDC)wp, s_ok ? RGB(0, 128, 0) : RGB(192, 0, 0));
        if (s_red && (HWND)lp == s_red)
            SetTextColor((HDC)wp, RGB(192, 0, 0));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_PICK: pick(); break;
        case ID_GO: setup(SETUP_ASK); break;
        case ID_BACK: page_ask(); break;
        case ID_CANCEL: EnableWindow((HWND)lp, FALSE); stop(); break;
        case ID_PLAY: s_answer = 1; break;
        case ID_QUIT: case IDCANCEL: leave(); break;
        }
        return 0;
    case WM_SETUP_CHECKED: checked((check_job *)lp); return 0;
    case WM_SETUP_CHECKING:
        if ((int)wp == s_check && s_checking)
            say_checking((int)lp);
        return 0;
    case WM_SETUP_PROGRESS:
        if (s_bar) {
            EnterCriticalSection(&s_lock);
            SendMessageW(s_bar, PBM_SETPOS, (WPARAM)(s_fraction * 1000), 0);
            if (!s_cancel)
                SetWindowTextW(s_status, s_status_text);
            LeaveCriticalSection(&s_lock);
        }
        return 0;
    case WM_SETUP_DONE: done((int)wp); return 0;
    case WM_CLOSE: leave(); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static HFONT font(LOGFONTW lf, int size, int weight, const wchar_t *face)
{
    if (weight)
        lf.lfWeight = weight;
    if (face)
        wcscpy(lf.lfFaceName, face);
    lf.lfHeight = MulDiv(lf.lfHeight, size, 100);
    return CreateFontIndirectW(&lf);
}

int host_setup(int why)
{
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    HMODULE user = GetModuleHandleW(L"user32.dll"), inst = GetModuleHandleW(NULL);
    UINT (WINAPI *dpi_of)(HWND) = (UINT (WINAPI *)(HWND))(void *)GetProcAddress(user, "GetDpiForWindow");
    BOOL (WINAPI *adjust)(RECT *, DWORD, BOOL, DWORD, UINT) =
        (BOOL (WINAPI *)(RECT *, DWORD, BOOL, DWORD, UINT))(void *)GetProcAddress(user, "AdjustWindowRectExForDpi");
    WNDCLASSW wc;
    NONCLIENTMETRICSW ncm;
    LOGFONTW lf;
    MONITORINFO mi;
    RECT r = { 0, 0, 0, 0 };
    MSG msg;
    HDC dc;
    int sys, com;
    InitializeCriticalSection(&s_lock);
    InitCommonControlsEx(&icc);
    com = SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED));
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"RidgeRacerSetup";
    RegisterClassW(&wc);
    s_wnd = CreateWindowExW(0, wc.lpszClassName, L"" SETUP_PRODUCT, style, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, inst, NULL);
    dc = GetDC(NULL);
    sys = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    s_dpi = dpi_of ? dpi_of(s_wnd) : (UINT)sys;
    if (!s_dpi)
        s_dpi = 96;
    r.right = px(WIDTH);
    r.bottom = px(BOTTOM + 48);
    if (!adjust || !adjust(&r, style, FALSE, 0, s_dpi))
        AdjustWindowRect(&r, style, FALSE);
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(s_wnd, MONITOR_DEFAULTTONEAREST), &mi);
    SetWindowPos(s_wnd, NULL, (mi.rcWork.left + mi.rcWork.right - r.right + r.left) / 2, (mi.rcWork.top + mi.rcWork.bottom - r.bottom + r.top) / 2,
                 r.right - r.left, r.bottom - r.top, SWP_NOZORDER);
    memset(&ncm, 0, sizeof ncm);
    ncm.cbSize = sizeof ncm;
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0);
    lf = ncm.lfMessageFont;                     /* (in the whole desktop's size) */
    lf.lfHeight = MulDiv(lf.lfHeight, (int)s_dpi, sys > 0 ? sys : 96);
    s_font = font(lf, 100, 0, NULL);
    s_bold = font(lf, 100, FW_SEMIBOLD, NULL);
    s_title = font(lf, 150, FW_SEMIBOLD, NULL);
    s_mono = font(lf, 100, 0, L"Consolas");
    if (setup_given)
        to16(setup_given, s_disc, LONG_PATH);
    s_answer = -1;
    if (why != SETUP_ASK)
        setup(why);
    else
        page_ask();
    ShowWindow(s_wnd, SW_SHOWNORMAL);
    SetForegroundWindow(s_wnd);
    while (s_answer < 0 && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(s_wnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    s_check++;                                  /* (a check still under way has nobody to tell) */
    s_drop = 1;
    clear_page();
    DestroyWindow(s_wnd);
    UnregisterClassW(wc.lpszClassName, inst);
    DeleteObject(s_font);
    DeleteObject(s_bold);
    DeleteObject(s_title);
    DeleteObject(s_mono);
    if (com)
        CoUninitialize();
    return s_answer == 1;
}
