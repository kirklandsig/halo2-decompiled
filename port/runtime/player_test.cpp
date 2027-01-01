/* port/runtime/player_test.cpp: the program port/runtime/test.py starts the
   ways a Linux desktop starts a game with no terminal (player.c): its
   standard streams closed, on the null device, on the system's log, on a
   pipe whose reader has ended; with and without a desktop to show a
   message on. player_checks.py has the runs, and looks at what the player
   finds after each (the log, the saved games, the message). It also
   collects standard output unless the streams are closed.

   HALO2_PORT_TEST_MODE says what the program does:

   - root: the folder of the drives' folders, by the variables a desktop
     sets and leaves out;
   - homeless: the same for a user the system's list of users does not have;
   - end: a line, and the end before the game begins;
   - play: a line, the game's begin, and four saved games written with a
     line between their pieces;
   - say, note: a line for the player, with and without a message;
   - window: the game's window cannot be opened;
   - hold: the game's begin, and the end once the standard input ends;
   - log-back: the log's disk goes away for one line, and is back;
   - crash, crash-library, crash-driver, crash-nowhere, crash-thread, divide,
     abort: the ends by a fault; with PORT_TEST_HANDLER the program has its own handler
     of a bad address, put in before the runtime's.

   Begin at main, which has a branch for each mode but the faults. Those are in
   ends. PORT_TEST_WORD stands in each line that line() writes, so that the
   lines of one run can be told from another's. PORT_TEST_HOME is the folder
   that port_root_folder has to fall back on: in root the home from the
   system's list of users, in homeless the folder the program is in. */

#include "test.h"
#include "test_event.h" /* HOST_AF_UNIX, open and write */
#include "test_root.h"
#include "host_memory.h"
#include "host_player.h"
#include "host_faults.h"

extern "C" int __cdecl fflush(void *stream);
extern "C" char *__cdecl getenv(const char *name);
extern "C" long __cdecl read(int file, void *bytes, unsigned long length);
extern "C" unsigned int __cdecl strlen(const char *text);
extern "C" void __cdecl abort(void);
extern "C" void __cdecl _exit(int status);
typedef void (__cdecl *test_handler)(int number);
extern "C" test_handler __cdecl signal(int number, test_handler taker);
extern "C" int __cdecl dladdr(const void *address, void *information);
extern "C" void *__cdecl dlsym(void *library, const char *name);
extern "C" int __cdecl port_root_folder(char *folder, unsigned long size);
extern "C" void __cdecl port_player_log_back(void);
extern "C" int __cdecl dup2(int from, int to);

/* the runtime's question for the other end of its standard error (the
   linker's --wrap): PORT_TEST_PEER is the answer, so no test needs the
   system's own log */
extern "C" int __cdecl __wrap_getpeername(int file, void *address, unsigned int *size)
{
	const char *peer = getenv("PORT_TEST_PEER");
	if (!peer || file != 2)
		return -1;
	unsigned short *family = (unsigned short *)address;
	*family = HOST_AF_UNIX;
	test_copy((char *)address + sizeof(*family), peer);
	*size = sizeof(*family) + test_length(peer) + 1;
	return 0;
}

/* the runtime's question for the user's entry in the system's list of users:
   PORT_TEST_NO_ENTRY has it find none */
extern "C" int __cdecl __real_getpwuid_r(unsigned int user, void *entry, char *words, unsigned int size, void **found);
extern "C" int __cdecl __wrap_getpwuid_r(unsigned int user, void *entry, char *words, unsigned int size, void **found)
{
	if (!getenv("PORT_TEST_NO_ENTRY"))
		return __real_getpwuid_r(user, entry, words, size, found);
	*found = NULL;
	return 0;
}

/* player_checks.py has the same */
static const char message[] = "a message with \"quotes\", 'more', $HOME, `ls`, 100%s & <b>letters</b>: \xc3\xa9.";

static bool mode_is(const char *mode)
{
	const char *now = getenv("HALO2_PORT_TEST_MODE");
	return now && test_same(now, mode);
}

static bool root_is(const char *want)
{
	char folder[600];
	return port_root_folder(folder, sizeof(folder)) == 0 && test_same(folder, want);
}

/* Check the default save path under the home or program folder. */
static bool root_under(const char *folder)
{
	static const char suffix[] = "/.local/share/halo2-port";
	char want[600];
	if (test_length(folder) + sizeof(suffix) > sizeof(want))
		return false;
	test_copy(want, folder);
	test_copy(want + test_length(want), suffix);
	return root_is(want);
}

static void roots()
{
	const char *home = getenv("PORT_TEST_HOME");
	setenv("HALO2_PORT_ROOT", "/a/b", 1);
	setenv("XDG_DATA_HOME", "/data", 1);
	setenv("HOME", "/srv/player", 1);
	TEST_CHECK("port_root_folder", "HALO2_PORT_ROOT goes first", root_is("/a/b"));
	setenv("HALO2_PORT_ROOT", "", 1);
	TEST_CHECK("port_root_folder", "then XDG_DATA_HOME", root_is("/data/halo2-port"));
	setenv("XDG_DATA_HOME", "data", 1);
	TEST_CHECK("port_root_folder", "a relative XDG_DATA_HOME is no answer", root_is("/srv/player/.local/share/halo2-port"));
	setenv("XDG_DATA_HOME", "", 1);
	TEST_CHECK("port_root_folder", "then the home", root_is("/srv/player/.local/share/halo2-port"));
	setenv("HOME", "", 1);
	TEST_CHECK("port_root_folder", "with no HOME the home of the system's list of users", home && root_under(home));
	char small[8];
	TEST_CHECK("port_root_folder", "one that does not fit is refused", port_root_folder(small, sizeof(small)) == -1);
}

static void homeless()
{
	const char *program_folder = getenv("PORT_TEST_HOME");
	setenv("HALO2_PORT_ROOT", "", 1);
	setenv("XDG_DATA_HOME", "", 1);
	setenv("HOME", "", 1);
	TEST_CHECK("port_root_folder", "with no home at all the folder the program is in",
		program_folder && root_under(program_folder));
	TEST_CHECK("port_root_folder", "the same when it is asked again", root_under(program_folder ? program_folder : ""));
}

static void line(const char *text)
{
	const char *word = getenv("PORT_TEST_WORD");
	const char *const parts[] = {"port test: ", word ? word : "a run", ": ", text, "\n"};
	char whole[256] = "";
	for (const char *part : parts)
		test_copy(whole + test_length(whole), part);
	write(2, whole, test_length(whole));
}

/* four saved games at once, so that one of their files would have the
   number of a standard stream that is closed */
static void play()
{
	static const char *const paths[4] = {"u:\\one", "u:\\two", "u:\\three", "u:\\four"};
	HANDLE files[4];
	DWORD written;
	bool good = true;
	for (int i = 0; i < 4; i++)
	{
		files[i] = test_open(paths[i], GENERIC_WRITE, CREATE_ALWAYS, 0);
		good = good && files[i] != INVALID_HANDLE_VALUE;
	}
	for (int piece = 0; piece < 8; piece++)
	{
		line("a line in the middle of a save");
		for (int i = 0; i < 4; i++)
			good = WriteFile(files[i], "0123456789abcdef", 16, &written, NULL) && written == 16 && good;
	}
	for (int i = 0; i < 4; i++)
		good = CloseHandle(files[i]) && good;
	TEST_CHECK("WriteFile", "the saves are written", good);
	line("the saves are written");
}

enum { HANDLER_EXIT_STATUS = 99 }; /* player_checks.py checks this status. */

/* what a test host or the whole game's own report of a fault does: it says
   so, asks the runtime for the last line and ends the program.
   The runtime writes that line only if it reports the fault. */
static void __cdecl handler(int)
{
	line("the program's own report");
	port_fault_last_words();
	_exit(HANDLER_EXIT_STATUS);
}

__attribute__((constructor(101))) static void __cdecl handler_first()
{
	if (getenv("PORT_TEST_HANDLER"))
		signal(11, handler); /* a bad address */
}

static DWORD fault()
{
	volatile DWORD *volatile nowhere = (volatile DWORD *)8;
	return *nowhere;
}

static DWORD WINAPI fault_thread(void *)
{
	return fault();
}

/* where what a fault would give goes, so the compiler keeps the fault */
static volatile DWORD g_never;

/* a call through a pointer that holds nothing (volatile, so that the compiler makes nothing of it) */
static void (__cdecl *volatile g_nowhere)(void);
static __declspec(noinline) void call_nowhere()
{
	g_nowhere();
	g_nowhere = NULL; /* so that the call is no jump */
}

/* Cause a fault inside the C library by calling strlen with a null pointer.
   Call through a volatile pointer so the compiler keeps the call.
   Asking for the frame's address gives this function a frame pointer,
   as the game's compiler normally does. */
static void *volatile g_frame;
static __declspec(noinline) void call_library()
{
	const char *volatile no_text = NULL;
	unsigned int (__cdecl *volatile length)(const char *) = strlen;
	g_frame = __builtin_frame_address(0);
	g_never = length(no_text);
}

/* Cause a fault in strlen with CALLS frames of call_driver on the stack.
   The last call puts another value in the frame pointer register, as a
   graphics driver can do. The crash report must still find the caller
   and the calls above it. */
static __declspec(noinline) void call_driver(int calls)
{
	unsigned int (__cdecl *volatile length)(const char *) = strlen;
	g_frame = __builtin_frame_address(0);
	if (calls > 1)
		call_driver(calls - 1);
	else
		__asm__ volatile("pushl $0\n\tmovl $16, %%ebp\n\tcall *%0" : : "a"(length) : "memory");
	g_frame = NULL; /* so that the call is no jump */
}

static void ends()
{
	volatile int zero = 0;
	line("the last line");
	if (mode_is("crash"))
		g_never = fault();
	if (mode_is("crash-library"))
	{
		/* where the library begins: the second of four words, by a call this
		   program does not make */
		void *library[4] = {NULL, NULL, NULL, NULL};
		dladdr(dlsym(NULL, "getpgrp"), library);
		printf("library at 0x%08lx\ncalled in 0x%08lx\n", (unsigned long)library[1], (unsigned long)call_library);
		fflush(NULL);
		call_library();
	}
	if (mode_is("crash-driver"))
	{
		printf("called in 0x%08lx\n", (unsigned long)call_driver);
		fflush(NULL);
		call_driver(4);
	}
	if (mode_is("crash-nowhere"))
	{
		printf("called in 0x%08lx\n", (unsigned long)call_nowhere);
		fflush(NULL);
		call_nowhere();
	}
	if (mode_is("crash-thread"))
	{
		CreateThread(NULL, 0, fault_thread, NULL, 0, NULL);
		Sleep(20000);
	}
	if (mode_is("divide"))
		g_never = 12345 / zero;
	if (mode_is("abort"))
		abort();
}

int main()
{
	test_own_root();
	if (mode_is("root"))
		roots();
	else if (mode_is("homeless"))
		homeless();
	else if (mode_is("end"))
		line("a line before the game");
	else
	{
		line("a line before the game");
		XMountSecondaryUtilityDrive();
		if (mode_is("play"))
			play();
		else if (mode_is("say"))
		{
			DWORD before = GetTickCount();
			port_host_player_say("port test: ", message);
			TEST_CHECK("port_host_player_say", "does not wait for the player", GetTickCount() - before < 2000);
		}
		else if (mode_is("window"))
		{
			port_host_player_no_window("no display: the test has none");
			line("on without a window");
		}
		else if (mode_is("note"))
			port_host_player_note("port test: ", message);
		else if (mode_is("log-back"))
		{
			line("before the log's disk went");
			dup2(open("/dev/full", 1 /* to write */), 2);
			line("while it was away");
			port_player_log_back();
			line("once it was back");
		}
		else if (mode_is("hold"))
		{
			char byte;
			printf("ready\n");
			fflush(NULL);
			while (read(0, &byte, 1) > 0)
				;
			line("the end");
		}
		else
			ends();
	}
	printf("unread %d\n", port_host_player_unread());
	printf("again %d\n", port_host_places_again(NULL));
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	return test_failures ? 1 : 0;
}
