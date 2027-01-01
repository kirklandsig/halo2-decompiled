/* port/runtime/windows/settings_window_test.c: a made-up player at halo2-settings.exe. settings_window_test.py builds both
   and starts this one under Wine:

       settings_window_test.exe PROGRAM FILE

   Without them it is the game that the window starts (stand_in_game).

   Begin at main, which runs the test_ functions. Each starts PROGRAM afresh. Most use file_put to set up FILE,
   control to find a setting, save to write the changes and file_is to check the result.

   Each check prints PASS or FAIL. Exit status 0 means all passed, 1 means a check or save failed and 2 means bad
   arguments or trouble preparing the test file, starting the program or opening its window. */

#ifdef _WIN32

#include "new_process.h"
#include "settings_change.c"
#include "settings_pages.c"
#include "settings_key_page.h"

enum { ID_PAGES = 100, ID_SAVE = IDOK, ID_CLOSE = IDCANCEL, ID_FIELD = 1000, ID_BROWSE = 2000 }; /* settings_window.c */
enum { WM_SETTEXT = 0xc, WM_GETTEXT = 0xd, LB_GETCOUNT = 0x18b, CLICK = 0xf5 /* BM_CLICK */, STILL_RUNS = 259 };
enum { CP_ACP = 0, WA_INACTIVE = 0, WA_ACTIVE = 1, BST_UNCHECKED = 0, BST_CHECKED = 1 };
enum { LOOK_EVERY_MS = 20, WAIT_MS = 60000, KEY_WAIT_MS = 5000 };
#define MESSAGE_BOX_KIND L"#32770" /* Windows dialog class */

__declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned status);
__declspec(dllimport) int __stdcall EnumChildWindows(void *parent, int (__stdcall *each)(void *window, intptr_t data),
	intptr_t data);
__declspec(dllimport) int __stdcall EnumWindows(int (__stdcall *each)(void *window, intptr_t data), intptr_t data);
__declspec(dllimport) unsigned long __stdcall GetWindowThreadProcessId(void *window, unsigned long *process);
__declspec(dllimport) int __stdcall GetClassNameW(void *window, wide *name, int size);
__declspec(dllimport) int __stdcall GetKeyNameTextW(long place, wide *words, int count);
__declspec(dllimport) intptr_t __stdcall SendMessageTimeoutW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam,
	unsigned flags, unsigned milliseconds, uintptr_t *result);
__declspec(dllimport) int __stdcall PostMessageW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam);

static int checks, failed;
static const char *file_path;
static wide program_path[1024];
static struct port_process program;
static void *window;
static const wide *start_folder; /* where the program starts, or NULL for this test's own folder */

static void check(const char *what, int good)
{
	checks++;
	failed += !good;
	printf("%s %s\n", good ? "PASS" : "FAIL", what);
	fflush(stdout);
}

/* ---- the file ---- */

static void file_put(const char *text)
{
	const int file = open(file_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	if (file < 0 || port_write_whole(file, text, strlen(text)) != 0 || close(file) != 0)
		exit(2);
}

static int file_is(const char *text)
{
	size_t length;
	int e, same;
	char *bytes = port_file_bytes(file_path, &length, &e);
	same = bytes && length == strlen(text) && memcmp(bytes, text, length) == 0;
	if (!same)
		printf("  the file has:\n%s\n", bytes ? bytes : "(none)");
	free(bytes);
	return same;
}

/* ---- the program's windows ---- */

struct search { int id; const wide *kind; void *found; };

static int wide_same(const wide *a, const wide *b)
{
	size_t i;
	for (i = 0; a[i] && a[i] == b[i]; i++)
		;
	return a[i] == b[i];
}

static int is_kind(void *candidate, const wide *kind)
{
	wide name[64];
	return GetClassNameW(candidate, name, 64) > 0 && wide_same(name, kind);
}

static int __stdcall look_at_top(void *candidate, intptr_t data)
{
	struct search *search = (struct search *)data;
	unsigned long process = 0;
	GetWindowThreadProcessId(candidate, &process);
	if (process == program.process_id && is_kind(candidate, search->kind) && IsWindowVisible(candidate))
		search->found = candidate;
	return !search->found;
}

static int __stdcall look_at_child(void *candidate, intptr_t data)
{
	struct search *search = (struct search *)data;
	if (GetDlgCtrlID(candidate) == search->id)
		search->found = candidate;
	return !search->found;
}

/* Poll for PROGRAM's visible top-level window of class KIND, allowing WAIT_MS in pauses.
   Return NULL on timeout or if the program ends or its status cannot be read. */
static void *top_window(const wide *kind)
{
	int waited;
	for (waited = 0; waited < WAIT_MS; waited += LOOK_EVERY_MS)
	{
		struct search search = {0, kind, NULL};
		unsigned long status = 0;
		EnumWindows(look_at_top, (intptr_t)&search);
		if (search.found)
			return search.found;
		if (!GetExitCodeProcess(program.process, &status) || status != STILL_RUNS)
			return NULL;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return NULL;
}

static void *child(void *parent, int id)
{
	struct search search = {id, NULL, NULL};
	EnumChildWindows(parent, look_at_child, (intptr_t)&search);
	return search.found;
}

static void program_launch(void)
{
	struct port_start_up start;
	memset(&start, 0, sizeof(start));
	start.size = sizeof(start);
	if (!CreateProcessW(program_path, NULL, NULL, NULL, 0, 0, NULL, start_folder, &start, &program))
	{
		printf("FAIL the program does not start\n");
		exit(2);
	}
}

static void program_start(void)
{
	program_launch();
	window = top_window(L"Halo2PortSettings");
	if (!window)
	{
		printf("FAIL the window does not open\n");
		TerminateProcess(program.process, 1);
		exit(2);
	}
	SendMessageW(window, WM_USER, 0, 0); /* Wait until the window is handling messages. */
}

/* Set the cards for the next start (pc_check_stand_ins.c). Separate names with | and use "software" for a CPU driver.
   "crash" or "hang" alone makes the driver do just that. */
static void cards_are(const char *cards)
{
	setenv("PORT_PC_CHECK_CARD", cards, 1);
}

/* Poll for the program to exit, allowing WAIT_MS in pauses. Return 1 only for exit status 0. */
static int program_ended(void)
{
	unsigned long status = STILL_RUNS;
	int waited;
	for (waited = 0; waited < WAIT_MS && GetExitCodeProcess(program.process, &status) && status == STILL_RUNS;
		waited += LOOK_EVERY_MS)
		port_writing_pause(LOOK_EVERY_MS);
	return status == 0;
}

static void window_comes_back(void)
{
	SendMessageW(window, WM_ACTIVATE, WA_INACTIVE, 0);
	SendMessageW(window, WM_ACTIVATE, WA_ACTIVE, 0);
}

static void press(void *parent, int id)
{
	PostMessageW(parent, WM_COMMAND, (uintptr_t)id, (intptr_t)child(parent, id));
}

/* Poll for a dialog, press button ID and poll until the dialog is hidden. Allow WAIT_MS in pauses each time.
   Return 1 if it appears and becomes invisible, or 0 otherwise. */
static int answer(int id)
{
	void *box = top_window(MESSAGE_BOX_KIND);
	int waited;
	if (!box)
		return 0;
	if (id == IDOK && !child(box, IDOK))
		id = IDCANCEL; /* Windows uses IDCANCEL for a lone OK button. Wine uses IDOK. */
	press(box, id);
	for (waited = 0; waited < WAIT_MS && IsWindowVisible(box); waited += LOOK_EVERY_MS)
		port_writing_pause(LOOK_EVERY_MS);
	return !IsWindowVisible(box);
}

/* Save and wait up to WAIT_MS. An unexpected dialog would go unanswered, so end both programs if the save times out. */
static void save(void)
{
	uintptr_t result;
	if (SendMessageTimeoutW(window, WM_COMMAND, ID_SAVE, 0, 0, WAIT_MS, &result))
		return;
	printf("FAIL saving brings a message, or does not end\n");
	TerminateProcess(program.process, 1);
	exit(1);
}

/* ---- the controls ---- */

/* Return the control for NAME, or NULL for key lists and missing settings. IDs follow page order. */
static void *control(const char *name)
{
	size_t count, i, k;
	int number = 0;
	const struct port_page *pages = port_settings_pages(&count);
	for (i = 0; i < count; i++)
		for (k = 0; k < pages[i].count; k++, number++)
			if (strcmp(pages[i].settings[k].name, name) == 0 && pages[i].settings[k].control != PORT_CONTROL_KEYS)
				return child(window, ID_FIELD + number);
	return NULL;
}

static void type(const char *name, const wide *text)
{
	SendMessageW(control(name), WM_SETTEXT, 0, (intptr_t)text);
}

static int says(const char *name, const wide *text)
{
	wide now[512] = {0};
	SendMessageW(control(name), WM_GETTEXT, 512, (intptr_t)now);
	return wide_same(now, text);
}

/* Return 1 once the card list has COUNT entries. COUNT 0 asks for a text field instead.
   Return 0 after WAIT_MS in pauses without a match. */
static int card_is(intptr_t count)
{
	int waited;
	for (waited = 0; waited < WAIT_MS; waited += LOOK_EVERY_MS)
	{
		void *now = control("HALO2_PORT_VULKAN_DEVICE");
		if (count ? now && is_kind(now, L"ComboBox") && SendMessageW(now, CB_GETCOUNT, 0, 0) == count :
			now && is_kind(now, L"Edit"))
			return 1;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

/* ---- the tests ---- */

#define FULL "HALO2_PORT_WINDOW_FULLSCREEN"
#define MOUSE "HALO2_PORT_WINDOW_MOUSE"
#define FIT "HALO2_PORT_WINDOW_FIT"
#define CARD "HALO2_PORT_VULKAN_DEVICE"
#define SAVES "HALO2_PORT_ROOT"
#define KEY "HALO2_PORT_WINDOW_FULLSCREEN_KEY"
#define KEYS "HALO2_PORT_WINDOW_MAP"
#define MENU_KEYS "HALO2_PORT_WINDOW_MENU_MAP"
#define HEADSET "PORT_ONLINE_HEADSET"
#define MICROPHONE HEADSET "_MICROPHONE"
#define EARPIECE HEADSET "_EARPIECE"

static void test_first_start(void)
{
	size_t count, i, k, missing = 0;
	const struct port_page *pages = port_settings_pages(&count);
	struct port_settings_file *file;
	const char *value;
	int e;
	unlink(file_path);
	program_start();
	file = port_settings_open(file_path, &e);
	check("a first start creates settings with the default mouse value commented out",
		file && strstr(file->text.data, "\r\n#" MOUSE " = 1\r\n") &&
		port_settings_find(file, MOUSE, &value) == PORT_FOUND_NONE);
	port_settings_close(file);
	check("the page list has one entry per settings page",
		SendMessageW(child(window, ID_PAGES), LB_GETCOUNT, 0, 0) == (intptr_t)count);
	for (i = 0; i < count; i++)
		for (k = 0; k < pages[i].count; k++)
			if (pages[i].settings[k].control != PORT_CONTROL_KEYS && !control(pages[i].settings[k].name))
				missing++;
	check("every setting on a page has a control", !missing);
	press(window, ID_CLOSE);
	check("the unchanged first window closes without a prompt", program_ended());
}

static void test_values(void)
{
	enum { FIT_WINDOW = 0, WHOLE_STEPS = 1, STRETCH = 2 };
	static const char before[] = "# mine\r\n" FULL " = 1\r\n" MOUSE " = 2.5\r\n" FIT " = whole\r\n#" CARD " =\r\n" SAVES
		" = D:\\Spiele \xc3\xa9\r\n";
	file_put(before);
	program_start();
	check("a PC with only a CPU driver gets a text field for the card name", card_is(0));
	check("the controls show the saved fullscreen, mouse, picture size, card and saves folder values",
		SendMessageW(control(FULL), BM_GETCHECK, 0, 0) == BST_CHECKED && says(MOUSE, L"2.5") &&
		SendMessageW(control(FIT), CB_GETCURSEL, 0, 0) == WHOLE_STEPS && says(CARD, L"") && says(SAVES, L"D:\\Spiele \x00e9"));
	save();
	check("saving unchanged controls preserves the original file", file_is(before));
	SendMessageW(control(FULL), BM_SETCHECK, BST_UNCHECKED, 0);
	SendMessageW(control(FIT), CB_SETCURSEL, STRETCH, 0);
	type(MOUSE, L"");
	type(CARD, L"Arc \x20ac");
	save();
	check("saving writes stretch and the card name and resets fullscreen and mouse speed",
		file_is("# mine\r\n#" FULL " = 0\r\n#" MOUSE " = 1\r\n" FIT " = stretch\r\n"
			CARD " = Arc \xe2\x82\xac\r\n" SAVES " = D:\\Spiele \xc3\xa9\r\n"));
	SendMessageW(control(FIT), CB_SETCURSEL, FIT_WINDOW, 0);
	save();
	check("choosing Fit the window comments out the picture size setting",
		file_is("# mine\r\n#" FULL " = 0\r\n#" MOUSE " = 1\r\n#" FIT " = any\r\n"
			CARD " = Arc \xe2\x82\xac\r\n" SAVES " = D:\\Spiele \xc3\xa9\r\n"));
	press(window, ID_CLOSE);
	check("the window closes without prompting after the changes are saved", program_ended());
}

/* Check that saving and reloading preserve outside edits to fields the player left alone. */
static void test_edited_beside(void)
{
	file_put("#" FULL " = 0\r\n#" MOUSE " = 1\r\n#" CARD " =\r\n");
	program_start();
	card_is(0);
	SendMessageW(control(FULL), BM_SETCHECK, BST_CHECKED, 0);
	file_put("# from the editor\r\n#" FULL " = 0\r\n" MOUSE " = 3\r\n#" CARD " =\r\n");
	save();
	check("saving fullscreen preserves the editor's mouse speed and comment", file_is("# from the editor\r\n" FULL
		" = 1\r\n" MOUSE " = 3\r\n#" CARD " =\r\n"));
	check("saving refreshes the mouse speed from the editor's change", says(MOUSE, L"3"));
	type(CARD, L"Arc");
	file_put(FULL " = 1\r\n" MOUSE " = 4\r\n" CARD " = Radeon\r\n");
	window_comes_back();
	check("returning to the window shows the editor's new mouse speed", says(MOUSE, L"4"));
	check("returning to the window keeps the unsaved card name Arc", says(CARD, L"Arc"));
	save();
	check("saving replaces the editor's Radeon with Arc and keeps the edited mouse speed",
		file_is(FULL " = 1\r\n" MOUSE " = 4\r\n" CARD " = Arc\r\n"));
	unlink(file_path);
	type(MOUSE, L"5");
	save();
	{
		int e;
		const char *value;
		struct port_settings_file *file = port_settings_open(file_path, &e);
		check("saving after deletion recreates the file with the new mouse speed", file &&
			port_settings_find(file, MOUSE, &value) == PORT_FOUND_VALUE && strcmp(value, "5") == 0);
		port_settings_close(file);
	}
	press(window, ID_CLOSE);
	program_ended();
}

static void test_refused(void)
{
	static const char before[] = FULL " = 0\r\n" MOUSE " = fast\r\n" FIT " = wide\r\n";
	file_put(before);
	program_start();
	check("the controls display the invalid mouse speed and picture size as written",
		says(MOUSE, L"fast") && says(FIT, L"wide"));
	SendMessageW(control(FULL), BM_SETCHECK, BST_CHECKED, 0);
	type(MOUSE, L"200");
	press(window, ID_SAVE);
	check("saving mouse speed 200 shows an error", answer(IDOK));
	check("an invalid mouse speed prevents saving even the fullscreen change", file_is(before));
	type(MOUSE, L"20");
	save();
	check("correcting mouse speed saves both speed and fullscreen and preserves the invalid picture size",
		file_is(FULL " = 1\r\n" MOUSE " = 20\r\n" FIT " = wide\r\n"));
	press(window, ID_CLOSE);
	program_ended();
}

static void test_close(void)
{
	static const char before[] = "#" MOUSE " = 1\r\n";
	file_put(before);
	program_start();
	type(MOUSE, L"2");
	press(window, ID_CLOSE);
	check("closing with unsaved changes asks whether to save", answer(IDCANCEL));
	check("Cancel keeps the window open with the edit and leaves the file unchanged",
		IsWindowVisible(window) && says(MOUSE, L"2") && file_is(before));
	press(window, ID_CLOSE);
	check("No closes the window without saving the new mouse speed",
		answer(IDNO) && program_ended() && file_is(before));
	program_start();
	type(MOUSE, L"2");
	press(window, ID_CLOSE);
	check("Yes saves the new mouse speed and closes the window",
		answer(IDYES) && program_ended() && file_is(MOUSE " = 2\r\n"));
	program_start();
	type(MOUSE, L"-1");
	press(window, ID_CLOSE);
	check("Yes with an invalid mouse speed shows an error and keeps the window open and the file unchanged",
		answer(IDYES) && answer(IDOK) && IsWindowVisible(window) && file_is(MOUSE " = 2\r\n"));
	press(window, ID_CLOSE);
	answer(IDNO);
	program_ended();
}

struct key_codes { int virtual_key; unsigned scan; };
static const struct key_codes escape = {0x1b, 1}, enter = {0x0d, 0x1c}, f11 = {0x7a, 0x57};
static const struct key_codes f10 = {0x79, 0x44};
static const struct key_codes r_key = {'R', 0x13}, delete_key = {0x2e, 0x53};
enum { SCAN_SHIFT = 16, UP = (int)0xc0000000 };

/* Post a press and release to BUTTON using the virtual key and scan code Windows sends. */
static void key(void *button, struct key_codes codes, intptr_t more)
{
	const intptr_t place = 1 | (intptr_t)codes.scan << SCAN_SHIFT | more;
	PostMessageW(button, KEY_DOWN, (uintptr_t)codes.virtual_key, place);
	PostMessageW(button, KEY_UP, (uintptr_t)codes.virtual_key, place | UP);
}

enum { TEXT_GONE, SHOWS_TEXT };

/* Poll for the button to show TEXT or stop showing it. Allow KEY_WAIT_MS in pauses. */
static int wait_says(const char *name, const wide *text, int want)
{
	int waited;
	for (waited = 0; waited < KEY_WAIT_MS; waited += LOOK_EVERY_MS)
	{
		if (says(name, text) == want)
			return 1;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

static void test_key(void)
{
	static const wide waits[] = L"Press a key (Esc to cancel)";
	enum { EXTENDED = 1 << 24, HELD = 1 << 30 };
	static const struct key_codes left_windows = {0x5b, 0x5b};
	static const struct key_codes page_down = {0x22, 0x51};
	int no_key_button, went;
	static const char before[] = "#" KEY " = f11\r\n";
	void *page;
	file_put(before);
	program_start();
	page = GetParent(control(KEY));
	no_key_button = GetDlgCtrlID(control(KEY)) - ID_FIELD + ID_BROWSE;
	check("the fullscreen key button initially shows F11", says(KEY, L"F11"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	check("clicking the fullscreen key button shows the key prompt", says(KEY, waits));
	key(control(KEY), escape, 0);
	check("Escape cancels the key prompt and restores F11", wait_says(KEY, L"F11", SHOWS_TEXT));
	save();
	check("saving after Escape leaves the key setting unchanged", file_is(before));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(control(KEY), enter, HELD);
	key(control(KEY), left_windows, EXTENDED);
	check("a held Enter and the left Windows key leave the key prompt open", says(KEY, waits));
	key(control(KEY), f10, 0);
	check("pressing F10 changes the fullscreen key button to F10", wait_says(KEY, L"F10", SHOWS_TEXT));
	save();
	check("saving F10 writes f10 as the fullscreen key", file_is(KEY " = f10\r\n"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(control(KEY), page_down, EXTENDED);
	/* A sent Save could overtake the posted key. Wait for the prompt to change since Windows supplies the label. */
	went = wait_says(KEY, waits, TEXT_GONE);
	save();
	check("Page Down ends the key prompt and saves as pagedown", went && file_is(KEY " = pagedown\r\n"));
	SendMessageW(child(page, no_key_button), CLICK, 0, 0);
	check("clearing the fullscreen key makes the button show No key", says(KEY, L"No key"));
	save();
	check("saving No key writes none as the fullscreen key", file_is(KEY " = none\r\n"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	SendMessageW(control(KEY), CLICK, 0, 0);
	check("a second click cancels the key prompt and restores No key", says(KEY, L"No key"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(control(KEY), f11, 0);
	check("pressing F11 restores the default key on the button", wait_says(KEY, L"F11", SHOWS_TEXT));
	save();
	check("saving the default F11 comments out the fullscreen key", file_is(before));
	file_put(KEY " = banana\r\n");
	window_comes_back();
	check("the key button shows the unrecognized name banana from the file", says(KEY, L"banana"));
	press(window, ID_CLOSE);
	program_ended();
}

/* settings_key_page.h numbers the row controls. Jump and Reload are rows 5 and 9 in play_rows in settings_key_lists.c.
   The page order comes from settings_pages.c and the three controls above the rows from settings_window.c. */
enum { PILL = PORT_KEY_ID, MENU_PILL = PORT_KEY_ID + PORT_KEY_ID_LIST, ROW = PORT_KEY_ID_ROW,
	ADD = PORT_KEY_ADD, RESET = PORT_KEY_RESET, JUMP = 5 * ROW, RELOAD = 9 * ROW,
	KEYS_PAGE = 5, MENU_KEYS_PAGE = 6, UNDO = 102, RESET_ALL = 103, KEYS_LINE = 104 };

static void page_choose(int index)
{
	void *list = child(window, ID_PAGES);
	SendMessageW(list, LB_SETCURSEL, (uintptr_t)index, 0);
	SendMessageW(window, WM_COMMAND, ID_PAGES | LBN_SELCHANGE << 16, (intptr_t)list);
}

/* Poll for a visible control with TEXT, or a hidden or missing control if TEXT is NULL.
   Allow KEY_WAIT_MS in pauses. Return 1 on success and 0 on timeout. */
static int shows(int id, const wide *text)
{
	int waited;
	for (waited = 0; waited < KEY_WAIT_MS; waited += LOOK_EVERY_MS)
	{
		wide now[256] = {0};
		void *item = child(window, id);
		if (!item || !IsWindowVisible(item))
		{
			if (!text)
				return 1;
		}
		else if (text)
		{
			SendMessageW(item, WM_GETTEXT, 256, (intptr_t)now);
			if (wide_same(now, text))
				return 1;
		}
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

/* Click near the left edge of the button or on the cross at the right end of a pill. */
static void pill_click(int id, int cross)
{
	void *pill = child(window, id);
	struct box box;
	intptr_t place;
	if (!pill || !GetClientRect(pill, &box))
		return;
	place = (box.bottom / 2) << 16 | (cross ? box.right - 8 : 8);
	PostMessageW(pill, WM_LBUTTONDOWN, 1, place);
	PostMessageW(pill, WM_LBUTTONUP, 0, place);
}

static const wide play_hint[] = L"Click a key to change it. The names are for the game's usual button layout.";

static void test_keys(void)
{
	enum { SPACE_SCAN = 0x39 };
	static const char before[] = "#" KEYS " =\r\n#" MENU_KEYS " =\r\n";
	wide enter_label[64] = {0}, space_label[64] = {0}; /* The keyboard layout supplies both labels. */
	GetKeyNameTextW((long)enter.scan << SCAN_SHIFT, enter_label, 64);
	GetKeyNameTextW((long)SPACE_SCAN << SCAN_SHIFT, space_label, 64);
	file_put(before);
	program_start();
	page_choose(KEYS_PAGE);
	check("Jump shows the usual Enter key", *enter_label && shows(PILL + JUMP + 1, enter_label));
	check("the default keys need no reset or undo", shows(PILL + JUMP + RESET, NULL) && shows(UNDO, NULL));
	save();
	check("saving an untouched key page preserves the file", file_is(before));
	pill_click(PILL + JUMP + 1, 1);
	check("a click on a key's cross removes that key alone", shows(PILL + JUMP + 1, NULL) &&
		shows(PILL + JUMP + RESET, L"Reset: Jump"));
	save();
	check("removing Enter saves Space alone for Jump", file_is(KEYS " = a:space\r\n#" MENU_KEYS " =\r\n"));
	pill_click(PILL + JUMP + ADD, 0);
	check("+ waits for a key", shows(PILL + JUMP + 1, L"Press a key..."));
	key(child(window, PILL + JUMP + 1), f11, 0);
	check("F11 leaves the new pill waiting for a different key",
		shows(KEYS_LINE, L"F11 is the full screen key. Press another one, or change that on the Controls page.") &&
		shows(PILL + JUMP + 1, L"Press a key..."));
	key(child(window, PILL + JUMP + 1), r_key, 0);
	check("a key comes from the row that had it", shows(PILL + JUMP + 1, L"R") && shows(PILL + RELOAD + 1, NULL));
	pill_click(PILL + JUMP, 0);
	check("a click on a key waits for another", shows(PILL + JUMP, L"Press a key..."));
	pill_click(PILL + JUMP, 1);
	check("clicking the cross while waiting cancels the change",
		*space_label && shows(PILL + JUMP, space_label) && shows(KEYS_LINE, play_hint) &&
		shows(PILL + JUMP + 1, L"R"));
	pill_click(PILL + JUMP, 0);
	shows(PILL + JUMP, L"Press a key...");
	pill_click(PILL + JUMP, 0);
	check("a second click is the mouse's left button", shows(PILL + JUMP, L"Left mouse"));
	pill_click(PILL + JUMP + 1, 0);
	shows(PILL + JUMP + 1, L"Press a key...");
	PostMessageW(child(window, PILL + JUMP + 1), WM_MOUSEWHEEL, (uintptr_t)120 << 16, 0);
	check("turning the wheel up assigns it to Jump", shows(PILL + JUMP + 1, L"Wheel up"));
	save();
	/* Moving R to Jump and then replacing it leaves Reload with only E. */
	check("the mouse and wheel are saved with the game's names",
		file_is(KEYS " = x:e, a:mouseleft, a:wheelup\r\n#" MENU_KEYS " =\r\n"));
	press(window, UNDO);
	check("Undo takes back the last change", shows(PILL + JUMP + 1, L"R"));
	key(child(window, PILL + JUMP + 1), delete_key, 0);
	check("the Delete key removes a key", shows(PILL + JUMP + 1, NULL));
	pill_click(PILL + JUMP, 1);
	check("removing the last key shows No key", shows(PILL + JUMP + PORT_KEY_NONE, L"No key"));
	press(GetParent(child(window, PILL + JUMP)), PILL + JUMP + RESET);
	check("a row is reset by itself", shows(PILL + JUMP + RESET, NULL) && shows(PILL + JUMP + PORT_KEY_NONE, NULL));
	SendMessageW(window, WM_COMMAND, RESET_ALL, 0);
	save();
	check("Reset all restores the usual keys", file_is("#" KEYS " =\r\n#" MENU_KEYS " =\r\n"));
	file_put(KEYS " = a:f\r\n" MENU_KEYS " = b:f\r\n");
	window_comes_back();
	check("a list from an editor shows", shows(PILL + JUMP, L"F") && shows(UNDO, NULL));
	page_choose(MENU_KEYS_PAGE);
	check("the menu page shows the edited Back key", shows(MENU_PILL + ROW, L"F") && shows(PILL + JUMP, NULL));
	press(window, ID_CLOSE);
	check("closing after external edits requires no save", program_ended());
}

struct thread_windows /* GUITHREADINFO */
{
	unsigned long size, flags;
	void *active, *focus, *capture, *menu_owner, *move_size, *caret;
	struct box caret_box;
};
__declspec(dllimport) int __stdcall GetGUIThreadInfo(unsigned long thread, struct thread_windows *info);

/* Wait for visible control ID to get focus on the settings thread. GetFocus would query the test thread. */
static int focused(int id)
{
	struct thread_windows info = {0};
	unsigned long thread = GetWindowThreadProcessId(window, NULL);
	int waited;
	info.size = sizeof(info);
	for (waited = 0; waited < KEY_WAIT_MS; waited += LOOK_EVERY_MS)
	{
		if (thread && GetGUIThreadInfo(thread, &info) && info.focus && IsWindowVisible(info.focus) &&
			GetDlgCtrlID(info.focus) == id)
			return 1;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

/* Check where the next keystroke goes when a temporary pill, an added key or Undo disappears. */
static void test_key_focus(void)
{
	const int add = PILL + JUMP + ADD, extra = PILL + JUMP + 2;
	file_put("#" KEYS " =\r\n");
	program_start();
	page_choose(KEYS_PAGE);
	pill_click(add, 0);
	check("adding a key focuses the new pill", shows(extra, L"Press a key...") && focused(extra));
	key(child(window, extra), escape, 0);
	check("Esc returns focus to Jump's plus button", focused(add) && shows(extra, NULL));
	pill_click(add, 0);
	check("the plus button can start another wait after Esc", shows(extra, L"Press a key...") && focused(extra));
	pill_click(extra, 1);
	check("canceling with the cross returns focus to the plus button", focused(add) && shows(extra, NULL));
	pill_click(add, 0);
	shows(extra, L"Press a key...");
	key(child(window, extra), r_key, 0);
	check("the added R pill has focus", shows(extra, L"R") && focused(extra));
	pill_click(add, 0);
	check("Jump can wait for a fourth key", shows(extra + 1, L"Press a key..."));
	key(child(window, extra + 1), f10, 0);
	check("the fourth Jump key has focus", shows(extra + 1, L"F10") && focused(extra + 1));
	/* Send Undo without moving focus to its button, as Ctrl+Z does. */
	SendMessageW(window, WM_COMMAND, UNDO, 0);
	check("undoing an added key keeps focus in its row for another undo",
		focused(add) && shows(extra + 1, NULL) && shows(extra, L"R") && shows(UNDO, L"Undo"));
	pill_click(UNDO, 0);
	check("using the last Undo moves focus to Reset all", focused(RESET_ALL) && shows(UNDO, NULL));
	press(window, ID_CLOSE);
	check("undoing every edit lets the window close without a prompt", program_ended());
}

/* Check the focused control and the line above the rows after edits outside the window. */
static void test_key_reload(void)
{
	static const wide warning[] =
		L"The game cannot use a part of this list in settings.txt. A change here takes that part out.";
	const int second = PILL + JUMP + 1, third = PILL + JUMP + 2;
	void *page;
	file_put(KEYS " = a:space,a:enter,a:r\r\n");
	program_start();
	page_choose(KEYS_PAGE);
	page = GetParent(child(window, third));
	pill_click(third, 0);
	shows(third, L"Press a key...");
	key(child(window, third), escape, 0);
	check("Esc on an existing key keeps focus on it", shows(third, L"R") && focused(third));
	file_put(KEYS " = a:space,b:unknown\r\n");
	window_comes_back();
	check("a removed key gives up focus when the window returns", shows(third, NULL) &&
		focused(PILL + JUMP + ADD));
	check("an unusable pair added by an editor brings up the warning", shows(KEYS_LINE, warning));
	/* A delayed click can arrive for either hidden pill, including the next slot that + would use. */
	SendMessageW(page, WM_COMMAND, second, (intptr_t)child(window, second));
	check("a hidden pill beside the last key cannot start waiting", shows(second, NULL) && shows(KEYS_LINE, warning));
	SendMessageW(page, WM_COMMAND, third, (intptr_t)child(window, third));
	check("a hidden pill further along the row cannot start waiting", shows(KEYS_LINE, warning));
	file_put(KEYS " = a:space\r\n");
	window_comes_back();
	check("fixing the pair in an editor restores the play hint", shows(KEYS_LINE, play_hint));
	file_put(KEYS " = a:space\r\n" KEY " = space\r\n");
	window_comes_back();
	check("reserving Space for full screen brings up the warning", shows(KEYS_LINE, warning));
	page_choose(MENU_KEYS_PAGE);
	file_put(KEYS " = a:space\r\n" KEY " = space\r\n" MENU_KEYS " = b:r\r\n");
	window_comes_back();
	check("adding a menu list explains that its keys are independent",
		shows(KEYS_LINE, L"Click a key to change it. These keys are for menus alone."));
	file_put(KEYS " = a:space\r\n" KEY " = space\r\n");
	window_comes_back();
	check("removing the menu list explains that play keys count again",
		shows(KEYS_LINE, L"Click a key to change it. Until you do, what you change on the Keys page counts here too."));
	press(window, ID_CLOSE);
	check("reloading the lists makes no unsaved change", program_ended());
}

/* Check that an addition or reset that cannot fit reports the problem without changing the file or Undo. */
static void test_full_map(void)
{
	enum { MAP_LIMIT = 128 }; /* This is PORT_WINDOW_BINDINGS in window_parts.h. */
	static const wide full[] = L"There is no room for another key in this list.";
	char text[4096] = KEYS " = keyboard,mine";
	int i;
	for (i = 0; i < MAP_LIMIT; i++)
		snprintf(text + strlen(text), sizeof(text) - strlen(text), ",b:key%d", 100 + i);
	strcpy(text + strlen(text), "\r\n");
	file_put(text);
	program_start();
	page_choose(KEYS_PAGE);
	pill_click(PILL + JUMP + ADD, 0);
	shows(PILL + JUMP, L"Press a key...");
	key(child(window, PILL + JUMP), r_key, 0);
	check("a full list explains why it cannot add R", shows(KEYS_LINE, full) && shows(PILL + JUMP, NULL) &&
		shows(UNDO, NULL));
	/* Restore the hint so that the reset has to produce its own message. */
	page_choose(MENU_KEYS_PAGE);
	page_choose(KEYS_PAGE);
	check("Jump offers a reset on a full map", shows(KEYS_LINE, play_hint) && shows(PILL + JUMP + RESET, L"Reset: Jump"));
	pill_click(PILL + JUMP + RESET, 0);
	check("a full list refuses a reset that cannot fit", shows(KEYS_LINE, full) && shows(PILL + JUMP, NULL) &&
		shows(UNDO, NULL));
	save();
	check("failed additions and resets leave a full list intact", file_is(text));
	press(window, ID_CLOSE);
	program_ended();
}

/* Check both closing without an edit and saving another setting beside a long list. */
static void test_long_list(void)
{
	enum { SPACES = 5000 };
	char text[SPACES + 128] = MOUSE " = 1\r\n" KEYS " = a:space,";
	const size_t end = strlen(text);
	memset(text + end, ' ', SPACES);
	strcpy(text + end + SPACES, "a:r\r\n");
	file_put(text);
	program_start();
	press(window, ID_CLOSE);
	check("an untouched long list closes without a prompt or a write", program_ended() && file_is(text));
	program_start();
	type(MOUSE, L"2");
	save();
	text[sizeof(MOUSE " = ") - 1] = '2';
	check("saving mouse speed preserves the entire long key list", file_is(text));
	press(window, ID_CLOSE);
	program_ended();
}

#define STARTED "HALO2_PORT_TEST_STARTED" /* the test's own file, in which a stand-in says that it was started */
static char started_path[1300];

/* Record the mouse speed inherited from the settings window and whether the current folder contains halo2-settings.exe.
   settings_window_test.py copies this test to halo2-port.exe beside the settings program.
   STARTED names the variable that gives the output path. Without it a manual start writes no file. */
static int stand_in_game(void)
{
	const char *path = getenv(STARTED), *speed = getenv(MOUSE);
	const int beside = open("halo2-settings.exe", O_RDONLY | O_CLOEXEC);
	char line[100];
	int file;
	if (!path)
	{
		printf("This is the settings window test's stand-in for the game. It does nothing. Press Enter.\n");
		fflush(stdout);
		return read(0, line, 1) < 0;
	}
	file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
	snprintf(line, sizeof(line), "played, mouse %s, %s\r\n", speed ? speed : "unset", beside >= 0 ? "in its folder" : "elsewhere");
	return file < 0 || port_write_whole(file, line, strlen(line)) != 0;
}

/* Poll for the stand-in to write exactly LINE to the test file, then try to remove it.
   Allow WAIT_MS in pauses for each step. The stand-in runs separately.
   Return 1 if the contents match or 0 on timeout, regardless of removal. */
static int has_started(const char *line)
{
	int waited, there = 0;
	for (waited = 0; waited < WAIT_MS && !there; waited += LOOK_EVERY_MS)
	{
		size_t length = 0;
		int e;
		char *bytes = port_file_bytes(started_path, &length, &e);
		there = bytes && length == strlen(line) && memcmp(bytes, line, length) == 0;
		free(bytes);
		port_writing_pause(LOOK_EVERY_MS);
	}
	/* (the stand-in may still hold it for a moment) */
	for (waited = 0; waited < WAIT_MS && unlink(started_path) != 0; waited += LOOK_EVERY_MS)
		port_writing_pause(LOOK_EVERY_MS);
	return there;
}

/* Put the path of NAME beside the program in PATH. */
static void beside_program(const char *program_name, const char *name, char path[1300])
{
	size_t end = strlen(program_name);
	while (end && program_name[end - 1] != '\\' && program_name[end - 1] != '/')
		end--;
	snprintf(path, 1300, "%.*s%s", (int)end, program_name, name);
}

enum { ID_VERSION = 105, ID_UPDATE = 106, ID_PLAY = 107 };

static void test_version(const char *program_name)
{
	char game[1300], update[1300], game_away[1300], update_away[1300], name[50];
	int file;
	off_t length;
	beside_program(program_name, "halo2-port.exe", game);
	beside_program(program_name, "update.cmd", update);
	beside_program(program_name, "halo2-port.away", game_away);
	beside_program(program_name, "update.away", update_away);
	file_put("");
	check("the game and update.cmd can be moved away", rename(game, game_away) == 0 && rename(update, update_away) == 0);
	program_start();
	check("without them there is no version and no button for either",
		!child(window, ID_VERSION) && !child(window, ID_UPDATE) && !child(window, ID_PLAY));
	press(window, ID_CLOSE);
	program_ended();
	check("and back", rename(game_away, game) == 0 && rename(update_away, update) == 0);
	program_start();
	check("a game without a build name has its button and no version",
		!child(window, ID_VERSION) && child(window, ID_UPDATE) && child(window, ID_PLAY));
	press(window, ID_CLOSE);
	program_ended();
	/* (in two parts, or this program would have the name itself) */
	snprintf(name, sizeof(name), "port %s: test build 5\n", "build");
	file = open(game, O_RDWR | O_CLOEXEC);
	length = file < 0 ? -1 : lseek(file, 0, SEEK_END);
	if (length < 0 || port_write_whole(file, name, strlen(name)) != 0)
		exit(2);
	close(file);
	program_start();
	check("the version is the build name in the game's program", shows(ID_VERSION, L"Version: test build 5"));
	press(window, ID_CLOSE);
	program_ended();
	file = open(game, O_RDWR | O_CLOEXEC);
	if (file < 0 || ftruncate(file, length) != 0)
		exit(2);
	close(file);
}

/* Check that Cancel keeps the window open without starting the update and No starts it without saving.
   settings_window_test.py writes a stand-in update.cmd that records its start in the test file. */
static void test_update(void)
{
	struct stat status;
	file_put(MOUSE " = 3\r\n");
	program_start();
	type(MOUSE, L"4");
	press(window, ID_UPDATE);
	check("Check for updates asks about unsaved changes, and Cancel stays", answer(IDCANCEL) && IsWindowVisible(window));
	check("and starts nothing", stat(started_path, &status) != 0 && file_is(MOUSE " = 3\r\n"));
	press(window, ID_UPDATE);
	check("No closes the window without saving", answer(IDNO) && program_ended());
	check("and starts update.cmd", has_started("updated\r\n") && file_is(MOUSE " = 3\r\n"));
}

static void test_play(void)
{
	file_put(MOUSE " = 3\r\n");
	start_folder = L"C:\\";
	program_start();
	type(MOUSE, L"4");
	press(window, ID_PLAY);
	check("Start the game asks about unsaved changes, and Cancel stays", answer(IDCANCEL) && IsWindowVisible(window));
	press(window, ID_PLAY);
	check("Yes saves them and closes the window", answer(IDYES) && program_ended());
	/* The window's own start has read 3. The game must read the file itself, and gets no value handed on. */
	check("and starts the game in its own folder, which gets its settings from the file alone",
		has_started("played, mouse unset, in its folder\r\n") && file_is(MOUSE " = 4\r\n"));
	file_put(MOUSE " = 3\r\n");
	program_start();
	press(window, ID_PLAY);
	check("without changes it starts the game and does not ask", program_ended() &&
		has_started("played, mouse unset, in its folder\r\n") && file_is(MOUSE " = 3\r\n"));
	start_folder = NULL;
}

static void test_headset(void)
{
	enum { PLAYER_2 = 2, THIS_PC = 1, MICROPHONE_FILE = 2 };
	static const char before[] = "#" HEADSET " =\r\n" MICROPHONE " = C:\\talk.wav\r\n#" EARPIECE " =\r\n";
	file_put(before);
	program_start();
	check("the headset shows Automatic, headphones Off and the saved microphone file",
		says(HEADSET, L"Automatic") && says(EARPIECE, L"Off") && says(MICROPHONE, L"C:\\talk.wav"));
	save();
	check("saving untouched headset controls preserves the microphone file and defaults", file_is(before));
	SendMessageW(control(HEADSET), CB_SETCURSEL, PLAYER_2, 0);
	SendMessageW(control(MICROPHONE), CB_SETCURSEL, THIS_PC, 0);
	SendMessageW(control(EARPIECE), CB_SETCURSEL, THIS_PC, 0);
	save();
	check("Player 2 displays correctly and saves as 1 with host for both audio devices", says(HEADSET, L"Player 2") &&
		file_is(HEADSET " = 1\r\n" MICROPHONE " = host\r\n" EARPIECE " = host\r\n"));
	SendMessageW(control(MICROPHONE), CB_SETCURSEL, MICROPHONE_FILE, 0);
	save();
	check("the saved microphone file can be selected again after using the PC microphone",
		says(MICROPHONE, L"C:\\talk.wav") &&
		file_is(HEADSET " = 1\r\n" MICROPHONE " = C:\\talk.wav\r\n" EARPIECE " = host\r\n"));
	press(window, ID_CLOSE);
	program_ended();
}

static void test_cards(void)
{
	enum { AUTOMATIC = 0, RADEON = 1, GEFORCE = 2, VOODOO = 3 };
	static const char none[] = "#" CARD " =\r\n", old[] = CARD " = Voodoo\r\n";
	cards_are("Radeon RX 7600|software|GeForce RTX 4070|GeForce RTX 4070");
	file_put(none);
	program_start();
	check("the card list has three entries including Automatic, selected by default",
		card_is(3) && says(CARD, L"Automatic"));
	save();
	check("saving the initial Automatic card selection leaves the file unchanged", file_is(none));
	SendMessageW(control(CARD), CB_SETCURSEL, GEFORCE, 0);
	save();
	check("choosing GeForce RTX 4070 shows and saves its full name",
		file_is(CARD " = GeForce RTX 4070\r\n") && says(CARD, L"GeForce RTX 4070"));
	SendMessageW(control(CARD), CB_SETCURSEL, AUTOMATIC, 0);
	save();
	check("returning to Automatic clears the saved GeForce selection", file_is(none));
	file_put(old);
	window_comes_back();
	check("reloading adds the absent Voodoo card to the list and selects it", card_is(4) && says(CARD, L"Voodoo"));
	SendMessageW(control(CARD), CB_SETCURSEL, RADEON, 0);
	window_comes_back();
	check("returning to the window keeps the unsaved Radeon selection", says(CARD, L"Radeon RX 7600"));
	SendMessageW(control(CARD), CB_SETCURSEL, VOODOO, 0);
	press(window, ID_CLOSE);
	check("reselecting Voodoo allows closing without changing the file", program_ended() && file_is(old));
	program_start();
	check("the saved Voodoo remains selected when the card list arrives on restart",
		card_is(4) && says(CARD, L"Voodoo"));
	press(window, ID_CLOSE);
	check("closing after the card list loads leaves the saved Voodoo unchanged", program_ended() && file_is(old));

	cards_are("crash");
	program_start();
	check("a driver crash leaves the saved Voodoo in a text field", card_is(0) && says(CARD, L"Voodoo"));
	press(window, ID_CLOSE);
	check("closing after a driver crash preserves the saved Voodoo", program_ended() && file_is(old));

	cards_are("hang");
	program_start();
	check("while a driver hangs the two-entry list shows the saved Voodoo", card_is(2) && says(CARD, L"Voodoo"));
	SendMessageW(control(CARD), CB_SETCURSEL, AUTOMATIC, 0);
	check("after a driver timeout the text field keeps the empty Automatic selection", card_is(0) && says(CARD, L""));
	save();
	check("saving Automatic after a driver timeout clears the saved card", file_is(none));
	press(window, ID_CLOSE);
	program_ended();
	program_start();
	press(window, ID_CLOSE);
	check("the window closes while a driver is still hanging", program_ended());
}

/* Check that the window preserves a very long folder name. */
static void test_long(void)
{
	enum { LETTERS = 10000 };
	static char before[LETTERS + 64];
	int length = snprintf(before, sizeof(before), SAVES " = D:\\");
	memset(before + length, 'a', LETTERS);
	memcpy(before + length + LETTERS, "\r\n", 3);
	file_put(before);
	program_start();
	save();
	check("saving preserves all 10,000 letters of a long saves folder name", file_is(before));
	press(window, ID_CLOSE);
	check("closing with a long saves folder path leaves the file unchanged", program_ended() && file_is(before));
}

/* Check the error when a folder occupies the settings file path. */
static void test_unreadable(void)
{
	struct search search = {0, L"Halo2PortSettings", NULL};
	unsigned long status = 0;
	unlink(file_path);
	if (mkdir(file_path, 0777) != 0)
		exit(2);
	program_launch();
	check("an unreadable settings file opens an error dialog", top_window(MESSAGE_BOX_KIND) != NULL);
	EnumWindows(look_at_top, (intptr_t)&search);
	check("an unreadable settings file leaves no visible settings window", !search.found);
	answer(IDOK);
	program_ended();
	check("the program exits with status 1 after the unreadable file error",
		GetExitCodeProcess(program.process, &status) && status == 1);
	rmdir(file_path);
}

/* Test reading and saving settings.txt in "drives" beside PROGRAM_NAME when no setting overrides it.
   Fail without touching an existing "drives" folder because it may belong to a player. */
static void test_beside(const char *program_name)
{
	static char folder[1300], beside[1340];
	const char *usual = file_path;
	beside_program(program_name, "drives", folder);
	snprintf(beside, sizeof(beside), "%s\\settings.txt", folder);
	if (mkdir(folder, 0777) != 0)
	{
		check("the test can create its own drives folder beside the program", 0);
		return;
	}
	unsetenv("HALO2_PORT_SETTINGS_FILE");
	unsetenv("HALO2_PORT_ROOT");
	file_path = beside;
	file_put("#" MOUSE " = 1\r\n");
	program_start();
	type(MOUSE, L"7");
	save();
	check("saving updates the settings in the drives folder beside the program", file_is(MOUSE " = 7\r\n"));
	press(window, ID_CLOSE);
	program_ended();
	unlink(beside);
	rmdir(folder);
	file_path = usual;
	setenv("HALO2_PORT_SETTINGS_FILE", file_path, 1);
}

int main(int argc, char **argv)
{
	if (argc == 1)
		return stand_in_game();
	if (argc != 3 || MultiByteToWideChar(CP_ACP, 0, argv[1], -1, program_path, 1024) <= 0)
		return 2;
	file_path = argv[2];
	setenv("HALO2_PORT_SETTINGS_FILE", file_path, 1);
	beside_program(argv[1], "started.txt", started_path);
	unlink(started_path);
	setenv(STARTED, started_path, 1);
	cards_are("software");
	test_first_start();
	test_values();
	test_edited_beside();
	test_refused();
	test_close();
	test_key();
	test_keys();
	test_key_focus();
	test_key_reload();
	test_full_map();
	test_long_list();
	test_version(argv[1]);
	test_update();
	test_play();
	test_headset();
	test_cards();
	test_long();
	test_unreadable();
	test_beside(argv[1]);
	unlink(file_path);
	printf("the settings window: %d checks, %d failed\n", checks, failed);
	return failed != 0;
}

#endif
