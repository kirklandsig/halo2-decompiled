/* port/runtime/windows/settings_window_calls.h: Windows calls and controls for the settings window, its keys and its test.
   Texts are UTF-16. Comments give Microsoft's names for structures and renamed constants. See host_windows.h for why the port
   declares the calls itself. */
#ifndef PORT_WINDOWS_SETTINGS_WINDOW_CALLS_H
#define PORT_WINDOWS_SETTINGS_WINDOW_CALLS_H

#include <stdint.h>

#define CALL(answer) __declspec(dllimport) answer __stdcall
typedef unsigned short wide;
typedef intptr_t (__stdcall *window_procedure)(void *window, unsigned message, uintptr_t wparam, intptr_t lparam);

struct box /* RECT */ { long left, top, right, bottom; };
struct place /* POINT */ { long x, y; };
struct window_message /* MSG */
{
	void *window;
	unsigned message;
	uintptr_t wparam;
	intptr_t lparam;
	unsigned long time;
	struct place at;
};
struct window_class /* WNDCLASSEXW */
{
	unsigned size, style;
	window_procedure procedure;
	int class_extra, window_extra;
	void *instance, *icon, *cursor, *background;
	const wide *menu, *name;
	void *small_icon;
};
struct scroll /* SCROLLINFO */ { unsigned size, mask; int least, most; unsigned page; int at, track; };
struct font_description /* LOGFONTW */
{
	long height, width, escapement, orientation, weight;
	unsigned char marks[8]; /* Each field from lfItalic through lfPitchAndFamily occupies one byte. */
	wide face[32];
};
struct usual_fonts /* NONCLIENTMETRICSW */
{
	unsigned size;
	int border, scroll_width, scroll_height, caption_width, caption_height;
	struct font_description caption;
	int small_width, small_height;
	struct font_description small;
	int menu_width, menu_height;
	struct font_description menu, status, message; /* Omit the field added in Windows Vista. */
};
struct sizes_message /* MINMAXINFO */ { struct place reserved, largest, largest_at, least, most; };
struct file_question /* OPENFILENAMEW */
{
	unsigned long size;
	void *owner, *instance;
	const wide *filter;
	wide *custom_filter;
	unsigned long custom_size, filter_index;
	wide *file;
	unsigned long file_size;
	wide *title_file;
	unsigned long title_size;
	const wide *folder, *title;
	unsigned long flags;
	unsigned short name_at, ending_at;
	const wide *ending;
	intptr_t data;
	void *hook;
	const wide *template_name;
	void *reserved;
	unsigned long reserved_too, more_flags;
};
struct folder_question /* BROWSEINFOW */
{
	void *owner;
	const void *root;
	wide *shown;
	const wide *title;
	unsigned flags;
	int (__stdcall *callback)(void *window, unsigned message, intptr_t lparam, intptr_t data);
	intptr_t data;
	int image;
};
struct drawn_control /* DRAWITEMSTRUCT */
{
	unsigned type, id, item, action, state;
	void *window, *context;
	struct box box;
	uintptr_t data;
};
struct mouse_leaves /* TRACKMOUSEEVENT */ { unsigned long size, flags; void *window; unsigned long time; };
struct control_classes /* INITCOMMONCONTROLSEX */ { unsigned long size, which; };

enum
{
	UTF_8 = 65001, /* CP_UTF8 */
	KEY_DOWN = 0x100, KEY_UP = 0x101, /* WM_KEYDOWN and WM_KEYUP */
	WM_DESTROY = 0x2, WM_SIZE = 0x5, WM_ACTIVATE = 0x6, WM_SETREDRAW = 0xb, WM_GETTEXTLENGTH = 0xe,
	WM_CLOSE = 0x10, WM_GETMINMAXINFO = 0x24, WM_DRAWITEM = 0x2b, WM_SETFONT = 0x30,
	WM_COMMAND = 0x111, WM_TIMER = 0x113, WM_VSCROLL = 0x115, WM_CTLCOLORSTATIC = 0x138, WM_USER = 0x400,
	WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_LBUTTONUP = 0x202, WM_LBUTTONDBLCLK = 0x203, WM_RBUTTONDOWN = 0x204,
	WM_MBUTTONDOWN = 0x207,
	WM_MOUSEWHEEL = 0x20a, WM_XBUTTONDOWN = 0x20b, WM_MOUSELEAVE = 0x2a3, TME_LEAVE = 2,

	WS_CHILD = 0x40000000, WS_VISIBLE = 0x10000000, WS_CLIPCHILDREN = 0x2000000, WS_VSCROLL = 0x200000,
	WS_TABSTOP = 0x10000, WS_OVERLAPPEDWINDOW = 0xcf0000,
	WS_EX_CONTROLPARENT = 0x10000, WS_EX_CLIENTEDGE = 0x200,

	ES_AUTOHSCROLL = 0x80, EN_SETFOCUS = 0x100, EM_SETCUEBANNER = 0x1501,
	BS_DEFPUSHBUTTON = 1, BS_AUTOCHECKBOX = 3, BS_OWNERDRAW = 0xb, BS_NOTIFY = 0x4000, ODS_FOCUS = 0x10,
	BM_GETCHECK = 0xf0, BM_SETCHECK = 0xf1,
	BN_CLICKED = 0, BN_SETFOCUS = 6, BN_KILLFOCUS = 7,
	CBS_DROPDOWNLIST = 3, CB_GETCOUNT = 0x146, CB_GETCURSEL = 0x147, CB_ADDSTRING = 0x143, CB_SETCURSEL = 0x14e, CB_RESETCONTENT = 0x14b,
	CB_GETLBTEXT = 0x148, CB_GETLBTEXTLEN = 0x149, CB_GETDROPPEDSTATE = 0x157, CBN_SETFOCUS = 3,
	LBS_NOTIFY = 1, LBS_NOINTEGRALHEIGHT = 0x100, LB_ADDSTRING = 0x180, LB_SETCURSEL = 0x186, LB_GETCURSEL = 0x188, LBN_SELCHANGE = 1,
	SS_NOPREFIX = 0x80, SS_ENDELLIPSIS = 0x4000,

	SW_HIDE = 0, SW_SHOWNORMAL = 1, SW_SHOW = 5, SW_SHOW_NOT_ACTIVE = 8, /* SW_SHOWNA */
	SWP_NOSIZE = 1, SWP_NOMOVE = 2, SWP_NOZORDER = 4, SWP_NOACTIVATE = 0x10, SWP_NOCOPYBITS = 0x100,
	RDW_INVALIDATE = 1, RDW_ERASE = 4, RDW_ALLCHILDREN = 0x80,
	REDRAW_ALL = RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN,
	SIF_RANGE = 1, SIF_PAGE = 2, SIF_POS = 4, SIF_TRACKPOS = 0x10, SB_VERT = 1,
	SW_SCROLLCHILDREN = 1, SW_INVALIDATE = 2, SW_ERASE = 4,
	COLOR_WINDOW = 5, COLOR_WINDOWTEXT = 8, COLOR_HIGHLIGHT = 13, COLOR_BTNFACE = 15,
	HALFTONE = 4, SOURCE_COPY = 0xcc0020 /* SRCCOPY */, TRANSPARENT_GROUND = 1 /* TRANSPARENT */,
	DT_CENTER = 1, DT_VCENTER = 4, DT_SINGLELINE = 0x20, DT_WORDBREAK = 0x10, DT_CALCRECT = 0x400, DT_NOPREFIX = 0x800,
	DT_EDITCONTROL = 0x2000,
	MB_YESNOCANCEL = 3, MB_ICONERROR = 0x10, MB_ICONQUESTION = 0x20, IDOK = 1, IDCANCEL = 2, IDYES = 6, IDNO = 7,
	OFN_HIDEREADONLY = 4, OFN_NOCHANGEDIR = 8, OFN_PATHMUSTEXIST = 0x800, OFN_FILEMUSTEXIST = 0x1000,
	BIF_RETURNONLYFSDIRS = 1, BIF_NEWDIALOGSTYLE = 0x40, BFFM_INITIALIZED = 1, BFFM_SETSELECTIONW = WM_USER + 103,
	SPI_GETNONCLIENTMETRICS = 0x29, LOGPIXELSY = 90
};
#define CW_USEDEFAULT ((int)0x80000000)
#define IDC_ARROW ((const wide *)32512)
#define OWN_ICON ((const wide *)1) /* This resource number comes from start_image.h. */

/* user32.dll */
CALL(unsigned short) RegisterClassExW(const struct window_class *window_class);
CALL(void *) CreateWindowExW(unsigned long more_style, const wide *class_name, const wide *text, unsigned long style, int x, int y,
	int width, int height, void *parent, void *id, void *instance, void *data);
CALL(intptr_t) DefWindowProcW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam);
CALL(int) DestroyWindow(void *window);
CALL(int) ShowWindow(void *window, int how);
CALL(int) IsWindowVisible(void *window);
CALL(int) SetWindowPos(void *window, void *after, int x, int y, int width, int height, unsigned flags);
CALL(int) GetClientRect(void *window, struct box *box);
CALL(int) GetWindowRect(void *window, struct box *box);
CALL(int) MapWindowPoints(void *from, void *to, struct place *places, unsigned count);
CALL(int) InvalidateRect(void *window, const struct box *box, int erase);
CALL(int) RedrawWindow(void *window, const struct box *box, void *region, unsigned flags);
CALL(int) ScrollWindowEx(void *window, int x, int y, const struct box *part, const struct box *clip, void *region, struct box *changed,
	unsigned flags);
CALL(int) SetScrollInfo(void *window, int bar, const struct scroll *scroll, int paint);
CALL(int) GetScrollInfo(void *window, int bar, struct scroll *scroll);
CALL(intptr_t) SendMessageW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam);
CALL(int) SetWindowTextW(void *window, const wide *text);
CALL(int) GetWindowTextW(void *window, wide *text, int size);
CALL(void *) SetFocus(void *window);
CALL(void *) GetFocus(void);
CALL(void *) GetParent(void *window);
CALL(int) GetDlgCtrlID(void *window);
CALL(int) IsDialogMessageW(void *window, struct window_message *message);
CALL(int) GetMessageW(struct window_message *message, void *window, unsigned first, unsigned last);
CALL(int) TranslateMessage(const struct window_message *message);
CALL(intptr_t) DispatchMessageW(const struct window_message *message);
CALL(void) PostQuitMessage(int status);
CALL(uintptr_t) SetTimer(void *window, uintptr_t id, unsigned milliseconds, void *procedure);
CALL(int) KillTimer(void *window, uintptr_t id);
CALL(int) MessageBoxW(void *owner, const wide *text, const wide *title, unsigned kind);
CALL(void *) LoadCursorW(void *instance, const wide *name);
CALL(void *) LoadIconW(void *instance, const wide *name);
CALL(void *) GetSysColorBrush(int color);
CALL(unsigned long) GetSysColor(int color);
CALL(int) SystemParametersInfoW(unsigned what, unsigned size, void *data, unsigned flags);
CALL(void *) GetDC(void *window);
CALL(int) ReleaseDC(void *window, void *context);
CALL(int) DrawTextW(void *context, const wide *text, int length, struct box *box, unsigned flags);
CALL(int) FillRect(void *context, const struct box *box, void *brush);
CALL(short) GetKeyState(int key);
CALL(int) TrackMouseEvent(struct mouse_leaves *leaves);
/* gdi32.dll */
CALL(void *) CreateCompatibleDC(void *context);
CALL(void *) CreateCompatibleBitmap(void *context, int width, int height);
CALL(void *) CreateSolidBrush(unsigned long color);
CALL(void *) CreatePen(int style, int width, unsigned long color);
CALL(int) DeleteObject(void *object);
CALL(int) DeleteDC(void *context);
CALL(int) RoundRect(void *context, int left, int top, int right, int bottom, int round_wide, int round_high);
CALL(int) MoveToEx(void *context, int x, int y, struct place *before);
CALL(int) LineTo(void *context, int x, int y);
CALL(int) SetBkMode(void *context, int mode);
CALL(int) SetStretchBltMode(void *context, int mode);
CALL(int) SetBrushOrgEx(void *context, int x, int y, struct place *before);
CALL(int) StretchBlt(void *context, int x, int y, int width, int height, void *from, int from_x, int from_y, int from_width,
	int from_height, unsigned long how);
CALL(int) GetDeviceCaps(void *context, int what);
CALL(void *) CreateFontIndirectW(const struct font_description *font);
CALL(void *) SelectObject(void *context, void *object);
CALL(unsigned long) SetBkColor(void *context, unsigned long color);
CALL(unsigned long) SetTextColor(void *context, unsigned long color);
/* kernel32.dll */
CALL(void *) GetModuleHandleW(const wide *name);
CALL(int) MultiByteToWideChar(unsigned page, unsigned long flags, const char *text, int size, wide *words, int count);
CALL(int) WideCharToMultiByte(unsigned page, unsigned long flags, const wide *words, int count, char *text, int size,
	const char *unknown, int *any_unknown);
/* comctl32.dll, comdlg32.dll, shell32.dll, ole32.dll */
CALL(int) InitCommonControlsEx(const struct control_classes *classes);
CALL(int) GetOpenFileNameW(struct file_question *question);
CALL(unsigned long) CommDlgExtendedError(void);
CALL(void *) SHBrowseForFolderW(struct folder_question *question);
CALL(int) SHGetPathFromIDListW(const void *list, wide *path);
CALL(long) CoInitializeEx(void *reserved, unsigned long how);
CALL(void) CoTaskMemFree(void *memory);

#undef CALL
#endif
