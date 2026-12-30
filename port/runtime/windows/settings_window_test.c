/* port/runtime/windows/settings_window_test.c: a made-up player at halo2-settings.exe. settings_window_test.py builds both
   and starts this one under Wine:

       settings_window_test.exe PROGRAM FILE

   Begin at main, which runs the test_ functions. Each starts PROGRAM afresh. Most use file_put to set up FILE,
   control to find a setting, save to write the changes and file_is to check the result.

   Each check prints PASS or FAIL. Exit status 0 means all passed, 1 means a check or save failed and 2 means bad
   arguments or trouble preparing the test file, starting the program or opening its window. */

#ifdef _WIN32

#include "new_process.h"
#include "settings_change.c"
#include "settings_pages.c"
#include "settings_window_calls.h"

enum { ID_PAGES = 100, ID_SAVE = IDOK, ID_CLOSE = IDCANCEL, ID_FIELD = 1000, ID_BROWSE = 2000 }; /* settings_window.c */
enum { WM_SETTEXT = 0xc, WM_GETTEXT = 0xd, LB_GETCOUNT = 0x18b, CLICK = 0xf5 /* BM_CLICK */, STILL_RUNS = 259 };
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

static int is_kind(void *candidate, const wide *kind)
{
	wide name[64];
	size_t i;
	if (GetClassNameW(candidate, name, 64) <= 0)
		return 0;
	for (i = 0; name[i] && name[i] == kind[i]; i++)
		;
	return name[i] == kind[i];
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

/* Wait up to WAIT_MS for a visible top-level window of class KIND belonging to PROGRAM.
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
	if (!CreateProcessW(program_path, NULL, NULL, NULL, 0, 0, NULL, NULL, &start, &program))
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
	SendMessageW(window, WM_USER, 0, 0); /* (it answers when it has made its pages) */
}

/* Set the cards for the next start (pc_check_stand_ins.c). Separate names with | and use "software" for a CPU driver.
   "crash" or "hang" alone makes the driver do just that. */
static void cards_are(const char *cards)
{
	setenv("PORT_PC_CHECK_CARD", cards, 1);
}

/* Wait up to WAIT_MS for the program to exit on its own. Return 1 only for exit status 0. */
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
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
}

static void press(void *parent, int id)
{
	PostMessageW(parent, WM_COMMAND, (uintptr_t)id, (intptr_t)child(parent, id));
}

/* answers the question or the message that the program shows; 0 where none comes, or where it stays */
static int answer(int id)
{
	void *box = top_window(MESSAGE_BOX_KIND);
	int waited;
	if (!box)
		return 0;
	if (id == IDOK && !child(box, IDOK))
		id = IDCANCEL; /* Windows's number for the button of a message that has only OK; Wine's is IDOK */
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

/* Return the control for setting NAME or NULL if missing. Controls are numbered in page order. */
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
	size_t i;
	SendMessageW(control(name), WM_GETTEXT, 512, (intptr_t)now);
	for (i = 0; now[i] && now[i] == text[i]; i++)
		;
	return now[i] == text[i];
}

/* Return 1 once the card list has COUNT entries. COUNT 0 asks for a text field instead.
   Return 0 if the expected control has not appeared after WAIT_MS. */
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
		SendMessageW(control(FULL), BM_GETCHECK, 0, 0) == 1 && says(MOUSE, L"2.5") &&
		SendMessageW(control(FIT), CB_GETCURSEL, 0, 0) == WHOLE_STEPS && says(CARD, L"") && says(SAVES, L"D:\\Spiele \x00e9"));
	save();
	check("saving unchanged controls preserves the original file", file_is(before));
	SendMessageW(control(FULL), BM_SETCHECK, 0, 0);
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

/* the player has the file in an editor too */
static void test_edited_beside(void)
{
	file_put("#" FULL " = 0\r\n#" MOUSE " = 1\r\n#" CARD " =\r\n");
	program_start();
	card_is(0);
	SendMessageW(control(FULL), BM_SETCHECK, 1, 0);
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
	SendMessageW(control(FULL), BM_SETCHECK, 1, 0);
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

/* Post a press and release to the key button, using the virtual key and scan code Windows sends. */
static void key(struct key_codes codes, intptr_t more)
{
	enum { KEY_DOWN = 0x100, KEY_UP = 0x101, UP = (int)0xc0000000 };
	const intptr_t place = 1 | (intptr_t)codes.scan << 16 | more;
	PostMessageW(control(KEY), KEY_DOWN, (uintptr_t)codes.virtual_key, place);
	PostMessageW(control(KEY), KEY_UP, (uintptr_t)codes.virtual_key, place | UP);
}

/* Wait up to KEY_WAIT_MS and return 1 if the button for NAME comes to show TEXT. */
static int comes_to_say(const char *name, const wide *text)
{
	int waited;
	for (waited = 0; waited < KEY_WAIT_MS; waited += LOOK_EVERY_MS)
	{
		if (says(name, text))
			return 1;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

/* Wait up to KEY_WAIT_MS and return 1 if the button for NAME stops showing TEXT. */
static int goes_from(const char *name, const wide *text)
{
	int waited;
	for (waited = 0; waited < KEY_WAIT_MS; waited += LOOK_EVERY_MS)
	{
		if (!says(name, text))
			return 1;
		port_writing_pause(LOOK_EVERY_MS);
	}
	return 0;
}

static void test_key(void)
{
	static const wide waits[] = L"Press a key (Esc to cancel)";
	enum { EXTENDED = 1 << 24, HELD = 1 << 30 };
	static const struct key_codes escape = {0x1b, 1}, enter = {0x0d, 0x1c}, left_windows = {0x5b, 0x5b};
	static const struct key_codes f10 = {0x79, 0x44}, page_down = {0x22, 0x51}, f11 = {0x7a, 0x57};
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
	key(escape, 0);
	check("Escape cancels the key prompt and restores F11", comes_to_say(KEY, L"F11"));
	save();
	check("saving after Escape leaves the key setting unchanged", file_is(before));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(enter, HELD);
	key(left_windows, EXTENDED);
	check("a held Enter and the left Windows key leave the key prompt open", says(KEY, waits));
	key(f10, 0);
	check("pressing F10 changes the fullscreen key button to F10", comes_to_say(KEY, L"F10"));
	save();
	check("saving F10 writes f10 as the fullscreen key", file_is(KEY " = f10\r\n"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(page_down, EXTENDED);
	/* A sent Save could overtake the posted key. Wait for the prompt to change since Windows supplies the label. */
	went = goes_from(KEY, waits);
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
	key(f11, 0);
	check("pressing F11 restores the default key on the button", comes_to_say(KEY, L"F11"));
	save();
	check("saving the default F11 comments out the fullscreen key", file_is(before));
	file_put(KEY " = banana\r\n");
	window_comes_back();
	check("the key button shows the unrecognized name banana from the file", says(KEY, L"banana"));
	press(window, ID_CLOSE);
	program_ended();
}

/* a page of keys: the numbers are settings_key_page.h's */
enum { PILL = 4000, MENU_PILL = 5000, ROW = 20, ADD = 16, RESET = 17, JUMP = 5 * ROW, RELOAD = 9 * ROW, UNDO = 102,
	RESET_ALL = 103 };

static int pill_is(int id, const wide *text)
{
	int waited;
	for (waited = 0; waited < 5000; waited += 20)
	{
		wide now[64] = {0};
		void *pill = child(window, id);
		size_t i;
		if (!text && (!pill || !IsWindowVisible(pill)))
			return 1;
		if (text && pill && IsWindowVisible(pill))
		{
			SendMessageW(pill, WM_GETTEXT, 64, (intptr_t)now);
			for (i = 0; now[i] && now[i] == text[i]; i++)
				;
			if (now[i] == text[i])
				return 1;
		}
		port_writing_pause(20);
	}
	return 0;
}

/* a click of the mouse's left button, on the cross at the right end or at the left end */
static void pill_click(int id, int cross)
{
	enum { DOWN = 0x201, UP = 0x202 };
	void *pill = child(window, id);
	struct box box;
	intptr_t place;
	GetClientRect(pill, &box);
	place = (box.bottom / 2) << 16 | (cross ? box.right - 8 : 8);
	PostMessageW(pill, DOWN, 1, place);
	PostMessageW(pill, UP, 0, place);
}

static void pill_key(int id, int virtual_key, unsigned scan)
{
	PostMessageW(child(window, id), 0x100, (uintptr_t)virtual_key, 1 | (intptr_t)scan << 16);
}

static void test_keys(void)
{
	static const char before[] = "#" KEYS " =\r\n#" MENU_KEYS " =\r\n";
	wide enter[64] = {0}; /* as the keyboard's layout calls it: Enter, ENTER, Return... */
	GetKeyNameTextW(0x1c << 16, enter, 64);
	file_put(before);
	program_start();
	SendMessageW(child(window, ID_PAGES), LB_SETCURSEL, 5, 0);
	PostMessageW(window, WM_COMMAND, ID_PAGES | LBN_SELCHANGE << 16, (intptr_t)child(window, ID_PAGES));
	check("a page shows the usual keys", *enter && pill_is(PILL + JUMP + 1, enter));
	check("and has nothing to reset or undo", pill_is(PILL + JUMP + RESET, NULL) && pill_is(UNDO, NULL));
	save();
	check("nor to save", file_is(before));
	pill_click(PILL + JUMP + 1, 1);
	check("a click on a key's cross removes that key alone", pill_is(PILL + JUMP + 1, NULL) &&
		pill_is(PILL + JUMP + RESET, L"Reset: Jump"));
	save();
	check("and the list says what is left", file_is(KEYS " = a:space\r\n#" MENU_KEYS " =\r\n"));
	pill_click(PILL + JUMP + ADD, 0);
	check("+ waits for a key", pill_is(PILL + JUMP + 1, L"Press a key..."));
	pill_key(PILL + JUMP + 1, 0x7a, 0x57);
	port_writing_pause(200);
	check("which the key for full screen cannot be", pill_is(PILL + JUMP + 1, L"Press a key..."));
	pill_key(PILL + JUMP + 1, 'R', 0x13);
	check("a key comes from the row that had it", pill_is(PILL + JUMP + 1, L"R") && pill_is(PILL + RELOAD + 1, NULL));
	pill_click(PILL + JUMP, 0);
	check("a click on a key waits for another", pill_is(PILL + JUMP, L"Press a key..."));
	pill_click(PILL + JUMP, 1);
	port_writing_pause(200);
	check("until a click on the cross", !pill_is(PILL + JUMP, L"Press a key...") && pill_is(PILL + JUMP + 1, L"R"));
	pill_click(PILL + JUMP, 0);
	pill_is(PILL + JUMP, L"Press a key...");
	pill_click(PILL + JUMP, 0);
	check("a second click is the mouse's left button", pill_is(PILL + JUMP, L"Left mouse"));
	pill_click(PILL + JUMP + 1, 0);
	pill_is(PILL + JUMP + 1, L"Press a key...");
	PostMessageW(child(window, PILL + JUMP + 1), WM_MOUSEWHEEL, (uintptr_t)120 << 16, 0);
	check("and a turn of the wheel is one too", pill_is(PILL + JUMP + 1, L"Wheel up"));
	save();
	/* (R went from its row to this one, and is no key now) */
	check("saved with the game's names", file_is(KEYS " = x:e, a:mouseleft, a:wheelup\r\n#" MENU_KEYS " =\r\n"));
	press(window, UNDO);
	check("Undo takes back the last change", pill_is(PILL + JUMP + 1, L"R"));
	pill_key(PILL + JUMP + 1, 0x2e, 0x53);
	check("the Delete key removes a key", pill_is(PILL + JUMP + 1, NULL));
	pill_click(PILL + JUMP, 1);
	check("without the last there is none", pill_is(PILL + JUMP + 18, L"No key"));
	press(GetParent(child(window, PILL + JUMP)), PILL + JUMP + RESET);
	check("a row is reset by itself", pill_is(PILL + JUMP + RESET, NULL) && pill_is(PILL + JUMP + 18, NULL));
	press(window, RESET_ALL);
	port_writing_pause(200);
	save();
	check("and all of them together", file_is("#" KEYS " =\r\n#" MENU_KEYS " =\r\n"));
	file_put(KEYS " = a:f\r\n" MENU_KEYS " = b:f\r\n");
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
	check("a list from an editor shows", pill_is(PILL + JUMP, L"F") && pill_is(UNDO, NULL));
	SendMessageW(child(window, ID_PAGES), LB_SETCURSEL, 6, 0);
	PostMessageW(window, WM_COMMAND, ID_PAGES | LBN_SELCHANGE << 16, (intptr_t)child(window, ID_PAGES));
	check("and that of the menus", pill_is(MENU_PILL + ROW, L"F") && pill_is(PILL + JUMP, NULL));
	press(window, ID_CLOSE);
	check("without a change", program_ended());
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

/* a text longer than any that a player would type */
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

/* a folder where the file should be */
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

/* A folder "drives" beside the program has the game's saves and settings. This one is the test's own: where there is one
   already it may be a player's, and stays as it is. */
static void test_beside(const char *program_name)
{
	static char folder[1200], beside[1240];
	const char *usual = file_path;
	size_t end = strlen(program_name);
	while (end && program_name[end - 1] != '\\' && program_name[end - 1] != '/')
		end--;
	snprintf(folder, sizeof(folder), "%.*sdrives", (int)end, program_name);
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
	if (argc != 3 || MultiByteToWideChar(0, 0, argv[1], -1, program_path, 1024) <= 0)
		return 2;
	file_path = argv[2];
	setenv("HALO2_PORT_SETTINGS_FILE", file_path, 1);
	cards_are("software");
	test_first_start();
	test_values();
	test_edited_beside();
	test_refused();
	test_close();
	test_key();
	test_keys();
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
