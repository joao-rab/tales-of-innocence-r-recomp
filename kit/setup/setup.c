/* TalesOfInnocenceR-Setup.exe: the kit's setup window. Collects Project Nativ's folder, the game's folder, its licence, the
 * firmware update file and the install folder, then runs kit\install.py with Project Nativ's own Python and shows its
 * output. Win32 only, no dependencies (llvm-mingw: see build_setup.sh). Localized desktop interface.
 * The fields are remembered in TalesOfInnocenceR-Setup.ini beside the program. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00   /* (Windows 10 1607+: per-monitor DPI) */
#define WINVER 0x0A00
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define NATIV_VERSION L"v0.1.6"
#define WM_APP_OUT (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)
enum { F_NATIV, F_GAME, F_LIC, F_PUP, F_DEST, NF };
enum { ID_EDIT=100, ID_BROWSE=120, ID_START=200, ID_OPEN, ID_KEEP, ID_LANG, ID_COPY, ID_LOG };
#include "languages.h"
#include "../overrides/runtime/core/innocence_version.h"
#define SETUP_TITLE L"" INNOCENCE_RECOMP_TITLE
#define TITLE_ID L"PCSG00009"
#define REGION L"JP"
#define ACCENT RGB(0,108,102)
#define BRIGHT RGB(76,223,198)
static HINSTANCE hinst;
static HWND hwnd,h_label[NF],h_edit[NF],h_browse[NF],h_keep,h_log,h_status,h_start,h_open;
static HFONT f_ui,f_title,f_small,f_mono;
static UINT dpi = 96;
static HANDLE job, proc;
static int running, finished_ok;
static wchar_t here[MAX_PATH], ini[MAX_PATH];

static int S(int v) { return MulDiv(v, dpi, 96); }
static int exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static int is_dir(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void get_text(int i, wchar_t *out, int n) { GetWindowTextW(h_edit[i], out, n); wchar_t *e = out + wcslen(out); while (e > out && (e[-1] == L' ' || e[-1] == L'"')) *--e = 0; wchar_t *s = out; while (*s == L' ' || *s == L'"') s++; memmove(out, s, (wcslen(s) + 1) * sizeof *s); }
static void full(const wchar_t *rel, wchar_t *out) { wchar_t t[MAX_PATH * 2]; swprintf(t, MAX_PATH * 2, L"%ls\\%ls", here, rel); if (!GetFullPathNameW(t, MAX_PATH, out, NULL)) wcscpy(out, t); }

static HFONT make_font(int pt, int weight, const wchar_t *face) {
	NONCLIENTMETRICSW m = { .cbSize = sizeof m };
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0);
	LOGFONTW lf = m.lfMessageFont;
	lf.lfHeight = -MulDiv(pt, dpi, 72); lf.lfWeight = weight;
	if (face) wcscpy(lf.lfFaceName, face);
	return CreateFontIndirectW(&lf);
}

#include "design.h"

/* ---- pickers */
static int pick_folder(const wchar_t *title, wchar_t *out) {
	IFileOpenDialog *d; int ok = 0;
	if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d))) return 0;
	DWORD o; IFileOpenDialog_GetOptions(d, &o); IFileOpenDialog_SetOptions(d, o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
	if (title && *title) IFileOpenDialog_SetTitle(d, title);
	if (*out && is_dir(out)) { IShellItem *f; if (SUCCEEDED(SHCreateItemFromParsingName(out, NULL, &IID_IShellItem, (void **)&f))) { IFileOpenDialog_SetFolder(d, f); IShellItem_Release(f); } }
	if (SUCCEEDED(IFileOpenDialog_Show(d, hwnd))) {
		IShellItem *r; if (SUCCEEDED(IFileOpenDialog_GetResult(d, &r))) {
			wchar_t *p; if (SUCCEEDED(IShellItem_GetDisplayName(r, SIGDN_FILESYSPATH, &p))) { wcsncpy(out, p, MAX_PATH - 1); out[MAX_PATH - 1] = 0; CoTaskMemFree(p); ok = 1; }
			IShellItem_Release(r);
		}
	}
	IFileOpenDialog_Release(d);
	return ok;
}
static int pick_file(int which, wchar_t *out) {
	wchar_t buf[MAX_PATH]; wcscpy(buf, out);
	OPENFILENAMEW o = { .lStructSize = sizeof o, .hwndOwner = hwnd, .lpstrFile = buf, .nMaxFile = MAX_PATH, .Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR };
	o.lpstrTitle = T->label[which];
    o.lpstrFilter = which == F_PUP ? L"Vita firmware (*.PUP)\0*.PUP\0All files\0*.*\0" : L"Licence (work.bin, *.rif)\0work.bin;*.rif\0All files\0*.*\0";
	if (!GetOpenFileNameW(&o)) return 0;
	wcscpy(out, buf); return 1;
}

/* ---- remembered fields and first guesses (files beside the kit's folder) */
static const wchar_t *KEYS[NF] = { L"nativ", L"game", L"license", L"pup", L"dest" };
static void load_fields(void) {
	wchar_t v[MAX_PATH], t[MAX_PATH];
	for (int i = 0; i < NF; i++) { if (i == F_LIC) continue; GetPrivateProfileStringW(L"setup", KEYS[i], L"", v, MAX_PATH, ini); SetWindowTextW(h_edit[i], v); }
	CheckDlgButton(hwnd, ID_KEEP, GetPrivateProfileIntW(L"setup", L"keep", 1, ini) ? BST_CHECKED : BST_UNCHECKED);
	GetPrivateProfileStringW(L"setup", L"lang", L"pt", v, 8, ini); for(int i=0;i<LANGS;i++){
        SendMessageW(lang,CB_ADDSTRING,0,(LPARAM)languages[i].name);
        if(!_wcsicmp(v,languages[i].code))T=&languages[i];
    }
    SendMessageW(lang,CB_SETCURSEL,T-languages,0);
	struct { int f; const wchar_t *rel[4]; } guess[] = {
		{ F_NATIV, { L"..\\ProjectNativ", L"..\\Project Nativ", L"ProjectNativ", 0 } },
		{ F_GAME, { L"..\\PCSG00009", L"PCSG00009", 0 } },
		{ F_PUP, { L"..\\PSP2UPDAT.PUP", L"..\\PSVUPDAT.PUP", L"PSP2UPDAT.PUP", L"PSVUPDAT.PUP" } },
	};
	for (size_t g = 0; g < sizeof guess / sizeof *guess; g++) {
		if (GetWindowTextLengthW(h_edit[guess[g].f])) continue;
		for (int k = 0; k < 4 && guess[g].rel[k]; k++) { full(guess[g].rel[k], t); if (exists(t)) { SetWindowTextW(h_edit[guess[g].f], t); break; } }
	}
	if (!GetWindowTextLengthW(h_edit[F_DEST])) { full(L"..\\TalesOfInnocenceR", t); SetWindowTextW(h_edit[F_DEST], t); }
}
static void save_fields(void) {
	wchar_t v[MAX_PATH];
	for (int i = 0; i < NF; i++) { if (i == F_LIC) continue; get_text(i, v, MAX_PATH); WritePrivateProfileStringW(L"setup", KEYS[i], v, ini); }
	WritePrivateProfileStringW(L"setup", L"keep", IsDlgButtonChecked(hwnd, ID_KEEP) ? L"1" : L"0", ini);
	WritePrivateProfileStringW(L"setup", L"lang", T->code, ini);
}

/* ---- the log */
static void append(const wchar_t *s) {
	size_t n = wcslen(s); wchar_t *c = malloc((n * 2 + 1) * sizeof *c), *w = c; if (!c) return;
	for (size_t i = 0; i < n; i++) { if (s[i] == L'\r') continue; if (s[i] == L'\n') *w++ = L'\r'; *w++ = s[i]; }
	*w = 0;
	int len = GetWindowTextLengthW(h_log);
	if (len > 1500000) { SendMessageW(h_log, EM_SETSEL, 0, len / 2); SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)L""); len = GetWindowTextLengthW(h_log); }
	SendMessageW(h_log, EM_SETSEL, len, len); SendMessageW(h_log, EM_REPLACESEL, FALSE, (LPARAM)c);
	free(c);
}
static wchar_t linebuf[4096]; static size_t linelen;
static void scan_lines(const wchar_t *s) {   /* "[n/7] text": the status and the progress bar; "ERROR: text": the status */
	for (; *s; s++) {
		if (*s == L'\n' || linelen == 4095) {
			linebuf[linelen] = 0; linelen = 0;
			int n, m; if (swscanf(linebuf, L"[%d/%d]", &n, &m) == 2 && m > 0) { stage=n; refresh_status(); }
			
		} else if (*s != L'\r') linebuf[linelen++] = *s;
	}
}

static DWORD WINAPI reader(LPVOID h) {
	char buf[8192], carry[8]; int nc = 0; DWORD n;
	while (ReadFile((HANDLE)h, buf + 0, sizeof buf - 8, &n, NULL) && n) {
		char all[8200]; memcpy(all, carry, nc); memcpy(all + nc, buf, n); int len = nc + (int)n; nc = 0;
		int cut = len;   /* (a UTF-8 sequence split between reads waits for its end) */
		for (int k = 1; k <= 3 && k <= len; k++) {
			unsigned char b = (unsigned char)all[len - k];
			if ((b & 0xC0) == 0x80) continue;
			int need = b >= 0xF0 ? 4 : b >= 0xE0 ? 3 : b >= 0xC0 ? 2 : 1;
			if (need > k) cut = len - k;
			break;
		}
		nc = len - cut; memcpy(carry, all + cut, nc);
		int wn = MultiByteToWideChar(CP_UTF8, 0, all, cut, NULL, 0);
		wchar_t *w = malloc((wn + 1) * sizeof *w); if (!w) continue;
		MultiByteToWideChar(CP_UTF8, 0, all, cut, w, wn); w[wn] = 0;
		PostMessageW(hwnd, WM_APP_OUT, 0, (LPARAM)w);
	}
	CloseHandle((HANDLE)h);
	WaitForSingleObject(proc, INFINITE);
	DWORD code = 1; GetExitCodeProcess(proc, &code);
	PostMessageW(hwnd, WM_APP_DONE, code, 0);
	return 0;
}

static void enable_inputs(BOOL on) {
	for (int i = 0; i < NF; i++) { EnableWindow(h_edit[i], on); EnableWindow(h_browse[i], on); }
	EnableWindow(h_keep, on); EnableWindow(h_start, on);
}

static void start(void) {
	wchar_t v[NF][MAX_PATH], t[MAX_PATH];
	for (int i = 0; i < NF; i++) get_text(i, v[i], MAX_PATH);
	for (int i = 0; i < NF; i++) if (i != F_LIC && i != F_PUP && !*v[i]) { MessageBoxW(hwnd, T->need[i], SETUP_TITLE, MB_ICONWARNING); SetFocus(h_edit[i]); return; }
	swprintf(t, MAX_PATH, L"%ls\\python\\python.exe", v[F_NATIV]);
	if (!exists(t)) { MessageBoxW(hwnd, T->bad_nativ, SETUP_TITLE, MB_ICONWARNING); SetFocus(h_edit[F_NATIV]); return; }
	wchar_t eb[MAX_PATH], sy[MAX_PATH]; swprintf(eb, MAX_PATH, L"%ls\\eboot.bin", v[F_GAME]); swprintf(sy, MAX_PATH, L"%ls\\sce_sys", v[F_GAME]);
	if (!exists(eb) || !is_dir(sy)) { MessageBoxW(hwnd, T->bad_game, SETUP_TITLE, MB_ICONWARNING); SetFocus(h_edit[F_GAME]); return; }
	save_fields();
	wchar_t script[MAX_PATH]; full(L"kit\\install.py", script);
	static wchar_t cmd[8 * MAX_PATH];
	swprintf(cmd, 8 * MAX_PATH, L"\"%ls\" -X utf8 -u \"%ls\" --nativ \"%ls\" --game \"%ls\" --dest \"%ls\"%ls%ls%ls%ls%ls%ls",
	         t, script, v[F_NATIV], v[F_GAME], v[F_DEST],
	         *v[F_PUP] ? L" --pup \"" : L"", v[F_PUP], *v[F_PUP] ? L"\"" : L"",
	         *v[F_LIC] ? L" --license \"" : L"", v[F_LIC], *v[F_LIC] ? L"\"" : L"");
	if (IsDlgButtonChecked(hwnd, ID_KEEP)) wcscat(cmd, L" --keep");
	SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
	HANDLE rd, wr; if (!CreatePipe(&rd, &wr, &sa, 0)) return;
	SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
	STARTUPINFOW si = { .cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = wr, .hStdError = wr, .hStdInput = GetStdHandle(STD_INPUT_HANDLE) };
	PROCESS_INFORMATION pi;
	wchar_t cwd[MAX_PATH]; full(L"kit", cwd);
	/* every process it starts (Python, the compiler) in a job: closing the window stops them all */
	if (!job) {
		job = CreateJobObjectW(NULL, NULL);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = { 0 }; li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
	}
	SetEnvironmentVariableW(L"PYTHONUTF8", L"1"); SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
	if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, cwd, &si, &pi)) {
		wchar_t e[512]; swprintf(e, 512, L"Could not start %ls (error %lu)\n", t, GetLastError()); append(e); failed=1; refresh_status();
		CloseHandle(rd); CloseHandle(wr); return;
	}
	AssignProcessToJobObject(job, pi.hProcess); ResumeThread(pi.hThread); CloseHandle(pi.hThread); CloseHandle(wr);
	proc = pi.hProcess; running = 1; finished_ok = 0;
	SetWindowTextW(h_log, L""); linelen = 0;
	stage=failed=0; refresh_status(); ShowWindow(h_open, SW_HIDE);
	enable_inputs(FALSE);
	HANDLE thread=CreateThread(NULL, 0, reader, rd, 0, NULL); if(thread)CloseHandle(thread);
}

static void open_dest(int play) {
	wchar_t v[MAX_PATH], p[MAX_PATH]; get_text(F_DEST, v, MAX_PATH);
	if (play) { swprintf(p, MAX_PATH, L"%ls\\TalesOfInnocenceR.exe", v); ShellExecuteW(hwnd, L"open", p, NULL, v, SW_SHOWNORMAL); }
	else ShellExecuteW(hwnd, L"open", v, NULL, NULL, SW_SHOWNORMAL);
}

static HWND mk(const wchar_t *cls, DWORD style, DWORD ex, int id) {
	return CreateWindowExW(ex, cls, L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)id, hinst, NULL);
}

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
	switch (msg) {
	case WM_CREATE:
		hwnd = h;
        surface=CreateSolidBrush(BG); consoleBg=CreateSolidBrush(PANEL);
        lang=mk(L"COMBOBOX",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_TABSTOP|WS_VSCROLL,0,ID_LANG);
        for(int i=0;i<NF;i++){
            h_label[i]=mk(L"STATIC",SS_LEFT|SS_NOPREFIX,0,0);
            h_edit[i]=mk(L"EDIT",ES_AUTOHSCROLL|WS_TABSTOP,0,ID_EDIT+i);
            SendMessageW(h_edit[i],EM_SETLIMITTEXT,MAX_PATH-1,0);
            h_browse[i]=mk(L"BUTTON",BS_OWNERDRAW|WS_TABSTOP,0,ID_BROWSE+i);
        }
        h_keep=mk(L"BUTTON",BS_AUTOCHECKBOX|WS_TABSTOP,0,ID_KEEP);
        copyBtn=mk(L"BUTTON",BS_OWNERDRAW|WS_TABSTOP,0,ID_COPY);
        h_log=mk(L"EDIT",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,0,ID_LOG);
        SendMessageW(h_log,EM_SETLIMITTEXT,0,0);
        h_status=mk(L"STATIC",SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX,0,0);
        h_open=mk(L"BUTTON",BS_OWNERDRAW|WS_TABSTOP,0,ID_OPEN); ShowWindow(h_open,SW_HIDE);
        h_start=mk(L"BUTTON",BS_OWNERDRAW|WS_TABSTOP,0,ID_START);
        set_fonts();load_fields();apply_texts();layout();
        return 0;
	case WM_DPICHANGED: {
		RECT *r = (RECT *)lp;
        dpi = fit_dpi(HIWORD(wp),MonitorFromRect(r,MONITOR_DEFAULTTONEAREST));
        RECT size={0,0,S(WIDE),S(HIGH)};
        AdjustWindowRectExForDpi(&size,(DWORD)GetWindowLongW(h,GWL_STYLE),FALSE,0,HIWORD(wp));
		SetWindowPos(h, NULL, r->left, r->top, size.right-size.left,size.bottom-size.top, SWP_NOZORDER | SWP_NOACTIVATE);
		set_fonts(); layout(); return 0;
	}
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);paint(dc);EndPaint(h,&ps);return 0;
    }
    case WM_MEASUREITEM: ((MEASUREITEMSTRUCT*)lp)->itemHeight=S(25);return TRUE;
    case WM_DRAWITEM:if(wp==ID_LANG){draw_language((DRAWITEMSTRUCT*)lp);return TRUE;}draw_button((DRAWITEMSTRUCT*)lp);return TRUE;
    case WM_TIMER:if(wp==42){KillTimer(h,42);SetWindowTextW(copyBtn,T->copy);}return 0;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORBTN:{
        HWND ctrl=(HWND)lp;HDC dc=(HDC)wp;
        if(ctrl==h_log){SetBkColor(dc,PANEL);SetTextColor(dc,RGB(216,231,244));return (LRESULT)consoleBg;}
        for(int i=0;i<NF;i++)if(ctrl==h_edit[i]){
            SetBkColor(dc,WHITE);SetTextColor(dc,INK);return (LRESULT)GetStockObject(WHITE_BRUSH);
        }
        if(ctrl==lang)break;
        SetBkColor(dc,BG);SetTextColor(dc,ctrl==h_status?(failed?RGB(175,40,63):ACCENT):INK);
        return (LRESULT)surface;
    }
    case WM_COMMAND:{
        int id=LOWORD(wp);
        if(id==ID_LANG && HIWORD(wp)==CBN_SELCHANGE){
            int n=(int)SendMessageW(lang,CB_GETCURSEL,0,0);
            if(n>=0 && n<LANGS){T=&languages[n];apply_texts();WritePrivateProfileStringW(L"setup",L"lang",T->code,ini);}
            return 0;
        }
        if(id==ID_COPY){copy_log();return 0;}
        if(id>=ID_EDIT && id<ID_EDIT+NF && (HIWORD(wp)==EN_SETFOCUS||HIWORD(wp)==EN_KILLFOCUS))InvalidateRect(h,NULL,FALSE);
        if(finished_ok && (id==ID_KEEP || (id>=ID_EDIT && id<ID_EDIT+NF && HIWORD(wp)==EN_CHANGE))){
            finished_ok=0;stage=0;ShowWindow(h_open,SW_HIDE);refresh_status();SetWindowTextW(h_start,T->start);
        }
		if (id >= ID_BROWSE && id < ID_BROWSE + NF) {
			int i = id - ID_BROWSE; wchar_t v[MAX_PATH]; get_text(i, v, MAX_PATH);
			if ((i == F_LIC || i == F_PUP) ? pick_file(i, v) : pick_folder(T->label[i], v)) {
				if (i == F_DEST) {   /* (a parent chosen: the game gets a folder of its own in it, unless it's that folder already) */
					wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\TalesOfInnocenceR.exe", v);
					size_t n = wcslen(v);
					if (n+18 >= MAX_PATH) { MessageBoxW(hwnd, T->longpath, SETUP_TITLE, MB_ICONWARNING); return 0; }
                    if (!exists(exe) && (n < 18 || _wcsicmp(v + n - 18, L"\\TalesOfInnocenceR"))) wcscat(v, v[n - 1] == L'\\' ? L"TalesOfInnocenceR" : L"\\TalesOfInnocenceR");
				}
				SetWindowTextW(h_edit[i], v);
			}
		} else if (id == ID_START) { if (finished_ok) open_dest(1); else if (!running) start(); }
		else if (id == ID_OPEN) open_dest(0);
		return 0;
	}
	case WM_APP_OUT: { wchar_t *w = (wchar_t *)lp; append(w); scan_lines(w); free(w); return 0; }
	case WM_APP_DONE:
		running = 0; CloseHandle(proc); proc = NULL;
		enable_inputs(TRUE);
        finished_ok=(wp==0);failed=!finished_ok;
        if(failed) MessageBeep(MB_ICONWARNING);
        ShowWindow(h_open,finished_ok?SW_SHOW:SW_HIDE);
        SetWindowTextW(h_start,finished_ok?T->play:T->start);
        refresh_status();
        return 0;
	case WM_CLOSE:
		if (running && MessageBoxW(h, T->quit_q, SETUP_TITLE, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
		if (job) CloseHandle(job);   /* (kills the job: Python and the compiler with it) */
		save_fields(); DestroyWindow(h); return 0;
	case WM_DESTROY: DeleteObject(surface); DeleteObject(consoleBg); PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(h, msg, wp, lp);
}

#include "launcher.h"

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmdline, int show) {
	(void)prev;
	int argc = 0;
	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (argv && argc > 1 && (!wcscmp(argv[1], L"--prepare") || !wcscmp(argv[1], L"--play"))) {
		int result = launcher_run(cmdline, argc, argv);
		LocalFree(argv);
		return result;
	}
	if (argv) LocalFree(argv);
	hinst = hi;
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES }; InitCommonControlsEx(&icc);
	GetModuleFileNameW(NULL, here, MAX_PATH); wchar_t *sl = wcsrchr(here, L'\\'); if (sl) *sl = 0;
	swprintf(ini, MAX_PATH, L"%ls\\TalesOfInnocenceR-Setup.ini", here);
	WNDCLASSW wc = { .lpfnWndProc = wndproc, .hInstance = hi, .hCursor = LoadCursor(NULL, IDC_ARROW), .hbrBackground = NULL,
	                 .lpszClassName = L"TalesSetup", .hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)) };
	RegisterClassW(&wc);
	dpi = fit_dpi(GetDpiForSystem(),MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY));
	RECT r = { 0, 0, S(WIDE), S(HIGH) }; DWORD st = WS_CLIPCHILDREN | WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRectExForDpi(&r, st, FALSE, 0, GetDpiForSystem());
	HWND w = CreateWindowExW(0, L"TalesSetup", SETUP_TITLE, st, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, hi, NULL);
	UINT wd = fit_dpi(GetDpiForWindow(w),MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST));
	if (wd != dpi) { dpi = wd; r = (RECT){ 0, 0, S(WIDE), S(HIGH) }; AdjustWindowRectExForDpi(&r, st, FALSE, 0, GetDpiForSystem()); SetWindowPos(w, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER); set_fonts(); layout(); }
	RECT wa,wr;
    if(SystemParametersInfoW(SPI_GETWORKAREA,0,&wa,0)&&GetWindowRect(w,&wr))
        SetWindowPos(w,NULL,wa.left+(wa.right-wa.left-wr.right+wr.left)/2,wa.top+(wa.bottom-wa.top-wr.bottom+wr.top)/2,0,0,SWP_NOSIZE|SWP_NOZORDER);
    ShowWindow(w, show); UpdateWindow(w);
	MSG m;
	while (GetMessageW(&m, NULL, 0, 0)) { if (!IsDialogMessageW(w, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
	CoUninitialize();
	return 0;
}
