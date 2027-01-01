/* port/runtime/windows/settings_window.c: halo2-settings.exe, a window for the player's settings.txt, beside the game.

   The file stays what counts. settings_pages.c makes the pages from the game's own table, settings_change.c reads the
   file, checks values as the game does and changes single lines. What is here is the window alone.

   Start at main. main_procedure handles messages for the window and page_procedure for each page.
   file_show reads the settings into the fields and save writes the changes.

   - A field is one setting with its control. FILE_VALUE holds the last value read from the file in the form used by
     field_value. Saving takes only fields whose controls differ from that value.
   - Each time the window comes to the front it reads the file again: what the player has changed in an editor shows, and a
     changed field keeps what was put into it here.
   - A page is a window of its own that scrolls, and only the chosen one shows.
   - The names of the graphics cards come later than the window, from a second copy of the program (settings_cards.c).
     Where none come, the card's list becomes a field for a part of the name.
   - A key's control is a button. A click on it waits for the key that the player wants (key_wait, key_taken).
   - settings_key_page.c creates and draws the rows on Keys and Keys in menus. This window owns the line above
     the rows and the Undo and Reset all buttons. The pages update them through port_key_page_said and
     port_key_page_changed.

   settings_window.py builds it, and settings_window_test.py tries it under Wine. */

#ifdef _WIN32

#include "../host_windows.h"
#include "../runtime.h"
#include "settings_cards.h"
#include "settings_change.h"
#include "settings_folder.h"
#include "settings_key_page.h"
#include "settings_keys.h"
#include "settings_pages.h"
#include "settings_window_calls.h"

/* settings_window_test.c shares several of these numbers. Add the index in fields to ID_FIELD, ID_BROWSE
   and ID_IMAGE for the control and its two possible buttons. */
enum { ID_PAGES = 100, ID_HELP = 101, ID_KEYS_UNDO = 102, ID_KEYS_RESET = 103, ID_KEYS_LINE = 104, ID_VERSION = 105, ID_UPDATE = 106,
	ID_PLAY = 107, ID_SAVE = IDOK, ID_CLOSE = IDCANCEL, ID_FIELD = 1000, ID_BROWSE = 2000, ID_IMAGE = 3000 };
enum { PATH_IS_STRING = 1, SHOW_WHEN_FOCUSED = 1, REDRAW_BAR = 1, ERASE_BACKGROUND = 1, BST_CHECKED = 1 };
enum { ICC_STANDARD_CLASSES = 0x4000, COINIT_APARTMENTTHREADED = 2 };
enum { VALUE_ROOM = 8192, CARDS_TIMER = 1, CARDS_TIMER_MS = 50 };
#define TITLE L"Halo 2 (native port): settings"

struct field
{
	const struct port_page_setting *setting;
	void *label, *control, *browse, *image, *help; /* browse is "Browse...", "Folder..." or "No key". */
	size_t page;
	int list; /* This control is a drop-down list. */
	char *file_value;
	char *last; /* An unlisted value from the file goes last in the list. */
	char *key; /* The button uses the Windows label when available. */
};

struct page
{
	void *window;
	size_t first, count; /* These identify the page's range in fields. */
	int height, at;      /* These give the total height and the scroll position. */
};

static const struct port_page *table;
static struct page *pages;
static struct field *fields;
static size_t page_count, field_count, shown_page;
static void *main_window, *page_list, *file_line, *play_button, *save_button, *close_button;
static void *version_line, *update_button; /* These stand below the list of pages. Each is NULL if there is none. */
static void *keys_line, *keys_undo, *keys_reset; /* Only key pages show these controls. */
static void *focus; /* Restore focus when the window returns if this control is still visible. */
static struct field *waiting; /* This field is waiting for a key, or NULL if none is. */
static void *instance, *plain_font, *bold_font;
static int dots = 96; /* Use 96 dots per inch until fonts_make reads the display resolution. */

int scaled(int size)
{
	return size * dots / 96;
}

/* ---- texts ---- */

/* Allocate SIZE zeroed bytes or end the program if allocation fails.
   The caller owns the blocks returned by room, widened, narrowed and copied. */
static void *room(size_t size)
{
	void *block = calloc(1, size);
	if (!block)
		exit(1);
	return block;
}

/* widened converts UTF-8 from the table or file to UTF-16 for Windows. narrowed converts it back. */
static wide *widened(const char *text)
{
	const int count = MultiByteToWideChar(UTF_8, 0, text, -1, NULL, 0);
	wide *words = (wide *)room(((size_t)count + 1) * sizeof(*words));
	MultiByteToWideChar(UTF_8, 0, text, -1, words, count);
	return words;
}

static char *narrowed(const wide *words)
{
	const int count = WideCharToMultiByte(UTF_8, 0, words, -1, NULL, 0, NULL, NULL);
	char *text = (char *)room((size_t)count + 1);
	WideCharToMultiByte(UTF_8, 0, words, -1, text, count, NULL, NULL);
	return text;
}

char *copied(const char *text)
{
	char *copy = (char *)room(strlen(text) + 1);
	strcpy(copy, text);
	return copy;
}

void show_text(void *window, const char *text)
{
	wide *words = widened(text);
	SetWindowTextW(window, words);
	free(words);
}

static int say(const char *text, unsigned kind)
{
	wide *words = widened(text);
	const int answer = MessageBoxW(main_window, words, TITLE, kind);
	free(words);
	return answer;
}

/* Add one entry to a drop-down list. */
static void choice_add(void *control, const char *words)
{
	wide *line = widened(words);
	SendMessageW(control, CB_ADDSTRING, 0, (intptr_t)line);
	free(line);
}

/* ---- the lists of keys ---- */

static enum port_key_list list_of_keys(const struct field *field)
{
	return strcmp(field->setting->name, "HALO2_PORT_WINDOW_MAP") == 0 ? PORT_KEYS_PLAY : PORT_KEYS_MENU;
}

/* Return the visible key list or -1 on other pages. */
static int list_shown(void)
{
	const struct field *field = pages && pages[shown_page].count ? &fields[pages[shown_page].first] : NULL;
	return field && field->setting->control == PORT_CONTROL_KEYS ? (int)list_of_keys(field) : -1;
}

/* Show WORDS above the visible key page. The page asks for its usual hint or warning with an empty string. */
void port_key_page_said(const char *words)
{
	const int list = list_shown();
	const char *line;
	if (list < 0)
		return;
	if (*words)
		line = words;
	else if (port_key_list_has_unusable((enum port_key_list)list))
		line = "The game cannot use a part of this list in settings.txt. A change here takes that part out.";
	else if (list == PORT_KEYS_PLAY)
		line = "Click a key to change it. The names are for the game's usual button layout.";
	else if (*port_key_list(PORT_KEYS_MENU))
		line = "Click a key to change it. These keys are for menus alone.";
	else
		line = "Click a key to change it. Until you do, what you change on the Keys page counts here too.";
	show_text(keys_line, line);
}

static void page_arrange(struct page *page);

/* Move both the current focus and the focus saved for WM_ACTIVATE off a control before hiding it. */
void port_settings_hide(void *control, void *instead)
{
	if (focus == control)
		focus = instead;
	if (GetFocus() == control)
		SetFocus(instead);
	ShowWindow(control, SW_HIDE);
}

/* Arrange the visible key page and show Undo only when the page has a change to undo.
   The key pages call this after updating their rows. */
void port_key_page_changed(void)
{
	const int list = list_shown();
	if (list < 0)
		return;
	if (port_key_page_can_undo((enum port_key_list)list))
		ShowWindow(keys_undo, SW_SHOW);
	else
		port_settings_hide(keys_undo, keys_reset);
	page_arrange(&pages[shown_page]);
}

/* ---- the fields' values ---- */

/* Show the key on the button. Copy NAME first because key_wait_end passes field->key itself. */
static void key_show(struct field *field, const char *name)
{
	wide words[PORT_KEY_ROOM];
	char *key = copied(name);
	free(field->key);
	field->key = key;
	port_key_words(key, words);
	SetWindowTextW(field->control, words);
	/* Reserve the full screen key on both pages. Read the key file's name from the environment each time. */
	port_key_lists_set_full_screen_and_file(key, getenv("HALO2_PORT_WINDOW_MAP_FILE"));
	port_key_pages_show();
	port_key_page_said("");
}

/* Return a newly allocated card name for the file. INDEX <= 0 or an entry without text
   gives "" (automatic selection). The caller frees the result. */
static char *card_line(const struct field *field, intptr_t index)
{
	const intptr_t length = index > 0 ? SendMessageW(field->control, CB_GETLBTEXTLEN, (uintptr_t)index, 0) : 0;
	wide *words;
	char *name;
	if (length <= 0)
		return copied("");
	words = (wide *)room(((size_t)length + 1) * sizeof(*words));
	SendMessageW(field->control, CB_GETLBTEXT, (uintptr_t)index, (intptr_t)words);
	name = narrowed(words);
	free(words);
	return name;
}

/* Returns the index of NAME, appending it if missing. The first entry, "Automatic", stands for "". */
static int card_add(const struct field *field, const char *name)
{
	const int count = (int)SendMessageW(field->control, CB_GETCOUNT, 0, 0);
	int i;
	for (i = 0; i < count; i++)
	{
		char *line = card_line(field, i);
		const int same = strcmp(line, name) == 0;
		free(line);
		if (same)
			return i;
	}
	choice_add(field->control, name);
	return count;
}

/* Rebuild the card list and select VALUE. Keep "Automatic", the known cards the game accepts,
   the file's value and VALUE, even if either names an absent card or gives only part of a name. */
static void cards_show(const struct field *field, const char *value)
{
	size_t i;
	SendMessageW(field->control, CB_RESETCONTENT, 0, 0);
	choice_add(field->control, "Automatic");
	for (i = 0; *port_cards_name(i); i++)
		if (port_settings_takes(field->setting->name, port_cards_name(i)))
			card_add(field, port_cards_name(i));
	if (field->file_value)
		card_add(field, field->file_value);
	SendMessageW(field->control, CB_SETCURSEL, (uintptr_t)card_add(field, value), 0);
}

/* Show VALUE in the control. Append a missing choice so an unfamiliar value survives a save. */
static void field_show(struct field *field, const char *value)
{
	const struct port_page_setting *setting = field->setting;
	if (setting->control == PORT_CONTROL_CHECK)
		SendMessageW(field->control, BM_SETCHECK, strcmp(*value ? value : setting->usual, "1") == 0, 0);
	else if (setting->control == PORT_CONTROL_CHOICE)
	{
		char word[64];
		const char *words, *want = *value ? value : setting->usual;
		size_t i;
		int chosen = -1;
		SendMessageW(field->control, CB_RESETCONTENT, 0, 0);
		for (i = 0; (words = port_page_choice(setting, i, word, sizeof(word))) != NULL; i++)
		{
			choice_add(field->control, words);
			if (strcmp(word, want) == 0)
				chosen = (int)i;
		}
		if (chosen < 0)
		{
			choice_add(field->control, value);
			free(field->last);
			field->last = copied(value);
			chosen = (int)i;
		}
		SendMessageW(field->control, CB_SETCURSEL, (uintptr_t)chosen, 0);
	}
	else if (setting->control == PORT_CONTROL_KEYS)
		port_key_page_put(list_of_keys(field), value);
	else if (setting->control == PORT_CONTROL_KEY)
		key_show(field, *value ? value : setting->usual);
	else if (field->list)
		cards_show(field, value);
	else
		show_text(field->control, value);
}

/* Return the value to write. Checks, choices and the full screen key use "" for the default.
   Text fields keep their contents. The caller frees the result. */
static char *field_value(const struct field *field)
{
	const struct port_page_setting *setting = field->setting;
	intptr_t length;
	wide *words;
	char word[64], *value;
	if (setting->control == PORT_CONTROL_CHECK)
	{
		const char *checked = SendMessageW(field->control, BM_GETCHECK, 0, 0) == BST_CHECKED ? "1" : "0";
		return copied(strcmp(checked, setting->usual) == 0 ? "" : checked);
	}
	if (setting->control == PORT_CONTROL_CHOICE)
	{
		const intptr_t chosen = SendMessageW(field->control, CB_GETCURSEL, 0, 0);
		if (chosen < 0)
			return copied(field->file_value);
		if (!port_page_choice(setting, (size_t)chosen, word, sizeof(word)))
			return copied(field->last);
		return copied(strcmp(word, setting->usual) == 0 ? "" : word);
	}
	if (setting->control == PORT_CONTROL_KEYS)
		return copied(port_key_list(list_of_keys(field)));
	if (setting->control == PORT_CONTROL_KEY)
		return copied(strcmp(field->key, setting->usual) == 0 ? "" : field->key);
	if (field->list)
		return card_line(field, SendMessageW(field->control, CB_GETCURSEL, 0, 0));
	length = SendMessageW(field->control, WM_GETTEXTLENGTH, 0, 0);
	words = (wide *)room(((size_t)length + 1) * sizeof(*words));
	GetWindowTextW(field->control, words, (int)length + 1);
	value = narrowed(words);
	free(words);
	return value;
}

static int field_changed(const struct field *field)
{
	char *value = field_value(field);
	const int changed = strcmp(value, field->file_value) != 0;
	free(value);
	return changed;
}

static int any_changed(void)
{
	size_t i;
	for (i = 0; i < field_count; i++)
		if (field_changed(&fields[i]))
			return 1;
	return 0;
}

/* ---- the file ---- */

/* Show WORDS or the settings file path at the bottom of the window. */
static void file_say(const char *words)
{
	char line[2048];
	snprintf(line, sizeof(line), "%s%s", *words ? "" : "Settings file: ", *words ? words : port_settings_file());
	show_text(file_line, line);
}

/* Reads the file, keeping unsaved edits in their controls. The bottom line shows SAID (the file path if empty)
   unless a read error or the first unusable value takes its place. Returns 0 on success or the read error number. */
static int file_show(const char *said)
{
	char words[512];
	size_t i, unusable = 0;
	int e;
	struct port_settings_file *file = port_settings_open(port_settings_file(), &e);
	if (!file)
	{
		snprintf(words, sizeof(words), "The settings file cannot be read: %s", strerror(e));
		file_say(words);
		return e;
	}
	snprintf(words, sizeof(words), "%s", said);
	for (i = 0; i < field_count; i++)
	{
		struct field *field = &fields[i];
		const struct port_page_setting *setting = field->setting;
		const char *value;
		const int changed = field->file_value && field_changed(field);
		const int found = port_settings_find(file, setting->name, &value);
		if (found == PORT_FOUND_UNUSABLE && !unusable++)
			snprintf(words, sizeof(words), "The game cannot use \"%s\" for \"%s\"", value, setting->label);
		/* Default checks, choices and the full screen key count as unset. A check cannot show a bad value. */
		if ((setting->control == PORT_CONTROL_CHECK && found == PORT_FOUND_UNUSABLE) ||
			((setting->control == PORT_CONTROL_CHECK || setting->control == PORT_CONTROL_CHOICE ||
				setting->control == PORT_CONTROL_KEY) && strcmp(value, setting->usual) == 0))
			value = "";
		if (field->file_value && strcmp(field->file_value, value) == 0)
			continue;
		free(field->file_value);
		field->file_value = copied(value);
		if (!changed)
			field_show(field, value);
	}
	port_settings_close(file);
	file_say(words);
	return 0;
}

static void page_choose(size_t chosen);

/* Returns 0 if the game accepts VALUE. Otherwise shows the page, focuses the field, explains the error
   to the player and returns 1. */
static int field_refused(const struct field *field, const char *value)
{
	char words[1024], *refusal;
	if (port_settings_takes(field->setting->name, value))
		return 0;
	page_choose(field->page);
	SetFocus(field->control);
	refusal = port_settings_refusal(field->setting->name, value);
	snprintf(words, sizeof(words), "%s\n\n\"%.200s\" does not work here%s%s.", field->setting->label, value,
		refusal ? ": " : "", refusal ? refusal : "");
	free(refusal);
	say(words, MB_ICONERROR);
	return 1;
}

/* Writes the changed fields together. One invalid edit prevents the whole write.
   Returns 1 on success or if nothing changed, and 0 after reporting a bad value or file error. */
static int save(void)
{
	struct port_setting_change *changes = (struct port_setting_change *)room((field_count + 1) * sizeof(*changes));
	size_t i, count = 0;
	int e = 0, refused = 0;
	for (i = 0; i < field_count && !refused; i++)
	{
		char *value = field_value(&fields[i]);
		if (strcmp(value, fields[i].file_value) == 0)
		{
			free(value);
			continue;
		}
		changes[count].name = fields[i].setting->name;
		changes[count++].value = value;
		refused = field_refused(&fields[i], value);
	}
	if (!refused && count)
	{
		e = port_settings_change(port_settings_file(), changes, count);
		if (e == ENOENT)
		{
			/* Use the game's writer to recreate a deleted file. */
			port_settings_start();
			e = port_settings_change(port_settings_file(), changes, count);
		}
	}
	if (e)
	{
		char words[2048];
		snprintf(words, sizeof(words), "%s\n\nYour settings could not be saved: %s.", port_settings_file(),
			strerror(e));
		say(words, MB_ICONERROR);
	}
	for (i = 0; i < count; i++)
		free((char *)changes[i].value);
	free(changes);
	if (refused || e)
		return 0;
	/* Mark the controls as saved so file_show can load any changes made in another editor. */
	for (i = 0; i < field_count; i++)
	{
		free(fields[i].file_value);
		fields[i].file_value = field_value(&fields[i]);
	}
	file_show(count ? "Saved. The game uses this the next time it starts." : "Nothing to save.");
	return 1;
}

/* ---- a file or a folder chosen ---- */

/* Windows calls this as the folder dialog opens. Select the folder in DATA, the field's current text. */
static int __stdcall folder_begins(void *window, unsigned message, intptr_t lparam, intptr_t data)
{
	(void)lparam;
	if (message == BFFM_INITIALIZED && *(const wide *)data)
		SendMessageW(window, BFFM_SETSELECTIONW, PATH_IS_STRING, data);
	return 0;
}

static void folder_choose(struct field *field)
{
	wide path[VALUE_ROOM];
	struct folder_question question;
	void *chosen;
	memset(&question, 0, sizeof(question));
	GetWindowTextW(field->control, path, VALUE_ROOM);
	question.owner = main_window;
	question.title = L"Choose a folder";
	question.flags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	question.callback = folder_begins;
	question.data = (intptr_t)path;
	chosen = SHBrowseForFolderW(&question);
	if (!chosen)
		return;
	if (SHGetPathFromIDListW(chosen, path))
		SetWindowTextW(field->control, path);
	CoTaskMemFree(chosen);
}

static void file_choose(struct field *field, int image)
{
	wide path[VALUE_ROOM];
	struct file_question question;
	memset(&question, 0, sizeof(question));
	GetWindowTextW(field->control, path, VALUE_ROOM);
	question.size = sizeof(question);
	question.owner = main_window;
	question.filter = image ? L"Disc images (*.iso, *.xiso)\0*.iso;*.xiso\0All files\0*.*\0" : L"All files\0*.*\0";
	question.file = path;
	question.file_size = VALUE_ROOM;
	question.flags = OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
	if (!GetOpenFileNameW(&question))
	{
		/* No error means the player canceled. Retry on error only if there is a name to clear. */
		if (!*path)
			return;
		*path = 0;
		if (CommDlgExtendedError() == 0 || !GetOpenFileNameW(&question))
			return;
	}
	SetWindowTextW(field->control, path);
}

/* ---- a key pressed ---- */

static void key_wait_end(void)
{
	struct field *field = waiting;
	waiting = NULL;
	if (field)
		key_show(field, field->key);
}

static void key_wait(struct field *field)
{
	const int again = waiting == field; /* A second click cancels the wait. */
	key_wait_end();
	if (again)
		return;
	SetFocus(field->control);
	show_text(field->control, "Press a key (Esc to cancel)");
	waiting = field;
}

/* Return 1 if the field waiting for a key consumes the message, or 0 to let the window handle it. */
static int key_taken(const struct window_message *message)
{
	char name[PORT_KEY_ROOM];
	enum port_key what;
	if (!waiting)
		return 0;
	what = port_key_of(message, name);
	if (what == PORT_KEY_TAKEN)
		key_show(waiting, name);
	if (what != PORT_KEY_OTHER && what != PORT_KEY_IGNORED)
		key_wait_end();
	return what != PORT_KEY_OTHER && what != PORT_KEY_ALT;
}

/* ---- the pages ---- */

static int text_height(void *font, const wide *words, int width)
{
	struct box box = {0, 0, width, 0};
	void *context = GetDC(main_window), *before = SelectObject(context, font);
	DrawTextW(context, words, -1, &box, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
	SelectObject(context, before);
	ReleaseDC(main_window, context);
	return box.bottom;
}

static void put(void *window, int x, int y, int width, int height)
{
	SetWindowPos(window, NULL, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void page_scroll(struct page *page, int to)
{
	struct box box;
	struct scroll scroll = {sizeof(scroll), SIF_RANGE | SIF_PAGE | SIF_POS, 0, 0, 0, 0, 0};
	int most;
	GetClientRect(page->window, &box);
	most = page->height - box.bottom;
	to = to > most ? most : to;
	to = to < 0 ? 0 : to;
	if (to != page->at)
		ScrollWindowEx(page->window, 0, page->at - to, NULL, NULL, NULL, NULL, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
	page->at = to;
	scroll.most = page->height - 1;
	scroll.page = (unsigned)box.bottom;
	scroll.at = to;
	SetScrollInfo(page->window, SB_VERT, &scroll, REDRAW_BAR);
}

/* Position the controls from the top of the page. */
static void page_arrange(struct page *page)
{
	const int edge = scaled(20), row = scaled(24), gap = scaled(8), label = scaled(190), button = scaled(84);
	struct box box;
	int y = scaled(18) - page->at, width;
	size_t i;
	GetClientRect(page->window, &box);
	width = box.right - 2 * edge;
	if (width < scaled(250))
		return;
	for (i = page->first; i < page->first + page->count; i++)
	{
		const struct field *field = &fields[i];
		if (field->setting->control == PORT_CONTROL_KEYS)
		{
			y = port_key_page_arrange(list_of_keys(field), y, edge, width) + scaled(12);
			continue;
		}
		const int check = field->setting->control == PORT_CONTROL_CHECK;
		const int left = edge + (check ? scaled(18) : label), right_width = width - left + edge;
		int control_width = right_width;
		if (check)
			put(field->control, edge, y, width, row);
		else
		{
			put(field->label, edge, y + scaled(4), label - gap, row);
			if (field->image)
			{
				control_width -= button + gap;
				put(field->image, left + control_width + gap, y, button, row);
			}
			if (field->browse)
			{
				control_width -= button + gap;
				put(field->browse, left + control_width + gap, y, button, row);
			}
			/* Include the height of the open list. */
			put(field->control, left, y, control_width, field->list ? scaled(240) : row);
		}
		y += row;
		if (field->help)
		{
			wide words[VALUE_ROOM];
			int height;
			GetWindowTextW(field->help, words, VALUE_ROOM);
			height = text_height(plain_font, words, right_width);
			put(field->help, left, y + scaled(3), right_width, height);
			y += height + scaled(3);
		}
		y += scaled(18);
	}
	page->height = y + page->at;
	page_scroll(page, page->at);
	InvalidateRect(page->window, NULL, ERASE_BACKGROUND);
}

static void page_choose(size_t chosen)
{
	if (chosen >= page_count)
		return;
	SendMessageW(page_list, LB_SETCURSEL, chosen, 0);
	if (chosen == shown_page)
		return;
	ShowWindow(pages[shown_page].window, SW_HIDE);
	shown_page = chosen;
	if (list_shown() >= 0)
	{
		ShowWindow(keys_line, SW_SHOW);
		ShowWindow(keys_reset, SW_SHOW);
		port_key_page_said("");
		port_key_page_changed();
	}
	else
	{
		ShowWindow(keys_line, SW_HIDE);
		port_settings_hide(keys_reset, page_list);
		port_settings_hide(keys_undo, page_list);
		page_arrange(&pages[chosen]);
	}
	ShowWindow(pages[chosen].window, SW_SHOW);
}

/* Scroll the page until CHILD is fully visible. */
static void page_bring(struct page *page, void *child)
{
	struct box box, inside;
	const int room_around = scaled(12);
	GetClientRect(page->window, &inside);
	GetWindowRect(child, &box);
	MapWindowPoints(NULL, page->window, (struct place *)&box, 2);
	if (box.top < room_around)
		page_scroll(page, page->at + box.top - room_around);
	else if (box.bottom > inside.bottom - room_around)
		page_scroll(page, page->at + box.bottom - inside.bottom + room_around);
}

static struct page *page_of(void *window)
{
	size_t i;
	for (i = 0; i < page_count; i++)
		if (pages[i].window == window)
			return &pages[i];
	return NULL;
}

static void page_bar_moved(struct page *page, int how)
{
	enum { LINE_UP, LINE_DOWN, PAGE_UP, PAGE_DOWN, THUMB, TRACK, TOP, BOTTOM };
	struct scroll scroll = {sizeof(scroll), SIF_TRACKPOS, 0, 0, 0, 0, 0};
	struct box box;
	int to = page->at;
	GetClientRect(page->window, &box);
	GetScrollInfo(page->window, SB_VERT, &scroll);
	switch (how)
	{
	case LINE_UP: to -= scaled(32); break;
	case LINE_DOWN: to += scaled(32); break;
	case PAGE_UP: to -= box.bottom - scaled(32); break;
	case PAGE_DOWN: to += box.bottom - scaled(32); break;
	case THUMB: case TRACK: to = scroll.track; break;
	case TOP: to = 0; break;
	case BOTTOM: to = page->height; break;
	default: return;
	}
	page_scroll(page, to);
}

static intptr_t __stdcall page_procedure(void *window, unsigned message, uintptr_t wparam, intptr_t lparam)
{
	struct page *page = page_of(window);
	switch (message)
	{
	case WM_VSCROLL:
		if (page)
			page_bar_moved(page, (int)(wparam & 0xffff));
		return 0;
	case WM_CTLCOLORSTATIC: /* Draw labels, checks and help on the page background. */
		SetBkColor((void *)wparam, GetSysColor(COLOR_WINDOW));
		/* Help is dark gray on white. On other backgrounds it uses the normal text color. */
		SetTextColor((void *)wparam, GetDlgCtrlID((void *)lparam) == ID_HELP && GetSysColor(COLOR_WINDOW) == 0xffffff ? 0x595959 :
			GetSysColor(COLOR_WINDOWTEXT));
		return (intptr_t)GetSysColorBrush(COLOR_WINDOW);
	case WM_DRAWITEM:
		return port_key_page_draw((const struct drawn_control *)lparam);
	case WM_COMMAND:
	{
		const unsigned id = (unsigned)(wparam & 0xffff), what = (unsigned)(wparam >> 16 & 0xffff);
		if (!page || !lparam || port_key_page_command(id, what, (void *)lparam))
			return 0;
		if (waiting && lparam == (intptr_t)waiting->control && what == BN_KILLFOCUS)
			key_wait_end();
		else if (id >= ID_FIELD && id < ID_FIELD + field_count && what == BN_CLICKED &&
			fields[id - ID_FIELD].setting->control == PORT_CONTROL_KEY)
			key_wait(&fields[id - ID_FIELD]);
		else if (what == BN_SETFOCUS ||
			(id >= ID_FIELD && id < ID_BROWSE && (what == EN_SETFOCUS || what == CBN_SETFOCUS)))
			page_bring(page, (void *)lparam);
		else if (what == BN_CLICKED && id >= ID_IMAGE && id < ID_IMAGE + field_count)
			file_choose(&fields[id - ID_IMAGE], 1);
		else if (what == BN_CLICKED && id >= ID_BROWSE && id < ID_BROWSE + field_count)
		{
			struct field *field = &fields[id - ID_BROWSE];
			if (field->setting->control == PORT_CONTROL_KEY)
				key_show(field, "none");
			else if (field->setting->control == PORT_CONTROL_FILE)
				file_choose(field, 0);
			else
				folder_choose(field);
		}
		return 0;
	}
	default:
		return DefWindowProcW(window, message, wparam, lparam);
	}
}

/* ---- the window ---- */

static void *make(const wide *kind, const char *text, unsigned long style, unsigned long more_style, void *parent, int id)
{
	wide *words = widened(text);
	void *window = CreateWindowExW(more_style, kind, words, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent,
		(void *)(intptr_t)id, instance, NULL);
	free(words);
	if (!window)
		exit(1);
	SendMessageW(window, WM_SETFONT, (uintptr_t)plain_font, 0);
	return window;
}

static void *text_make(void *parent, int number)
{
	return make(L"EDIT", "", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, parent, ID_FIELD + number);
}

static void field_make(struct field *field, void *parent, int number)
{
	const struct port_page_setting *setting = field->setting;
	const struct port_look look = {instance, plain_font, bold_font};
	const int check = setting->control == PORT_CONTROL_CHECK, key = setting->control == PORT_CONTROL_KEY;
	const int list = setting->control == PORT_CONTROL_CHOICE || setting->control == PORT_CONTROL_CARD;
	const unsigned long button = WS_TABSTOP | BS_NOTIFY;
	const char *browse = NULL;
	field->list = list;
	if (setting->control == PORT_CONTROL_KEYS)
	{
		port_key_page_make(list_of_keys(field), parent, &look);
		return;
	}
	/* Create the controls in screen reader order. */
	if (!check)
	{
		field->label = make(L"STATIC", setting->label, SS_NOPREFIX | SS_ENDELLIPSIS, 0, parent, -1);
		SendMessageW(field->label, WM_SETFONT, (uintptr_t)bold_font, 0);
	}
	field->control = check ? make(L"BUTTON", setting->label, button | BS_AUTOCHECKBOX, 0, parent, ID_FIELD + number) :
		key ? make(L"BUTTON", "", button, 0, parent, ID_FIELD + number) :
		list ? make(L"COMBOBOX", "", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, parent, ID_FIELD + number) :
		text_make(parent, number);
	if (check)
		SendMessageW(field->control, WM_SETFONT, (uintptr_t)bold_font, 0);
	else if (!list && !key)
	{
		/* Show the default when the field is empty. */
		char words[80];
		wide *usual;
		snprintf(words, sizeof(words), *setting->usual ? "Usually %s" : "", setting->usual);
		usual = widened(words);
		SendMessageW(field->control, EM_SETCUEBANNER, SHOW_WHEN_FOCUSED, (intptr_t)usual);
		free(usual);
	}
	if (key)
		browse = "No key";
	else if (setting->control == PORT_CONTROL_COPY)
		browse = "Folder...";
	else if (setting->control == PORT_CONTROL_FILE || setting->control == PORT_CONTROL_FOLDER)
		browse = "Browse...";
	if (browse)
		field->browse = make(L"BUTTON", browse, button, 0, parent, ID_BROWSE + number);
	if (setting->control == PORT_CONTROL_COPY)
		field->image = make(L"BUTTON", "Image...", button, 0, parent, ID_IMAGE + number);
	if (*setting->help)
		field->help = make(L"STATIC", setting->help, SS_NOPREFIX, 0, parent, ID_HELP);
}

static void pages_make(void)
{
	size_t i, k, number = 0;
	for (i = 0; i < page_count; i++)
		field_count += table[i].count;
	fields = (struct field *)room((field_count + 1) * sizeof(*fields));
	pages = (struct page *)room((page_count + 1) * sizeof(*pages));
	for (i = 0; i < page_count; i++)
	{
		struct page *page = &pages[i];
		wide *title = widened(table[i].title);
		SendMessageW(page_list, LB_ADDSTRING, 0, (intptr_t)title);
		free(title);
		page->window = CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_CLIENTEDGE, L"Halo2PortSettingsPage", NULL,
			WS_CHILD | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 10, 10, main_window, NULL, instance, NULL);
		if (!page->window)
			exit(1);
		page->first = number;
		page->count = table[i].count;
		for (k = 0; k < page->count; k++, number++)
		{
			fields[number].setting = &table[i].settings[k];
			fields[number].page = i;
			field_make(&fields[number], page->window, (int)number);
		}
	}
	SendMessageW(page_list, LB_SETCURSEL, 0, 0);
}

/* Replace the card list with a text field in the same place. */
static void card_typed(struct field *field)
{
	struct page *page = &pages[field->page];
	char *value = field_value(field), help[256];
	void *list = field->control;
	const int had_focus = GetFocus() == list;
	field->list = 0;
	field->control = text_make(page->window, (int)(field - fields));
	SetWindowPos(field->control, field->label, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	show_text(field->control, value);
	free(value);
	if (focus == list)
		focus = field->control;
	if (had_focus)
		SetFocus(field->control);
	DestroyWindow(list);
	snprintf(help, sizeof(help), "%s Type part of its name, such as Radeon.", field->setting->help);
	show_text(field->help, help);
	page_arrange(page);
}

/* The timer polls for card names. Once the answer is in and the list is closed, stop the timer
   and fill the list, or replace it with a text field if no names came back. */
static void cards_look(void)
{
	const enum port_cards_state cards = port_cards_answer();
	size_t i;
	if (cards == PORT_CARDS_ASKED)
		return;
	for (i = 0; i < field_count; i++)
		if (fields[i].setting->control == PORT_CONTROL_CARD && SendMessageW(fields[i].control, CB_GETDROPPEDSTATE, 0, 0))
			return; /* Wait for the player to close the list. */
	KillTimer(main_window, CARDS_TIMER);
	for (i = 0; i < field_count; i++)
	{
		if (fields[i].setting->control != PORT_CONTROL_CARD)
			continue;
		if (cards == PORT_CARDS_NONE)
			card_typed(&fields[i]);
		else
		{
			char *value = field_value(&fields[i]);
			cards_show(&fields[i], value);
			free(value);
		}
	}
}

static void window_arrange(void)
{
	const int edge = scaled(12), list = scaled(150), button = scaled(100), row = scaled(28);
	const int left = 2 * edge + list, gap = scaled(8);
	struct box box;
	const int play_width = scaled(120), play = play_button ? play_width + edge : 0;
	const int version = version_line ? scaled(36) : 0, update = update_button ? row : 0;
	const int below = version + update ? version + update + edge : 0;
	int right, bottom;
	size_t i;
	GetClientRect(main_window, &box);
	right = box.right - edge;
	bottom = box.bottom - edge - row;
	if (right < list || bottom < row)
		return;
	put(page_list, edge, edge, list, bottom - 2 * edge - below);
	put(version_line, edge, bottom - edge - update - version, list, version); /* A long name takes two lines. */
	put(update_button, edge, bottom - edge - row, list, row);
	if (version_line)
		InvalidateRect(version_line, NULL, ERASE_BACKGROUND);
	for (i = 0; i < page_count; i++)
	{
		/* Leave room for the line and two buttons above a key page. */
		const int above = fields[pages[i].first].setting->control == PORT_CONTROL_KEYS ? scaled(36) + gap : 0;
		put(pages[i].window, left, edge + above, right - left, bottom - 2 * edge - above);
	}
	put(keys_line, left, edge, right - left - 2 * (button + gap), scaled(36));
	put(keys_undo, right - 2 * button - gap, edge + scaled(4), button, row);
	put(keys_reset, right - button, edge + scaled(4), button, row);
	InvalidateRect(keys_line, NULL, ERASE_BACKGROUND);
	page_arrange(&pages[shown_page]);
	put(file_line, edge, bottom + scaled(6), right - 2 * button - 3 * edge - play, row - scaled(6));
	put(play_button, right - 2 * button - 2 * edge - play_width, bottom, play_width, row);
	put(save_button, right - 2 * button - edge, bottom, button, row);
	put(close_button, right - button, bottom, button, row);
	InvalidateRect(file_line, NULL, ERASE_BACKGROUND);
}

/* Ask about unsaved changes and save on Yes. Return 1 to close, or 0 to stay on Cancel or a failed save. */
static int may_close(void)
{
	int answer;
	if (!any_changed())
		return 1;
	answer = say("Save the changes?", MB_YESNOCANCEL | MB_ICONQUESTION);
	return answer == IDNO || (answer == IDYES && save());
}

/* Ask about unsaved changes. If allowed to leave, start the game or update in its own text window.
   Close this window only if the start succeeds. */
static void leave_for(int (*start)(void), const char *else_words)
{
	if (!may_close())
		return;
	if (start())
		DestroyWindow(main_window);
	else
		say(else_words, MB_ICONERROR);
}

static intptr_t __stdcall main_procedure(void *window, unsigned message, uintptr_t wparam, intptr_t lparam)
{
	switch (message)
	{
	case WM_SIZE:
		if (pages)
			window_arrange();
		return 0;
	case WM_GETMINMAXINFO:
		((struct sizes_message *)lparam)->least.x = scaled(640);
		((struct sizes_message *)lparam)->least.y = scaled(420);
		return 0;
	case WM_ACTIVATE:
		if (!(wparam & 0xffff))
			focus = GetFocus();
		else if (pages)
		{
			file_show("");
			if (focus && IsWindowVisible(focus))
				SetFocus(focus);
		}
		return 0;
	case WM_TIMER:
		cards_look();
		return 0;
	case WM_COMMAND:
	{
		const unsigned id = (unsigned)(wparam & 0xffff), what = (unsigned)(wparam >> 16 & 0xffff);
		if (id == ID_KEYS_UNDO && list_shown() >= 0)
			port_key_page_undo((enum port_key_list)list_shown());
		else if (id == ID_KEYS_RESET && list_shown() >= 0)
			port_key_page_reset((enum port_key_list)list_shown());
		else if (id == ID_PAGES && what == LBN_SELCHANGE)
			page_choose((size_t)SendMessageW(page_list, LB_GETCURSEL, 0, 0));
		else if (id == ID_UPDATE)
			leave_for(port_update_start, "The update could not be started. Double-click update.cmd in the game's folder.");
		else if (id == ID_PLAY)
			leave_for(port_play_start, "The game could not be started. Double-click halo2-port.exe in the game's folder.");
		else if (id == ID_SAVE)
			save();
		else if (id == ID_CLOSE)
			SendMessageW(window, WM_CLOSE, 0, 0);
		return 0;
	}
	case WM_CLOSE:
		if (may_close())
			DestroyWindow(window);
		return 0;
	case WM_DESTROY:
		port_cards_stop();
		PostQuitMessage(0);
		return 0;
	default:
		return DefWindowProcW(window, message, wparam, lparam);
	}
}

/* Scroll the page and return 1 so the wheel cannot change the selection in a closed list.
   Return 0 for other messages or while a list is open. Windows reports WHEEL_DELTA units per notch. */
static int wheel_taken(const struct window_message *message)
{
	enum { WHEEL_DELTA = 120, PIXELS_PER_NOTCH = 96 };
	size_t i;
	if (message->message != WM_MOUSEWHEEL)
		return 0;
	for (i = 0; i < field_count; i++)
		if (fields[i].list && SendMessageW(fields[i].control, CB_GETDROPPEDSTATE, 0, 0))
			return 0;
	page_scroll(&pages[shown_page], pages[shown_page].at - (short)(message->wparam >> 16) *
		scaled(PIXELS_PER_NOTCH) / WHEEL_DELTA);
	return 1;
}

/* Read the display's dots per inch for scaled() and make the Windows message font and a semibold version. */
static void fonts_make(void)
{
	struct usual_fonts usual;
	void *context = GetDC(NULL);
	dots = GetDeviceCaps(context, LOGPIXELSY);
	ReleaseDC(NULL, context);
	memset(&usual, 0, sizeof(usual));
	usual.size = sizeof(usual);
	SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(usual), &usual, 0);
	plain_font = CreateFontIndirectW(&usual.message);
	usual.message.weight = 600;
	bold_font = CreateFontIndirectW(&usual.message);
}

static int class_make(const wide *name, window_procedure procedure, int color)
{
	struct window_class window_class;
	memset(&window_class, 0, sizeof(window_class));
	window_class.size = sizeof(window_class);
	window_class.procedure = procedure;
	window_class.instance = instance;
	window_class.icon = LoadIconW(instance, OWN_ICON);
	window_class.cursor = LoadCursorW(NULL, IDC_ARROW);
	/* WNDCLASSEXW.hbrBackground takes a system color index plus one. */
	window_class.background = (void *)(intptr_t)(color + 1);
	window_class.name = name;
	return RegisterClassExW(&window_class) != 0;
}

int main(int argc, char **argv)
{
	static const struct control_classes standard = {sizeof(standard), ICC_STANDARD_CLASSES};
	struct window_message message;
	char version[PORT_BUILD_NAME_SIZE + sizeof("Version: ")];
	int e;
	if (argc == 2 && strcmp(argv[1], PORT_CARDS_OPTION) == 0)
		port_cards_write(); /* The copy exits here without opening a window. */
	instance = GetModuleHandleW(NULL);
	table = port_settings_pages(&page_count);
	if (!table || !class_make(L"Halo2PortSettings", main_procedure, COLOR_BTNFACE) ||
		!class_make(L"Halo2PortSettingsPage", page_procedure, COLOR_WINDOW))
		return 1;
	InitCommonControlsEx(&standard);
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED); /* The folder dialog needs COM. */
	if (!*port_settings_file())
	{
		say("There is no settings file: HALO2_PORT_SETTINGS_FILE is 0, or the folder for it cannot be told.", MB_ICONERROR);
		return 1;
	}
	port_settings_start(); /* Create the file or add missing examples if its list mark differs. */
	fonts_make();
	main_window = CreateWindowExW(WS_EX_CONTROLPARENT, L"Halo2PortSettings", TITLE, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
		CW_USEDEFAULT, CW_USEDEFAULT, scaled(780), scaled(600), NULL, NULL, instance, NULL);
	if (!main_window)
		return 1;
	page_list = make(L"LISTBOX", "", WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, main_window, ID_PAGES);
	keys_line = make(L"STATIC", "", SS_NOPREFIX, 0, main_window, ID_KEYS_LINE);
	keys_undo = make(L"BUTTON", "Undo", WS_TABSTOP, 0, main_window, ID_KEYS_UNDO);
	keys_reset = make(L"BUTTON", "Reset all", WS_TABSTOP, 0, main_window, ID_KEYS_RESET);
	ShowWindow(keys_line, SW_HIDE);
	ShowWindow(keys_undo, SW_HIDE);
	ShowWindow(keys_reset, SW_HIDE);
	pages_make();
	if (port_version_words(version, sizeof(version)))
		version_line = make(L"STATIC", version, SS_NOPREFIX, 0, main_window, ID_VERSION);
	if (port_update_there())
		update_button = make(L"BUTTON", "Check for updates", WS_TABSTOP, 0, main_window, ID_UPDATE);
	file_line = make(L"STATIC", "", SS_NOPREFIX | SS_ENDELLIPSIS, 0, main_window, -1);
	if (port_play_there())
		play_button = make(L"BUTTON", "Start the game", WS_TABSTOP, 0, main_window, ID_PLAY);
	save_button = make(L"BUTTON", "&Save", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, main_window, ID_SAVE);
	close_button = make(L"BUTTON", "Close", WS_TABSTOP, 0, main_window, ID_CLOSE);
	e = file_show("");
	if (e)
	{
		/* Stop before showing a window with no values to save. */
		char words[2048];
		snprintf(words, sizeof(words), "%s\n\nThis file cannot be read: %s.", port_settings_file(), strerror(e));
		main_window = NULL; /* An unowned message gets its own taskbar entry. */
		say(words, MB_ICONERROR);
		return 1;
	}
	window_arrange();
	ShowWindow(pages[0].window, SW_SHOW);
	ShowWindow(main_window, SW_SHOWNORMAL);
	SetFocus(page_list);
	port_cards_ask();
	SetTimer(main_window, CARDS_TIMER, CARDS_TIMER_MS, NULL);
	while (GetMessageW(&message, NULL, 0, 0) > 0)
		if (!key_taken(&message) && !port_key_page_message(&message) && !wheel_taken(&message) &&
			!IsDialogMessageW(main_window, &message))
		{
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
	return 0;
}

#endif
