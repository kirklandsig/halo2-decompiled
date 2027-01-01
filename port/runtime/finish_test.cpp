/* port/runtime/finish_test.cpp: tests of the program's end while files are
   being written (files.c, port_files_finish): the player closes the window
   in the middle of a save.

   In the window and exit tests, a thread opens the old save for writing
   only. Its mark stands for the signature that signed_file_write_work
   in saved_game_file_tasks.cpp writes last. After writing the ninth of 16
   pieces, it signals the main thread to begin shutdown. The writer finishes
   the pieces, writes the mark last and closes the file. It then tries
   to make a new save, with the folder first and the file a moment later.
   HALO2_PORT_TEST_MODE says how, and what else is going on:

   - window: through the program's own interrupt, as the window's close;
   - exit: through exit;
   - again: through exit, while the thread keeps trying to save the same
     file until shutdown bars new writes.
   - copy: through exit, while the thread repeatedly writes a file open
     for reading and writing, as the game's map copies are. Shutdown can
     wait for a write in progress. It need not wait for a pause between
     saves because the thread writes no save.
   - stuck: through exit, while a save's file is open and nobody goes on
     with it, as on a disk that hangs;
   - late: through exit, and nothing was written before. An exit-time
     function starts a writer thread and then writes a file itself.

   What the player finds is on the disk after the end: port/runtime/output_checks.py
   reads the files (finish_file_checks) and the end's own lines below. */

#include "test.h"
#include "test_root.h"
#include "host_faults.h"
#include "host_paths.h"

extern "C" int __cdecl fflush(void *stream);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" void __cdecl exit(int status);

/* the save: PIECES pieces of the save's number, then its mark; output_checks.py has
   the same numbers */
enum { PIECES = 16, WORDS = 64, TEST_EXIT_STATUS = 38 };
enum { INITIAL_WAIT_MS = 400, CLOCK_ALLOWANCE_MS = 10, MAX_REST_MS = 60000 };
enum { MIN_REST_MS = INITIAL_WAIT_MS - CLOCK_ALLOWANCE_MS };
static const char save_mark[] = "WHOLE SAVE";

static volatile bool g_ready_to_end;
static DWORD g_end_begins;

static bool save(const char *path, DWORD number, DWORD pause)
{
	HANDLE file = test_open(path, GENERIC_WRITE, OPEN_ALWAYS, 0);
	DWORD piece[WORDS], written = 0;
	if (file == INVALID_HANDLE_VALUE)
		return false;
	for (int i = 0; i < WORDS; i++)
		piece[i] = number;
	for (int i = 0; i < PIECES; i++)
	{
		if (!WriteFile(file, piece, sizeof(piece), &written, NULL) || written != sizeof(piece))
			return false;
		if (i == PIECES / 2)
			g_ready_to_end = true;
		Sleep(pause);
	}
	bool good = WriteFile(file, save_mark, sizeof(save_mark), &written, NULL) && written == sizeof(save_mark);
	return CloseHandle(file) && good;
}

static bool mode_is(const char *mode)
{
	const char *now = getenv("HALO2_PORT_TEST_MODE");
	return now && test_same(now, mode);
}

static DWORD WINAPI late_writer(void *)
{
	save("u:\\profile", 2, 0);
	return 0;
}

/* Starts a thread to save the profile and writes a separate save during exit.
   The profile may never be written because the C library may hold the thread
   until the process ends. */
static void __cdecl late(void)
{
	CreateThread(NULL, 0, late_writer, NULL, 0, NULL);
	Sleep(300);
	printf("a save at the end %s\n", save("u:\\late", 4, 0) ? "is made" : "fails");
	fflush(NULL);
}

static DWORD WINAPI writer(void *)
{
	DWORD count;
	if (mode_is("copy"))
	{
		HANDLE map = test_open("z:\\copy.bin", GENERIC_READ | GENERIC_WRITE, CREATE_ALWAYS, 0);
		static char bytes[0x1000];
		for (;;)
		{
			SetFilePointer(map, 0, NULL, FILE_BEGIN);
			WriteFile(map, bytes, sizeof(bytes), &count, NULL);
			g_ready_to_end = true;
		}
	}
	if (mode_is("stuck"))
	{
		test_open("u:\\stuck.bin", GENERIC_WRITE, OPEN_ALWAYS, 0);
		g_ready_to_end = true;
		return 0;
	}
	if (mode_is("again"))
	{
		for (DWORD number = 2;; number++)
		{
			save("u:\\profile", number, 5);
			Sleep(20);
		}
	}
	save("u:\\profile", 2, 20);
	/* the new save, on a busy PC: its folder, and its file after a moment */
	char path[256] = "";
	if (XCreateSaveGame("u:\\", L"a new one", CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS)
	{
		Sleep(60);
		test_copy(path + test_length(path), "profile");
		save(path, 3, 5);
	}
	return 0;
}

/* Prints the elapsed time since shutdown began. Registration before the
   first write lets this function run after the runtime waits for saves. */
static void __cdecl waited(void)
{
	printf("the end waited %lu ms\n", GetTickCount() - g_end_begins);
	fflush(NULL);
}

int main()
{
	test_own_root();
	atexit(waited);
	if (mode_is("late"))
	{
		atexit(late);
		printf("done ok\n");
		fflush(NULL);
		g_end_begins = GetTickCount();
		exit(TEST_EXIT_STATUS);
	}
	TEST_CHECK("port_host_saves_rest", "no save was written yet", port_host_saves_rest() == -1);
	TEST_CHECK("CreateFileA", "the old save is there before the new one", save("u:\\profile", 1, 0));
	/* Wait until the quiet time after this save is over (PORT_WRITING_QUIET_MS
	   in files.c), so that the program's end does not wait because of it. */
	Sleep(INITIAL_WAIT_MS);
	TEST_CHECK("port_host_saves_rest", "milliseconds since the profile file was closed",
		port_host_saves_rest() >= MIN_REST_MS && port_host_saves_rest() < MAX_REST_MS);
	g_ready_to_end = false;
	TEST_CHECK("CreateThread", "a thread writes", CreateThread(NULL, 0, writer, NULL, 0, NULL) != NULL);
	while (!g_ready_to_end)
		Sleep(1);
	if (mode_is("stuck"))
		TEST_CHECK("port_host_saves_rest", "none while a save is being written", port_host_saves_rest() == 0);
	if (mode_is("copy"))
		TEST_CHECK("port_host_saves_rest", "a map's copy being written is no save", port_host_saves_rest() >= MIN_REST_MS);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	fflush(NULL);
	g_end_begins = GetTickCount();
	if (mode_is("window"))
	{
		port_host_interrupt();
		for (;;)
			Sleep(1000);
	}
	exit(TEST_EXIT_STATUS);
}
