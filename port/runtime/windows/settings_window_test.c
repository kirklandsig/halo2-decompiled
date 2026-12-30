/* port/runtime/windows/settings_window_test.c: a made-up player at halo2-settings.exe. settings_window_test.py builds both
   and starts this one under Wine:

       settings_window_test.exe PROGRAM FILE

   It starts PROGRAM with FILE as the player's settings, finds the window's controls by their numbers, uses them as a
   player does and reads FILE after each step. */

#ifdef _WIN32

#include "settings_change.c"
#include "settings_pages.c"
#include "settings_window_calls.h"

enum { ID_PAGES = 100, ID_SAVE = IDOK, ID_CLOSE = IDCANCEL, ID_FIELD = 1000 }; /* settings_window.c */
enum { WM_SETTEXT = 0xc, WM_GETTEXT = 0xd, LB_GETCOUNT = 0x18b, CLICK = 0xf5 /* BM_CLICK */, STILL_RUNS = 259, WAIT_MS = 60000 };

struct start { unsigned long size; void *unused[3]; unsigned long numbers[8]; unsigned short show, more; void *rest[4]; };
struct started { void *process, *thread; unsigned long process_id, thread_id; };

__declspec(dllimport) int __stdcall CreateProcessW(const wide *program, wide *line, void *a, void *b, int inherit,
	unsigned long flags, void *environment, const wide *folder, const struct start *start, struct started *started);
__declspec(dllimport) int __stdcall GetExitCodeProcess(void *process, unsigned long *status);
__declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned status);
__declspec(dllimport) int __stdcall EnumChildWindows(void *parent, int (__stdcall *each)(void *window, intptr_t data),
	intptr_t data);
__declspec(dllimport) int __stdcall EnumWindows(int (__stdcall *each)(void *window, intptr_t data), intptr_t data);
__declspec(dllimport) unsigned long __stdcall GetWindowThreadProcessId(void *window, unsigned long *process);
__declspec(dllimport) int __stdcall GetClassNameW(void *window, wide *name, int size);
__declspec(dllimport) int __stdcall IsWindowVisible(void *window);
__declspec(dllimport) intptr_t __stdcall SendMessageTimeoutW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam,
	unsigned flags, unsigned milliseconds, uintptr_t *result);
__declspec(dllimport) int __stdcall PostMessageW(void *window, unsigned message, uintptr_t wparam, intptr_t lparam);

static int checks, failed;
static const char *file_path;
static wide program_path[1024];
static struct started program;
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

/* a window of the program's own of this kind, when it has come; or NULL */
static void *top_window(const wide *kind)
{
	int waited;
	for (waited = 0; waited < WAIT_MS; waited += 20)
	{
		struct search search = {0, kind, NULL};
		unsigned long status = 0;
		EnumWindows(look_at_top, (intptr_t)&search);
		if (search.found)
			return search.found;
		if (!GetExitCodeProcess(program.process, &status) || status != STILL_RUNS)
			return NULL;
		port_writing_pause(20);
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
	struct start start;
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

/* the PC's cards for the next start, as pc_check_stand_ins.c gives them */
static void cards_are(const char *cards)
{
	setenv("PORT_PC_CHECK_CARD", cards, 1);
}

/* whether it has ended by itself with status 0 */
static int program_ended(void)
{
	unsigned long status = STILL_RUNS;
	int waited;
	for (waited = 0; waited < WAIT_MS && GetExitCodeProcess(program.process, &status) && status == STILL_RUNS; waited += 20)
		port_writing_pause(20);
	return status == 0;
}

static void press(void *parent, int id)
{
	PostMessageW(parent, WM_COMMAND, (uintptr_t)id, (intptr_t)child(parent, id));
}

/* answers the question or the message that the program shows; 0 where none comes, or where it stays */
static int answer(int id)
{
	void *box = top_window(L"#32770");
	int waited;
	if (!box)
		return 0;
	if (id == IDOK && !child(box, IDOK))
		id = IDCANCEL; /* Windows's number for the button of a message that has only OK; Wine's is IDOK */
	press(box, id);
	for (waited = 0; waited < WAIT_MS && IsWindowVisible(box); waited += 20)
		port_writing_pause(20);
	return !IsWindowVisible(box);
}

/* saves where no message may come: one would keep this program waiting */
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

/* The controls have their numbers in the order of the pages. */
static void *control(const char *name)
{
	size_t count, i, k;
	int number = 0;
	const struct port_page *pages = port_settings_pages(&count);
	for (i = 0; i < count; i++)
		for (k = 0; k < pages[i].count; k++, number++)
			if (strcmp(pages[i].settings[k].name, name) == 0)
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

/* waits until the graphics card's control is the field to type into, or a list with COUNT lines */
static int card_is(intptr_t count)
{
	int waited;
	for (waited = 0; waited < WAIT_MS; waited += 20)
	{
		void *now = control("HALO2_PORT_VULKAN_DEVICE");
		if (count ? now && is_kind(now, L"ComboBox") && SendMessageW(now, CB_GETCOUNT, 0, 0) == count :
			now && is_kind(now, L"Edit"))
			return 1;
		port_writing_pause(20);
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
	check("a first start makes the file as the game does", file && strstr(file->text.data, "\r\n#" MOUSE " = 1\r\n") &&
		port_settings_find(file, MOUSE, &value) == PORT_FOUND_NONE);
	port_settings_close(file);
	check("the list has every page", SendMessageW(child(window, ID_PAGES), LB_GETCOUNT, 0, 0) == (intptr_t)count);
	for (i = 0; i < count; i++)
		for (k = 0; k < pages[i].count; k++)
			if (!control(pages[i].settings[k].name))
				missing++;
	check("every setting has its control", !missing);
	press(window, ID_CLOSE);
	check("without a change it closes and asks nothing", program_ended());
}

static void test_values(void)
{
	static const char before[] = "# mine\r\n" FULL " = 1\r\n" MOUSE " = 2.5\r\n" FIT " = whole\r\n#" CARD " =\r\n" SAVES
		" = D:\\Spiele \xc3\xa9\r\n";
	file_put(before);
	program_start();
	check("on a PC without a graphics card its name is typed", card_is(0));
	check("the controls show the file's values", SendMessageW(control(FULL), BM_GETCHECK, 0, 0) == 1 && says(MOUSE, L"2.5") &&
		SendMessageW(control(FIT), CB_GETCURSEL, 0, 0) == 1 && says(CARD, L"") && says(SAVES, L"D:\\Spiele \x00e9"));
	save();
	check("saving without a change leaves the file as it is", file_is(before));
	SendMessageW(control(FULL), BM_SETCHECK, 0, 0);
	SendMessageW(control(FIT), CB_SETCURSEL, 2, 0);
	type(MOUSE, L"");
	type(CARD, L"Arc \x20ac");
	save();
	check("a check, a choice, a text and one taken back are saved, and nothing else changes", file_is("# mine\r\n#" FULL " = 0\r\n#"
		MOUSE " = 1\r\n" FIT " = stretch\r\n" CARD " = Arc \xe2\x82\xac\r\n" SAVES " = D:\\Spiele \xc3\xa9\r\n"));
	SendMessageW(control(FIT), CB_SETCURSEL, 0, 0);
	save();
	check("the usual choice is no value of the player's", file_is("# mine\r\n#" FULL " = 0\r\n#" MOUSE " = 1\r\n#" FIT
		" = any\r\n" CARD " = Arc \xe2\x82\xac\r\n" SAVES " = D:\\Spiele \xc3\xa9\r\n"));
	press(window, ID_CLOSE);
	check("what is saved is no change any more", program_ended());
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
	check("a change made in an editor and one made in the window are both there", file_is("# from the editor\r\n" FULL
		" = 1\r\n" MOUSE " = 3\r\n#" CARD " =\r\n"));
	check("and the window shows the editor's", says(MOUSE, L"3"));
	type(CARD, L"Arc");
	file_put(FULL " = 1\r\n" MOUSE " = 4\r\n" CARD " = Radeon\r\n");
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
	check("when the window comes back it shows what the editor has saved", says(MOUSE, L"4"));
	check("but keeps what is changed in it and not saved", says(CARD, L"Arc"));
	save();
	check("which counts when it is saved last", file_is(FULL " = 1\r\n" MOUSE " = 4\r\n" CARD " = Arc\r\n"));
	unlink(file_path);
	type(MOUSE, L"5");
	save();
	{
		int e;
		const char *value;
		struct port_settings_file *file = port_settings_open(file_path, &e);
		check("a file that was deleted is made anew, with the change", file &&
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
	check("a line that the game cannot use shows as it is", says(MOUSE, L"fast") && says(FIT, L"wide"));
	SendMessageW(control(FULL), BM_SETCHECK, 1, 0);
	type(MOUSE, L"200");
	press(window, ID_SAVE);
	check("a value the game does not take brings a message", answer(IDOK));
	check("and nothing is saved, the good change neither", file_is(before));
	type(MOUSE, L"20");
	save();
	check("mended, both are", file_is(FULL " = 1\r\n" MOUSE " = 20\r\n" FIT " = wide\r\n"));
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
	check("a change that is not saved brings a question", answer(IDCANCEL));
	check("Cancel stays, and the file is as it was", IsWindowVisible(window) && says(MOUSE, L"2") && file_is(before));
	press(window, ID_CLOSE);
	check("No closes without saving", answer(IDNO) && program_ended() && file_is(before));
	program_start();
	type(MOUSE, L"2");
	press(window, ID_CLOSE);
	check("Yes saves and closes", answer(IDYES) && program_ended() && file_is(MOUSE " = 2\r\n"));
	program_start();
	type(MOUSE, L"-1");
	press(window, ID_CLOSE);
	check("Yes with a value the game does not take stays", answer(IDYES) && answer(IDOK) && IsWindowVisible(window) &&
		file_is(MOUSE " = 2\r\n"));
	press(window, ID_CLOSE);
	answer(IDNO);
	program_ended();
}

/* a key's messages, as Windows sends them to the control that has the keys */
static void key(int virtual_key, unsigned scan, intptr_t more)
{
	enum { KEY_DOWN = 0x100, KEY_UP = 0x101, UP = (int)0xc0000000 };
	const intptr_t place = 1 | (intptr_t)scan << 16 | more;
	PostMessageW(control(KEY), KEY_DOWN, (uintptr_t)virtual_key, place);
	PostMessageW(control(KEY), KEY_UP, (uintptr_t)virtual_key, place | UP);
}

/* whether the button comes to say TEXT */
static int comes_to_say(const char *name, const wide *text)
{
	int waited;
	for (waited = 0; waited < 5000; waited += 20)
	{
		if (says(name, text))
			return 1;
		port_writing_pause(20);
	}
	return 0;
}

/* whether the button comes to say something else than TEXT */
static int goes_from(const char *name, const wide *text)
{
	int waited;
	for (waited = 0; waited < 5000; waited += 20)
	{
		if (!says(name, text))
			return 1;
		port_writing_pause(20);
	}
	return 0;
}

static void test_key(void)
{
	static const wide waits[] = L"Press a key (Esc to cancel)";
	enum { EXTENDED = 1 << 24, HELD = 1 << 30 };
	int none, went;
	static const char before[] = "#" KEY " = f11\r\n";
	void *page;
	file_put(before);
	program_start();
	page = GetParent(control(KEY));
	none = GetDlgCtrlID(control(KEY)) + 1000; /* ID_BROWSE, settings_window.c */
	check("the key's button shows the usual key", says(KEY, L"F11"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	check("a click waits for a key", says(KEY, waits));
	key(0x1b, 1, 0);
	check("Escape stops it", comes_to_say(KEY, L"F11"));
	save();
	check("and changes nothing", file_is(before));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(0x0d, 0x1c, HELD);
	key(0x5b, 0x5b, EXTENDED);
	check("a key still held and the Windows key are not taken", says(KEY, waits));
	key(0x79, 0x44, 0);
	check("the key that is pressed is shown", comes_to_say(KEY, L"F10"));
	save();
	check("and saved with the game's name", file_is(KEY " = f10\r\n"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(0x22, 0x51, EXTENDED);
	/* (the keys are posted, and save would overtake them. The button's words for this one are Windows's own) */
	went = goes_from(KEY, waits);
	save();
	check("so is one with a place of its own", went && file_is(KEY " = pagedown\r\n"));
	SendMessageW(child(page, none), CLICK, 0, 0);
	check("there can be none", says(KEY, L"No key"));
	save();
	check("which the file says too", file_is(KEY " = none\r\n"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	SendMessageW(control(KEY), CLICK, 0, 0);
	check("a second click stops the waiting", says(KEY, L"No key"));
	SendMessageW(control(KEY), CLICK, 0, 0);
	key(0x7a, 0x57, 0);
	check("the usual key again", comes_to_say(KEY, L"F11"));
	save();
	check("is no value of the player's", file_is(before));
	file_put(KEY " = banana\r\n");
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
	check("what is no key shows as it is", says(KEY, L"banana"));
	press(window, ID_CLOSE);
	program_ended();
}

static void test_headset(void)
{
	static const char before[] = "#" HEADSET " =\r\n" MICROPHONE " = C:\\talk.wav\r\n#" EARPIECE " =\r\n";
	file_put(before);
	program_start();
	check("a headset is off or this PC's, and a file of sound stays", says(HEADSET, L"Automatic") && says(EARPIECE, L"Off") &&
		says(MICROPHONE, L"C:\\talk.wav"));
	save();
	check("without a change", file_is(before));
	SendMessageW(control(HEADSET), CB_SETCURSEL, 2, 0);
	SendMessageW(control(MICROPHONE), CB_SETCURSEL, 1, 0);
	SendMessageW(control(EARPIECE), CB_SETCURSEL, 1, 0);
	save();
	check("chosen, all three are saved as the game reads them", says(HEADSET, L"Player 2") &&
		file_is(HEADSET " = 1\r\n" MICROPHONE " = host\r\n" EARPIECE " = host\r\n"));
	SendMessageW(control(MICROPHONE), CB_SETCURSEL, 2, 0);
	save();
	check("the file of sound can be had back after that", says(MICROPHONE, L"C:\\talk.wav") &&
		file_is(HEADSET " = 1\r\n" MICROPHONE " = C:\\talk.wav\r\n" EARPIECE " = host\r\n"));
	press(window, ID_CLOSE);
	program_ended();
}

static void test_cards(void)
{
	static const char none[] = "#" CARD " =\r\n", old[] = CARD " = Voodoo\r\n";
	cards_are("Radeon RX 7600|software|GeForce RTX 4070|GeForce RTX 4070");
	file_put(none);
	program_start();
	check("the list has the PC's cards, each once, and none is chosen", card_is(3) && says(CARD, L"Automatic"));
	save();
	check("which is no change", file_is(none));
	SendMessageW(control(CARD), CB_SETCURSEL, 2, 0);
	save();
	check("a chosen card is saved by its name", file_is(CARD " = GeForce RTX 4070\r\n") && says(CARD, L"GeForce RTX 4070"));
	SendMessageW(control(CARD), CB_SETCURSEL, 0, 0);
	save();
	check("and taken back", file_is(none));
	file_put(old);
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
	check("a card of the file's that the PC has not is in the list too", card_is(4) && says(CARD, L"Voodoo"));
	SendMessageW(control(CARD), CB_SETCURSEL, 1, 0);
	SendMessageW(window, WM_ACTIVATE, 0, 0);
	SendMessageW(window, WM_ACTIVATE, 1, 0);
	check("another one chosen stays chosen when the window comes back", says(CARD, L"Radeon RX 7600"));
	SendMessageW(control(CARD), CB_SETCURSEL, 3, 0);
	press(window, ID_CLOSE);
	check("and the old one can be had back", program_ended() && file_is(old));
	program_start();
	check("it is still chosen when the names have come", card_is(4) && says(CARD, L"Voodoo"));
	press(window, ID_CLOSE);
	check("without a change", program_ended() && file_is(old));

	cards_are("crash");
	program_start();
	check("a driver that crashes leaves the window, with a field to type into", card_is(0) && says(CARD, L"Voodoo"));
	press(window, ID_CLOSE);
	check("and nothing is changed", program_ended() && file_is(old));

	cards_are("hang");
	program_start();
	check("a driver that never answers leaves the list with what the file has", card_is(2) && says(CARD, L"Voodoo"));
	SendMessageW(control(CARD), CB_SETCURSEL, 0, 0);
	check("until its time is over; then the name is typed, and a choice made before stays", card_is(0) && says(CARD, L""));
	save();
	check("and can be saved", file_is(none));
	press(window, ID_CLOSE);
	program_ended();
	program_start();
	press(window, ID_CLOSE);
	check("the window can close while a driver does not answer", program_ended());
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
	check("a long text is no change", file_is(before));
	press(window, ID_CLOSE);
	check("and closing asks nothing", program_ended() && file_is(before));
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
	check("a file that cannot be read brings a message", top_window(L"#32770") != NULL);
	EnumWindows(look_at_top, (intptr_t)&search);
	check("and no window behind it", !search.found);
	answer(IDOK);
	program_ended();
	check("then the program ends", GetExitCodeProcess(program.process, &status) && status == 1);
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
		check("the test can make a folder \"drives\" beside the program", 0);
		return;
	}
	unsetenv("HALO2_PORT_SETTINGS_FILE");
	unsetenv("HALO2_PORT_ROOT");
	file_path = beside;
	file_put("#" MOUSE " = 1\r\n");
	program_start();
	type(MOUSE, L"7");
	save();
	check("with a folder \"drives\" beside the program its settings are the ones", file_is(MOUSE " = 7\r\n"));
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
