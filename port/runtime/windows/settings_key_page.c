/* port/runtime/windows/settings_key_page.c: a page of keys (settings_key_page.h). */

#ifdef _WIN32

#include "../host_windows.h"
#include "settings_key_page.h"
#include "settings_keys.h"

enum { MOST_ROWS = 40, UNDO_STEPS = 50 };
enum { VK_CONTROL_KEY = 0x11, VK_DELETE_KEY = 0x2e, KEY_DOWN = 0x100 };

struct row
{
	const struct port_key_row *is;
	void *group, *label, *none, *add, *reset;
	void *pills[PORT_KEY_PILLS]; /* made when they are needed */
	int shown;                   /* so many of them */
};

static struct key_page
{
	void *window;
	struct row rows[MOST_ROWS];
	size_t count;
	char *before[UNDO_STEPS]; /* the lists that were, the last one behind */
	int steps;
} pages[PORT_KEY_LISTS];

static struct port_look look;

/* the pill that waits for a key: the one behind a row's last for a key more */
static struct { int on; enum port_key_list list; struct row *row; int pill; } waiting;
static void *hot;            /* the pill under the pointer, */
static int hot_cross;        /* and whether the pointer is on its cross */
static int pressed_cross;    /* the last press of the mouse was on a cross */

static int scaled(int size)
{
	return size * look.dots / 96;
}

/* ---- words ---- */

static void show_text(void *window, const char *text)
{
	wide words[256];
	if (!MultiByteToWideChar(UTF_8, 0, text, -1, words, 256))
		words[255] = 0;
	SetWindowTextW(window, words);
}

static void input_words(const struct port_window_input *input, wide words[PORT_KEY_ROOM])
{
	static const char *const buttons[] = {"", "Left mouse", "Middle mouse", "Right mouse", "Mouse 4", "Mouse 5"};
	char name[PORT_KEY_ROOM];
	const char *plain = input->kind == PORT_WINDOW_BUTTON && input->code < 6 ? buttons[input->code] :
		input->kind != PORT_WINDOW_WHEEL ? NULL : input->code == PORT_WINDOW_WHEEL_UP ? "Wheel up" : "Wheel down";
	port_window_input_name(input, name, sizeof(name));
	if (plain)
		MultiByteToWideChar(UTF_8, 0, plain, -1, words, PORT_KEY_ROOM);
	else
		port_key_words(name, words);
}

/* "WORDS" with a key's words in the place of its %s, and NAMES for the ones behind */
static void say(const struct port_window_input *input, const char *words, const char *first, const char *second)
{
	wide key[PORT_KEY_ROOM];
	char name[3 * PORT_KEY_ROOM], text[512];
	input_words(input, key);
	if (!WideCharToMultiByte(UTF_8, 0, key, -1, name, sizeof(name), NULL, NULL))
		*name = 0;
	snprintf(text, sizeof(text), words, name, first, second);
	port_key_page_said(text);
}

/* ---- the controls ---- */

static void *make(const wide *kind, const char *text, unsigned long style, void *page, int id, void *font)
{
	void *window = CreateWindowExW(0, kind, L"", WS_CHILD | style, 0, 0, 10, 10, page, (void *)(intptr_t)id, look.instance, NULL);
	if (!window)
		exit(1);
	show_text(window, text);
	SendMessageW(window, WM_SETFONT, (uintptr_t)font, 0);
	return window;
}

static int id_of(const struct key_page *page, const struct row *row, int place)
{
	return PORT_KEY_ID + (int)(page - pages) * PORT_KEY_ID_LIST + (int)(row - page->rows) * PORT_KEY_ID_ROW + place;
}

void port_key_page_make(enum port_key_list list, void *window, const struct port_look *with)
{
	const unsigned long drawn = WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY;
	struct key_page *page = &pages[list];
	const struct port_key_row *rows = port_key_rows(list, &page->count);
	size_t i;
	look = *with;
	page->window = window;
	if (page->count > MOST_ROWS)
		exit(1);
	for (i = 0; i < page->count; i++)
	{
		struct row *row = &page->rows[i];
		char name[80];
		row->is = &rows[i];
		if (rows[i].group)
			row->group = make(L"STATIC", rows[i].group, WS_VISIBLE | SS_NOPREFIX, window, -1, look.bold_font);
		row->label = make(L"STATIC", rows[i].label, WS_VISIBLE | SS_NOPREFIX | SS_ENDELLIPSIS, window, -1, look.plain_font);
		row->none = make(L"STATIC", "No key", SS_NOPREFIX, window, id_of(page, row, PORT_KEY_NONE), look.plain_font);
		/* (what a screen reader says of them. On the page is a + and "Reset") */
		snprintf(name, sizeof(name), "Add a key: %s", rows[i].label);
		row->add = make(L"BUTTON", name, WS_VISIBLE | drawn, window, id_of(page, row, PORT_KEY_ADD), look.plain_font);
		snprintf(name, sizeof(name), "Reset: %s", rows[i].label);
		row->reset = make(L"BUTTON", name, drawn, window, id_of(page, row, PORT_KEY_RESET), look.plain_font);
	}
}

static void row_show(enum port_key_list list, struct row *row)
{
	struct key_page *page = &pages[list];
	const struct port_window_input *input;
	const int waits = waiting.on && waiting.row == row;
	int i;
	for (i = 0; i < PORT_KEY_PILLS; i++)
	{
		wide words[PORT_KEY_ROOM];
		input = port_key_of_row(list, row->is->element, (size_t)i);
		if (!input && !(waits && waiting.pill == i))
			break;
		if (!row->pills[i])
		{
			row->pills[i] = make(L"BUTTON", "", WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY, page->window, id_of(page, row, i),
				look.plain_font);
			SetWindowPos(row->pills[i], i ? row->pills[i - 1] : row->none, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
		if (waits && waiting.pill == i)
			show_text(row->pills[i], "Press a key...");
		else
		{
			input_words(input, words);
			SetWindowTextW(row->pills[i], words);
		}
		ShowWindow(row->pills[i], SW_SHOW_NOT_ACTIVE);
		InvalidateRect(row->pills[i], NULL, 0);
	}
	row->shown = i;
	for (; i < PORT_KEY_PILLS && row->pills[i]; i++)
		ShowWindow(row->pills[i], SW_HIDE);
	ShowWindow(row->none, row->shown ? SW_HIDE : SW_SHOW_NOT_ACTIVE);
	ShowWindow(row->reset, port_key_row_changed(list, row->is->element) ? SW_SHOW_NOT_ACTIVE : SW_HIDE);
}

void port_key_pages_show(void)
{
	int list, seen;
	size_t i;
	for (list = 0; list < PORT_KEY_LISTS; list++)
	{
		if (!pages[list].window)
			continue;
		/* (the end of this shows a page, so a hidden one goes without) */
		seen = IsWindowVisible(pages[list].window);
		if (seen)
			SendMessageW(pages[list].window, WM_SETREDRAW, 0, 0);
		for (i = 0; i < pages[list].count; i++)
			row_show((enum port_key_list)list, &pages[list].rows[i]);
		if (seen)
			SendMessageW(pages[list].window, WM_SETREDRAW, 1, 0);
	}
	port_key_page_changed();
	for (list = 0; list < PORT_KEY_LISTS; list++)
		if (pages[list].window)
			RedrawWindow(pages[list].window, NULL, NULL, REDRAW_ALL);
}

static int text_width(void *window)
{
	struct box box = {0, 0, 0, 0};
	void *context = GetDC(window), *before = SelectObject(context, look.plain_font);
	wide words[PORT_KEY_ROOM];
	GetWindowTextW(window, words, PORT_KEY_ROOM);
	DrawTextW(context, words, -1, &box, DT_CALCRECT | DT_NOPREFIX | DT_SINGLELINE);
	SelectObject(context, before);
	ReleaseDC(window, context);
	return box.right;
}

static void put(void *window, int x, int y, int width, int height)
{
	SetWindowPos(window, NULL, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

/* the cross's part of a pill, at its right end */
static int cross_wide(void)
{
	return scaled(26);
}

int port_key_page_arrange(enum port_key_list list, int top, int left, int width)
{
	const int high = scaled(28), gap = scaled(6), label = scaled(170), reset = scaled(60);
	const int from = left + label, to = left + width - reset - gap;
	struct key_page *page = &pages[list];
	int y = top, x, i;
	size_t k;
	for (k = 0; k < page->count; k++)
	{
		struct row *row = &page->rows[k];
		if (row->group)
		{
			y += k ? scaled(14) : 0;
			put(row->group, left, y, width, scaled(20));
			y += scaled(26);
		}
		put(row->label, left, y + scaled(6), label - gap, scaled(18));
		put(row->reset, to + gap, y, reset, high);
		x = from;
		if (!row->shown)
		{
			put(row->none, x, y + scaled(6), scaled(56), scaled(18));
			x += scaled(56) + gap;
		}
		for (i = 0; i <= row->shown; i++)
		{
			void *pill = i < row->shown ? row->pills[i] : row->add;
			const int wide_as = i < row->shown ? scaled(13) + text_width(pill) + cross_wide() : high;
			if (x > from && x + wide_as > to)
			{
				x = from;
				y += high + gap;
			}
			put(pill, x, y, wide_as, high);
			x += wide_as + gap;
		}
		y += high + gap;
	}
	return y;
}

/* ---- the drawing ---- */

/* Windows's own colors where they are not the usual ones, as with high contrast: then a pill is plain, and only its edge says
   that it waits or has the keys */
struct colors { unsigned long page, inside, edge, words, cross; };

static struct colors colors_of(int waits, int focus, int is_hot, int on_cross)
{
	const unsigned long page = GetSysColor(COLOR_WINDOW), words = GetSysColor(COLOR_WINDOWTEXT);
	struct colors colors = {page, page, words, words, words};
	if (page != 0xffffff)
	{
		if (waits || focus || is_hot)
			colors.edge = GetSysColor(COLOR_HIGHLIGHT);
		if (on_cross)
			colors.cross = colors.edge;
		return colors;
	}
	/* (blue comes first in these numbers) */
	colors.inside = waits ? 0xfdf1e3 : is_hot ? 0xeaeaea : 0xf5f5f5;
	colors.edge = waits || focus ? 0xc06a18 : 0xb4b4b4;
	colors.words = waits ? 0x7a4008 : words;
	colors.cross = on_cross ? 0x1c1cc0 : 0x707070;
	return colors;
}

static void line_draw(void *context, int x, int y, int to_x, int to_y)
{
	MoveToEx(context, x, y, NULL);
	LineTo(context, to_x, to_y);
}

/* Windows draws edges in whole dots. So the shape is drawn four times as large, and Windows makes it smaller. */
static void shape_draw(void *context, int width, int height, const struct colors *colors, int thick, int cross, int plus)
{
	enum { TIMES = 4 };
	const int w = width * TIMES, h = height * TIMES, half = scaled(4) * TIMES;
	struct box all = {0, 0, w, h};
	void *large = CreateCompatibleDC(context), *bitmap = CreateCompatibleBitmap(context, w, h);
	void *old_bitmap = SelectObject(large, bitmap), *ground = CreateSolidBrush(colors->page);
	void *inside = CreateSolidBrush(colors->inside), *edge = CreatePen(0, thick * TIMES, colors->edge);
	void *sign = CreatePen(0, scaled(3) * TIMES / 2, cross ? colors->cross : colors->words);
	void *old_brush, *old_pen;
	const int inset = thick * TIMES / 2;
	FillRect(large, &all, ground);
	old_brush = SelectObject(large, inside);
	old_pen = SelectObject(large, edge);
	RoundRect(large, inset, inset, w - inset, h - inset, h, h);
	SelectObject(large, sign);
	if (cross)
	{
		const int x = w - (cross_wide() / 2 + scaled(2)) * TIMES, y = h / 2;
		line_draw(large, x - half, y - half, x + half, y + half);
		line_draw(large, x - half, y + half, x + half, y - half);
	}
	if (plus)
	{
		line_draw(large, w / 2 - half - TIMES, h / 2, w / 2 + half + TIMES, h / 2);
		line_draw(large, w / 2, h / 2 - half - TIMES, w / 2, h / 2 + half + TIMES);
	}
	SelectObject(large, old_brush);
	SelectObject(large, old_pen);
	SetStretchBltMode(context, HALFTONE);
	SetBrushOrgEx(context, 0, 0, NULL);
	StretchBlt(context, 0, 0, width, height, large, 0, 0, w, h, SOURCE_COPY);
	SelectObject(large, old_bitmap);
	DeleteObject(bitmap);
	DeleteObject(ground);
	DeleteObject(inside);
	DeleteObject(edge);
	DeleteObject(sign);
	DeleteDC(large);
}

/* the list, the row and the place of a control's number; 0 where it is no such */
static int place_of(unsigned id, enum port_key_list *list, struct row **row, int *place)
{
	const unsigned at = id - PORT_KEY_ID;
	if (id < PORT_KEY_ID || at >= PORT_KEY_LISTS * PORT_KEY_ID_LIST || at % PORT_KEY_ID_LIST / PORT_KEY_ID_ROW >= MOST_ROWS)
		return 0;
	*list = (enum port_key_list)(at / PORT_KEY_ID_LIST);
	*row = &pages[*list].rows[at % PORT_KEY_ID_LIST / PORT_KEY_ID_ROW];
	*place = (int)(at % PORT_KEY_ID_LIST % PORT_KEY_ID_ROW);
	return (*row)->is != NULL;
}

int port_key_page_draw(const struct drawn_control *item)
{
	enum port_key_list list;
	struct row *row;
	int place;
	if (!place_of(item->id, &list, &row, &place))
		return 0;
	{
		const int focus = (item->state & ODS_FOCUS) != 0, is_hot = hot == item->window, pill = place < PORT_KEY_PILLS;
		const int waits = waiting.on && waiting.row == row && waiting.pill == place;
		const struct colors colors = colors_of(waits, focus, is_hot, is_hot && hot_cross && pill);
		struct box box = item->box;
		void *before;
		wide words[PORT_KEY_ROOM] = L"Reset";
		shape_draw(item->context, box.right, box.bottom, &colors, scaled(focus || waits ? 2 : 1), pill, place == PORT_KEY_ADD);
		if (place == PORT_KEY_ADD)
			return 1;
		if (pill)
		{
			GetWindowTextW(item->window, words, PORT_KEY_ROOM);
			box.left += scaled(13);
		}
		before = SelectObject(item->context, look.plain_font);
		SetBkMode(item->context, TRANSPARENT_GROUND);
		SetTextColor(item->context, colors.words);
		DrawTextW(item->context, words, -1, &box, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | (pill ? 0 : DT_CENTER));
		SelectObject(item->context, before);
	}
	return 1;
}

/* ---- the changes ---- */

static char *copied(const char *text)
{
	char *copy = (char *)malloc(strlen(text) + 1);
	if (!copy)
		exit(1);
	strcpy(copy, text);
	return copy;
}

/* remembers the list before a change */
static void step(enum port_key_list list)
{
	struct key_page *page = &pages[list];
	if (page->steps == UNDO_STEPS)
	{
		free(page->before[0]);
		memmove(&page->before[0], &page->before[1], (UNDO_STEPS - 1) * sizeof(page->before[0]));
		page->steps--;
	}
	page->before[page->steps++] = copied(port_key_list(list));
}

/* a step that changed nothing is none */
static void stepped(enum port_key_list list)
{
	struct key_page *page = &pages[list];
	if (page->steps && strcmp(page->before[page->steps - 1], port_key_list(list)) == 0)
		free(page->before[--page->steps]);
}

int port_key_page_can_undo(enum port_key_list list)
{
	return pages[list].steps > 0;
}

void port_key_page_put(enum port_key_list list, const char *text)
{
	struct key_page *page = &pages[list];
	waiting.on = 0;
	while (page->steps)
		free(page->before[--page->steps]);
	port_key_list_put(list, text);
	port_key_pages_show();
}

void port_key_page_undo(enum port_key_list list)
{
	struct key_page *page = &pages[list];
	char *text;
	if (!page->steps)
		return;
	waiting.on = 0;
	text = page->before[--page->steps];
	port_key_list_put(list, text);
	free(text);
	port_key_page_said("The last change is undone.");
	port_key_pages_show();
}

void port_key_page_reset(enum port_key_list list)
{
	waiting.on = 0;
	step(list);
	port_key_list_put(list, "");
	stepped(list);
	port_key_page_said("All keys on this page are the usual ones again.");
	port_key_pages_show();
}

static void wait_end(void)
{
	if (!waiting.on)
		return;
	waiting.on = 0;
	port_key_page_said("");
	port_key_pages_show();
}

static void wait_for(enum port_key_list list, struct row *row, int pill)
{
	char words[256];
	if (pill >= PORT_KEY_PILLS)
		return;
	waiting.on = 0;
	waiting.list = list;
	waiting.row = row;
	waiting.pill = pill;
	waiting.on = 1;
	port_key_pages_show();
	SetFocus(row->pills[pill]);
	snprintf(words, sizeof(words), "%s: press a key or a mouse button. For the left button click the pill again. Esc cancels.",
		row->is->label);
	port_key_page_said(words);
}

/* the pill that waits gets INPUT */
static void wait_over(const struct port_window_input *input)
{
	const enum port_key_list list = waiting.list;
	struct row *row = waiting.row;
	const int element = row->is->element;
	const struct port_window_input given = *input, *before = port_key_of_row(list, element, (size_t)waiting.pill), *now;
	int from, i;
	if (port_key_is_full_screen(&given))
	{
		say(&given, "%s is the full screen key. Press another one, or change that on the Controls page.", "", "");
		return;
	}
	waiting.on = 0;
	step(list);
	port_key_give(list, element, before, &given, &from);
	stepped(list);
	port_key_pages_show();
	for (i = 0; (now = port_key_of_row(list, element, (size_t)i)) != NULL && i < row->shown; i++)
		if (now->kind == given.kind && now->code == given.code)
			SetFocus(row->pills[i]);
	if (from < 0)
		say(&given, "%s is set for: %s", row->is->label, "");
	else
		say(&given, port_key_of_row(list, from, 0) ? "%s is set for: %s\nand no longer for: %s" :
			"%s is set for: %s\nThere is no key now for: %s", row->is->label, port_key_label(list, from));
}

static void take(enum port_key_list list, struct row *row, int pill)
{
	const int element = row->is->element;
	const struct port_window_input *input = port_key_of_row(list, element, (size_t)pill);
	struct port_window_input taken;
	int still = 0;
	size_t count, i, k;
	const struct port_key_row *menu = port_key_rows(PORT_KEYS_MENU, &count);
	if (!input)
		return;
	taken = *input;
	step(list);
	port_key_take(list, element, &taken);
	stepped(list);
	/* (the keys go on to what is there now, before the pill goes) */
	SetFocus(row->add);
	port_key_pages_show();
	if (row->shown)
		SetFocus(row->pills[pill < row->shown ? pill : row->shown - 1]);
	for (i = 0; list == PORT_KEYS_PLAY && i < count; i++)
		for (k = 0; (input = port_key_of_row(PORT_KEYS_MENU, menu[i].element, k)) != NULL; k++)
			still |= input->kind == taken.kind && input->code == taken.code;
	say(&taken, still ? "%s is removed from: %s\nIt still works in menus." : row->shown ? "%s is removed from: %s" :
		"%s is removed. There is no key now for: %s", row->is->label, "");
}

/* ---- the messages ---- */

int port_key_page_command(unsigned id, unsigned what, void *control)
{
	enum port_key_list list;
	struct row *row;
	int place;
	if (!place_of(id, &list, &row, &place))
		return 0;
	if (what == BN_KILLFOCUS && waiting.on && waiting.row == row && waiting.pill == place)
		wait_end();
	if (what == BN_KILLFOCUS || what == BN_SETFOCUS)
		InvalidateRect(control, NULL, 0); /* (its edge) */
	if (what != BN_CLICKED)
		return what != BN_SETFOCUS; /* (the page brings that one into sight) */
	if (place == PORT_KEY_ADD)
		wait_for(list, row, row->shown);
	else if (place == PORT_KEY_RESET)
	{
		char words[256];
		step(list);
		port_key_row_reset(list, row->is->element);
		stepped(list);
		SetFocus(row->add);
		port_key_pages_show();
		snprintf(words, sizeof(words), "%s has its usual keys again.", row->is->label);
		port_key_page_said(words);
	}
	else if (pressed_cross)
		take(list, row, place);
	else
		wait_for(list, row, place);
	pressed_cross = 0;
	return 1;
}

/* whether a message of the mouse to a pill is on its cross */
static int on_cross(const struct window_message *message)
{
	struct box box;
	GetClientRect(message->window, &box);
	return (short)(message->lparam & 0xffff) >= box.right - cross_wide();
}

static void pointer_moved(const struct window_message *message, int ours)
{
	void *now = ours ? message->window : NULL;
	const int cross = ours && on_cross(message);
	if (now == hot && cross == hot_cross)
		return;
	if (hot && hot != now)
		InvalidateRect(hot, NULL, 0);
	if (now)
	{
		struct mouse_leaves leaves = {sizeof(leaves), TME_LEAVE, now, 0};
		InvalidateRect(now, NULL, 0);
		TrackMouseEvent(&leaves);
	}
	hot = now;
	hot_cross = cross;
}

/* the mouse's button or wheel of a message, for a pill that waits */
static int mouse_input(const struct window_message *message, struct port_window_input *input)
{
	const int high = (short)(message->wparam >> 16 & 0xffff);
	input->kind = PORT_WINDOW_BUTTON;
	input->reversed = 0;
	switch (message->message)
	{
	case WM_LBUTTONDOWN: input->code = 1; return 1;
	case WM_MBUTTONDOWN: input->code = 2; return 1;
	case WM_RBUTTONDOWN: input->code = 3; return 1;
	case WM_XBUTTONDOWN: input->code = high == 1 ? 4 : 5; return 1;
	case WM_MOUSEWHEEL:
		input->kind = PORT_WINDOW_WHEEL;
		input->code = high > 0 ? PORT_WINDOW_WHEEL_UP : PORT_WINDOW_WHEEL_DOWN;
		return 1;
	default: return 0;
	}
}

int port_key_page_message(const struct window_message *message)
{
	enum port_key_list list = PORT_KEYS_PLAY;
	struct row *row = NULL;
	int place = 0;
	const unsigned what = message->message;
	const int left = what == WM_LBUTTONDOWN || what == WM_LBUTTONDBLCLK;
	const int ours = (what == KEY_DOWN || left || what == WM_MOUSEMOVE) &&
		place_of((unsigned)GetDlgCtrlID(message->window), &list, &row, &place) && GetParent(message->window) == pages[list].window;
	struct port_window_input input;
	if (what == WM_MOUSEMOVE || what == WM_MOUSELEAVE)
	{
		if (what == WM_MOUSEMOVE || message->window == hot)
			pointer_moved(message, ours);
		return 0;
	}
	if (left || what == KEY_DOWN)
		pressed_cross = ours && left && place < PORT_KEY_PILLS && on_cross(message);
	if (waiting.on)
	{
		char name[PORT_KEY_ROOM];
		if (left)
		{
			/* a click elsewhere is for what is there, which ends the waiting */
			if (!ours || row != waiting.row || place != waiting.pill)
				return 0;
			if (pressed_cross)
				wait_end();
			else if (what == WM_LBUTTONDOWN && mouse_input(message, &input)) /* (and not the second half of a double click) */
				wait_over(&input);
			pressed_cross = 0;
			return 1;
		}
		if (mouse_input(message, &input))
		{
			wait_over(&input);
			return 1;
		}
		switch (port_key_of(message, name))
		{
		case PORT_KEY_OTHER: return 0;
		case PORT_KEY_IGNORED: return 1;
		case PORT_KEY_ALT: wait_end(); return 0;
		case PORT_KEY_ESCAPE: wait_end(); return 1;
		case PORT_KEY_TAKEN:
			if (port_window_input_named(name, strlen(name), &input))
				wait_over(&input);
			return 1;
		}
	}
	if (!ours || what != KEY_DOWN)
		return 0;
	if (message->wparam == VK_DELETE_KEY && place < PORT_KEY_PILLS)
		take(list, row, place);
	else if (message->wparam == 'Z' && GetKeyState(VK_CONTROL_KEY) < 0)
		port_key_page_undo(list);
	else
		return 0;
	return 1;
}

#endif
