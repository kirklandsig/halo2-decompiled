/* This part of host_layer_test.c checks Windows paths, reads at a file offset,
   thread IDs, the end of a joined thread, clocks for threads created detached,
   and the system's own message window.

   Only Windows builds include this file. Start at test_wide_names for paths.
   test_files calls test_host_read_at for reads. For threads, main calls
   test_thread_ids, test_joined_threads and test_no_clock_without_thread in order.
   In builds without PORT_STRICT_SYSTEM, main runs only test_message when
   HALO2_PORT_TEST_MODE is set to "message". */

#include "../host_windows_calls.h"
/* a thread by its id, and a look at whether it has ended (a wait of no
   time), for the check of pthread_join */
#define SYNCHRONIZE 0x00100000ul
__declspec(dllimport) void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
__declspec(dllimport) long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable,
	const long long *timeout);
/* Get the current thread's ID from its handle. The test compares this
   value with the ID that port_host_thread_id gets from GetCurrentThreadId. */
__declspec(dllimport) void *__stdcall GetCurrentThread(void);
__declspec(dllimport) unsigned long __stdcall GetThreadId(void *thread);

/* the form a path is given to the system in: narrow text of the result, or
   "" for a refusal */
static const char *wide_form(const char *path)
{
	static unsigned short wide[PORT_HOST_WIDE_SIZE];
	static char text[PORT_HOST_WIDE_SIZE];
	int i = 0;
	text[0] = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) == 0)
		do
			text[i] = (char)wide[i];
		while (wide[i++]);
	return text;
}

/* Returns true if a path of 239 characters that begins with START goes to the system as it is, and one of 240 in the longer
   form (PORT_PLAIN_PATH in host_windows_names.c). That form has LONGER in the place of the first SKIPPED characters. */
static int turns_long_at_240(const char *start, const char *longer, size_t skipped)
{
	static char path[300], want[320];
	int plain;
	memset(path, 'p', sizeof(path));
	memcpy(path, start, strlen(start));
	path[239] = 0;
	plain = strcmp(wide_form(path), path) == 0;
	path[239] = 'p';
	path[240] = 0;
	snprintf(want, sizeof(want), "%s%s", longer, path + skipped);
	return plain && strcmp(wide_form(path), want) == 0;
}

static int has_long_path_prefix(const char *form)
{
	static const char prefix[] = "\\\\?\\";
	return strncmp(form, prefix, sizeof(prefix) - 1) == 0;
}

static void test_wide_names(void)
{
	enum { UTF_8 = 65001 };
	static const struct { const char *path, *form; } forms[] = {
		/* nothing special: as it is, with the system's own separator */
		{"C:/games/drives/d/maps", "C:\\games\\drives\\d\\maps"}, {"C:\\a b\\..\\c.txt", "C:\\a b\\..\\c.txt"},
		{"//server/share/a", "\\\\server\\share\\a"}, {"\\\\server\\share\\a&b (1) 5%\\maps", "\\\\server\\share\\a&b (1) 5%\\maps"},
		{"C:/", "C:\\"}, {"C:", "C:"}, {"", ""},
		{"C:/console/com10/com/auxiliary/nul_", "C:\\console\\com10\\com\\auxiliary\\nul_"}, {"C:/a/./../b", "C:\\a\\.\\..\\b"},
		/* a name alone may be the device itself */
		{"NUL", "NUL"}, {"nul", "nul"},
		/* a special name: the longer form, put in order */
		{"C:/x/aux/y.bin", "\\\\?\\C:\\x\\aux\\y.bin"}, {"c:\\x\\\\.\\y/../NUL.map", "\\\\?\\c:\\x\\NUL.map"},
		{"C:/../../con", "\\\\?\\C:\\con"}, {"C:/lpt9 .x", "\\\\?\\C:\\lpt9 .x"}, {"C:/dot./x/", "\\\\?\\C:\\dot.\\x"},
		{"C:/aux/..", "\\\\?\\C:\\"}, {"C:/end /x", "\\\\?\\C:\\end \\x"}, {"C:/ConOut$", "\\\\?\\C:\\ConOut$"},
		{"//server/share/a/../../../com1", "\\\\?\\UNC\\server\\share\\com1"},
		/* the longer form given already, by a program that starts this one */
		{"\\\\?\\C:\\aux\\x", "\\\\?\\C:\\aux\\x"}, {"\\\\?\\C:/games/drives/d/maps", "\\\\?\\C:\\games\\drives\\d\\maps"},
		{"//?/C:/games/maps", "\\\\?\\C:\\games\\maps"}};
	static const char ending[] = "\\here\\aux\\x";
	static char path[1200];
	unsigned int (__stdcall *code_page)(void);
	size_t i, right = 0;
	for (i = 0; i < sizeof(forms) / sizeof(forms[0]); i++)
	{
		if (strcmp(wide_form(forms[i].path), forms[i].form) == 0)
			right++;
		else
			printf("NOTE port_host_wide_name(%s) gave %s, not %s\n", forms[i].path, wide_form(forms[i].path), forms[i].form);
	}
	TEST_CHECK("port_host_wide_name", "gives each path the form the system needs (23 paths)",
		right == sizeof(forms) / sizeof(forms[0]) && right == 23);
	/* UTF-8 encodes the superscript digits with two bytes each. */
	TEST_CHECK("port_host_wide_name", "COM and LPT take superscript 1, 2 and 3 as device digits, but not zero",
		has_long_path_prefix(wide_form("C:/COM\xc2\xb9")) &&
		has_long_path_prefix(wide_form("C:/lpt\xc2\xb2.map")) &&
		has_long_path_prefix(wide_form("C:/com\xc2\xb3")) &&
		strcmp(wide_form("C:/COM0/lpt0"), "C:\\COM0\\lpt0") == 0);
	TEST_CHECK("port_host_wide_name", "a path of 239 characters goes plain, one of 240 in the longer form",
		turns_long_at_240("C:\\", "\\\\?\\C:\\", 3));
	/* the same on another PC's share, as a folder dropped from it is named */
	TEST_CHECK("port_host_wide_name", "a path of 239 characters on a share goes plain, one of 240 in the longer form",
		turns_long_at_240("\\\\server\\share\\a&b\\", "\\\\?\\UNC\\", 2));
	/* Check the full path before the next wide_form call reuses its buffer. */
	const char *got = wide_form("here/aux/x");
	TEST_CHECK("port_host_wide_name", "a relative path with a special name is made whole",
		has_long_path_prefix(got) && got[5] == ':' && strlen(got) > strlen("\\\\?\\C:\\") + strlen(ending) &&
		strcmp(got + strlen(got) - strlen(ending), ending) == 0);
	memset(path, 'p', sizeof(path));
	path[sizeof(path) - 1] = 0;
	errno = 0;
	TEST_CHECK("port_host_wide_name", "a path past its buffer is refused (ENAMETOOLONG)",
		wide_form(path)[0] == 0 && errno == ENAMETOOLONG);
	/* asked of the system by name: the start-up's manifest wants UTF-8 */
	code_page = (unsigned int (__stdcall *)(void))GetProcAddress(LoadLibraryA("kernel32.dll"), "GetACP");
	TEST_CHECK("getenv", "the program's code page is UTF-8, so its settings and paths keep every letter",
		code_page && code_page() == UTF_8);
}

/* the joined thread's id, for the check that pthread_join waits for its
   end */
static void *say_its_id(void *argument)
{
	*(unsigned long *)argument = port_host_thread_id();
	return NULL;
}

/* a thread's two ids: the host layer's and its handle's */
struct thread_ids
{
	unsigned long layer, handle;
};

static void *say_both_ids(void *argument)
{
	struct thread_ids *ids = (struct thread_ids *)argument;
	ids->layer = port_host_thread_id();
	ids->handle = GetThreadId(GetCurrentThread());
	return NULL;
}

/* Check that port_host_thread_id, which the mutexes and conditions use,
   gives the ID of each thread's own handle. The main thread and eight other threads must all
   have different IDs. Time both ways of getting the ID and a mutex
   lock and unlock pair.
   The host layer looks up GetCurrentThreadId by name. It reads the ID
   in user mode. GetThreadId asks the system for the ID of a handle.
   Under Wine that request goes to the Wine server. */
static void test_thread_ids(void)
{
	struct thread_ids ids[9];
	pthread_t threads[8];
	struct timespec from, to;
	double layer_seconds, handle_seconds, lock_seconds;
	volatile unsigned long sink = 0;
	int i, j, same = 1, distinct = 1, started = 0;
	TEST_CHECK("port_host_thread_id", "comes from the system's current-thread-id call, looked up by name",
		port_host_thread_id_source() == 1);
	say_both_ids(&ids[0]);
	for (i = 0; i < 8; i++)
		if (pthread_create(&threads[started], NULL, say_both_ids, &ids[i + 1]) == 0)
			started++;
		else
			ids[i + 1].layer = ids[i + 1].handle = 0;
	for (i = 0; i < started; i++)
		pthread_join(threads[i], NULL);
	for (i = 0; i < 9; i++)
	{
		same = same && ids[i].layer != 0 && ids[i].layer == ids[i].handle;
		for (j = 0; j < i; j++)
			distinct = distinct && ids[i].layer != ids[j].layer;
	}
	TEST_CHECK("port_host_thread_id", "is the id of the thread's own handle, on the main thread and 8 more, each its own",
		started == 8 && same && distinct);
	/* the time a call takes: the system's call reads memory, the
	   handle's id is a request; 100,000 of the first and 1,000 of
	   the second, and 100,000 lock and unlock pairs */
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 100000; i++)
		sink += port_host_thread_id();
	clock_gettime(CLOCK_MONOTONIC, &to);
	layer_seconds = seconds_between(&from, &to);
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 1000; i++)
		sink += GetThreadId(GetCurrentThread());
	clock_gettime(CLOCK_MONOTONIC, &to);
	handle_seconds = seconds_between(&from, &to);
	clock_gettime(CLOCK_MONOTONIC, &from);
	for (i = 0; i < 100000; i++)
	{
		pthread_mutex_lock(&g_guard);
		pthread_mutex_unlock(&g_guard);
	}
	clock_gettime(CLOCK_MONOTONIC, &to);
	lock_seconds = seconds_between(&from, &to);
	printf("NOTE port_host_thread_id: %.1f ns a call (100,000 calls); the handle's id %.1f us a call (1,000 calls); "
		"a mutex lock and unlock %.1f ns (100,000 pairs)\n", layer_seconds / 100000 * 1e9,
		handle_seconds / 1000 * 1e6, lock_seconds / 100000 * 1e9);
	TEST_CHECK("port_host_thread_id", "asks the system nothing: 100,000 calls take under half a second",
		layer_seconds < 0.5);
}

/* Checks across 200 threads that pthread_join returns only after the thread
   itself has ended, not just its routine, matching glibc's pthread_join.
   Inspects each thread right after its join. A thread that has ended either
   cannot be opened by its ID or has a signaled handle. */
static void test_joined_threads(void)
{
	pthread_t thread;
	int i, joined = 0, running = 0;
	for (i = 0; i < 200; i++)
	{
		unsigned long id = 0;
		void *handle;
		const long long zero_timeout = 0;
		if (pthread_create(&thread, NULL, say_its_id, &id) != 0 || pthread_join(thread, NULL) != 0)
			continue;
		joined++;
		handle = OpenThread(SYNCHRONIZE, 0, id);
		if (handle && NtWaitForSingleObject(handle, 0, &zero_timeout) != 0)
			running++;
		if (handle)
			NtClose(handle);
	}
	printf("NOTE pthread_join: %d of %d joined threads still running when it returned\n", running, joined);
	TEST_CHECK("pthread_join", "returns once the thread itself has ended (200 threads)",
		joined == 200 && running == 0);
}

/* Check port_host_read_at, with which the disc's image is read (port/runtime/disc_image.c).
   The file has "LINE one" first. */
static void test_host_read_at(const char *path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	char bytes[8] = {0}, tail[4] = {0};
	off_t length = fd >= 0 ? lseek(fd, 0, SEEK_END) : -1;
	int placed = length > 3 && lseek(fd, length - 3, SEEK_SET) == length - 3 && read(fd, tail, 3) == 3 &&
		port_host_read_at(fd, bytes, 3, 5) == 3 && memcmp(bytes, "one", 3) == 0 &&
		port_host_read_at(fd, bytes, 8, length - 3) == 3 && memcmp(bytes, tail, 3) == 0;
	TEST_CHECK("port_host_read_at", "reads at the offset, fewer bytes at the file's end and 0 past it",
		placed && port_host_read_at(fd, bytes, 8, length) == 0 && port_host_read_at(fd, bytes, 8, length + 100) == 0);
	errno = 0;
	TEST_CHECK("port_host_read_at", "a file that is not open fails with a reason",
		port_host_read_at(-1, bytes, 1, 0) == -1 && errno != 0);
	if (fd >= 0)
		close(fd);
}

/* A thread that was made detached has no pthread_t, so there is no clock to ask for. */
static void test_no_clock_without_thread(void)
{
	clockid_t clock = 0;
	TEST_CHECK("pthread_getcpuclockid", "ESRCH for a thread made detached (no pthread_t)",
		pthread_getcpuclockid(0, &clock) == ESRCH);
}

#ifndef PORT_STRICT_SYSTEM

/* ---- the system's own message window, in a run of its own (test.py runs it
   on a desktop with no display) ---- */

#define MESSAGE_TEXT "The game's window could not be opened. (\xc3\xa9, \xe6\x97\xa5)"

static struct
{
	void *user32;
	int found, button, text;
} g_message;

/* Count buttons and controls with the expected text ending, including
   both non-ASCII characters. This EnumChildWindows callback returns 1
   so Windows keeps listing child controls. test_strict_message checks
   a different message in full. */
static int __stdcall message_part(void *part, intptr_t unused)
{
	static const unsigned short last[] = {' ', '(', 0xe9, ',', ' ', 0x65e5, ')', 0};
	const int ending = (int)(sizeof(last) / sizeof(last[0])) - 1;
	typedef int (__stdcall *window_text_call)(void *window, unsigned short *text, int size);
	typedef int (__stdcall *window_class_call)(void *window, char *name, int size);
	unsigned short text[200];
	char name[40] = "";
	int length;
	window_text_call text_of = (window_text_call)GetProcAddress(g_message.user32, "GetWindowTextW");
	window_class_call class_of = (window_class_call)GetProcAddress(g_message.user32, "GetClassNameA");
	(void)unused;
	class_of(part, name, (int)sizeof(name));
	length = text_of(part, text, 200);
	g_message.button += strcmp(name, "Button") == 0;
	if (length > ending && memcmp(text + length - ending, last, sizeof(last)) == 0)
		g_message.text++;
	return 1;
}

/* the player: finds the window by its title, reads it and closes it */
static void *message_player(void *unused)
{
	const struct timespec moment = {0, 20000000L};
	typedef void *(__stdcall *find_window_call)(const char *kind, const char *title);
	typedef int (__stdcall *enum_children_call)(void *window, int (__stdcall *each)(void *, intptr_t), intptr_t value);
	typedef int (__stdcall *post_message_call)(void *window, unsigned int message, uintptr_t first, intptr_t second);
	void *window = NULL;
	int i;
	find_window_call find = (find_window_call)GetProcAddress(g_message.user32, "FindWindowA");
	enum_children_call parts = (enum_children_call)GetProcAddress(g_message.user32, "EnumChildWindows");
	post_message_call post = (post_message_call)GetProcAddress(g_message.user32, "PostMessageA");
	(void)unused;
	for (i = 0; i < 1000 && !window; i++)
	{
		window = find(NULL, "Halo 2 (native port)");
		nanosleep(&moment, NULL);
	}
	if (!window)
		return NULL;
	g_message.found = 1;
	/* the parts are made with the window; a moment for the last of them */
	for (i = 0; i < 100 && !(g_message.text && g_message.button); i++)
	{
		g_message.text = g_message.button = 0;
		parts(window, message_part, 0);
		nanosleep(&moment, NULL);
	}
	post(window, 0x10 /* WM_CLOSE asks the window to close */, 0, 0);
	return NULL;
}

static int test_message(void)
{
	pthread_t player;
	struct timespec from, to;
	g_message.user32 = LoadLibraryA("user32.dll");
	if (pthread_create(&player, NULL, message_player, NULL) != 0)
	{
		TEST_CHECK("pthread_create", "starts the thread that closes the message window", 0);
		return 1;
	}
	clock_gettime(CLOCK_MONOTONIC, &from);
	port_host_message(MESSAGE_TEXT, 60);
	clock_gettime(CLOCK_MONOTONIC, &to);
	pthread_join(player, NULL);
	TEST_CHECK("port_host_message", "the system's own window has the game's name as its title", g_message.found);
	TEST_CHECK("port_host_message", "one button, and every letter of the text", g_message.button == 1 && g_message.text == 1);
	TEST_CHECK("port_host_message", "the call returns when the player closes it", to.tv_sec - from.tv_sec < 50);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	return test_failures ? 1 : 0;
}

#endif
