/* port/runtime/drives_test.cpp: tests of what the runtime tells the player
   when the folders the game's drives are on fail (drives.c), through the
   game's own file and save calls. The lines go to the standard error, which
   test.py reads and checks (drives_line_checks); this program checks what
   the calls return and what they leave on the disk.

   test.py makes these folders under HALO2_PORT_ROOT before the run, since a
   Windows program cannot make them: "full", whose files are links to a
   device that is always full; "forbidden", which nobody may write in; and
   "held", with a file nobody may open.

   HALO2_PORT_TEST_MODE:
   - none: the game's start on folders with nothing wrong, then every reason;
   - small: the start with the larger copies' folder on a disk too small for
     them; small-both: with both folders there;
   - second: the start while another copy has the folders: the program ends
     with status 2;
   - ending: the start while another copy that has them is still ending: the
     program waits for it and goes on;
   - look: with HALO2_PORT_DATA_CHECK set the look is made before main. */

#include "test.h"
#include "test_root.h"
#include "host_paths.h"

extern "C" char *__cdecl getenv(const char *name);
extern "C" void __stdcall OutputDebugStringA(const char *text);
extern "C" int __cdecl fflush(void *stream);
/* the runtime's own lock, as another copy of the game takes it */
extern "C" int __cdecl port_host_folder_lock(const char *folder, long *lock);
extern "C" void __cdecl port_host_folder_unlock(long lock);

static char g_root[600];

/* puts a drive on a folder under the root, made or not */
static void put(const char *variable, const char *name)
{
	char path[700];
	test_copy(path, g_root);
	test_copy(path + test_length(path), "/");
	test_copy(path + test_length(path), name);
	setenv(variable, path, 1);
}

/* the start tries whether it can write in a folder: nothing of that stays */
static bool is_empty_of_trials(const char *names)
{
	WIN32_FIND_DATA found;
	HANDLE find = FindFirstFileA(names, &found);
	bool empty = true;
	if (find == INVALID_HANDLE_VALUE)
		return true;
	do
		if (found.cFileName[4] == '~' && found.cFileName[5] == 't') /* port~trial-NUMBER.tmp */
			empty = false;
	while (FindNextFileA(find, &found));
	CloseHandle(find);
	return empty;
}

/* another copy that ends a second from now */
static DWORD WINAPI end_other_copy(void *lock)
{
	Sleep(1000);
	port_host_folder_unlock(*(long *)lock);
	return 0;
}

static HANDLE create(const char *path, DWORD access_mode, DWORD disposition)
{
	return CreateFileA(path, access_mode, 0, NULL, disposition, FILE_ATTRIBUTE_NORMAL, NULL);
}

static bool is_there(const char *path)
{
	return GetFileAttributesA(path) != 0xFFFFFFFF;
}

/* the saved games test.py puts on the drive before the start */
static void the_saves()
{
	TEST_CHECK("XMountSecondaryUtilityDrive", "takes away a save with a name and no file, and one with neither",
		!is_there("u:\\00000001") && !is_there("u:\\00000002"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a save with a file as it was",
		is_there("u:\\00000003\\savename.port") && is_there("u:\\00000003\\profile"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves a save that another program may be making just now",
		is_there("u:\\00000004\\savename.port"));
	TEST_CHECK("XMountSecondaryUtilityDrive", "leaves what is no save's folder",
		is_there("u:\\Halo\\savename.port") && is_there("u:\\00000005"));
}

static void the_reasons()
{
	char block[64];
	char path[100];
	DWORD count;
	HANDLE file;
	test_fill(block, 7, sizeof(block));

	/* nothing of these is a disk's fault: no line */
	TEST_CHECK("CreateFileA", "a missing map fails as a missing file", create("d:\\none.map", GENERIC_READ, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND);
	CreateDirectoryA("z:\\twice", NULL);
	TEST_CHECK("CreateDirectoryA", "a folder that exists fails", CreateDirectoryA("z:\\twice", NULL) == 0);

	/* a full disk: a copy of a map, a saved game */
	put("HALO2_PORT_DRIVE_N", "full");
	file = create("n:\\cache004.map", GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "opens a file on a full disk", file != INVALID_HANDLE_VALUE);
	SetLastError(ERROR_SUCCESS);
	TEST_CHECK("WriteFile", "fails on a full disk, with a reason and no bytes counted",
		WriteFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0 && GetLastError() != ERROR_SUCCESS);
	TEST_CHECK("WriteFile", "fails again there", WriteFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0);
	CloseHandle(file);
	put("HALO2_PORT_DRIVE_U", "full");
	file = create("u:\\profile", GENERIC_WRITE, OPEN_EXISTING);
	TEST_CHECK("WriteFile", "fails for a profile on a full disk", WriteFile(file, block, sizeof(block), &count, NULL) == 0);
	CloseHandle(file);

	/* a folder that may not be written in: a copy of a map, a profile */
	put("HALO2_PORT_DRIVE_N", "forbidden");
	TEST_CHECK("CreateFileA", "fails as access denied where nothing may be written",
		create("n:\\cache005.map", GENERIC_WRITE, OPEN_ALWAYS) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_ACCESS_DENIED);
	put("HALO2_PORT_DRIVE_U", "forbidden");
	TEST_CHECK("XCreateSaveGame", "fails where nothing may be written",
		XCreateSaveGame("u:\\", L"Player", CREATE_NEW, 0, path, sizeof(path)) != ERROR_SUCCESS);
	/* one file only: others can be made beside it */
	put("HALO2_PORT_DRIVE_N", "held");
	TEST_CHECK("CreateFileA", "fails for a file that is held", create("n:\\cache003.map", GENERIC_WRITE, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE);

	/* a disk that fails as it is read: a file whose first bytes cannot be
	   (a link to the program's own memory, at address 0) */
	put("HALO2_PORT_DRIVE_D", "failing");
	file = create("d:\\a.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("ReadFile", "fails on a disk that fails, with no bytes counted",
		file != INVALID_HANDLE_VALUE && ReadFile(file, block, sizeof(block), &count, NULL) == 0 && count == 0);
	CloseHandle(file);

	/* a drive that is unplugged: the folder was there and has gone */
	put("HALO2_PORT_DRIVE_D", "copy");
	/* (a line of the test's own between the runtime's: none for this folder
	   before it is there) */
	TEST_CHECK("CreateFileA", "a folder a setting names for d: is not made",
		create("d:\\a.map", GENERIC_READ, OPEN_EXISTING) == INVALID_HANDLE_VALUE &&
		GetLastError() == ERROR_PATH_NOT_FOUND && !is_there("p:\\copy"));
	OutputDebugStringA("port runtime: drives: -- the folder is there now\n");
	CreateDirectoryA("p:\\copy", NULL);
	file = create("p:\\copy\\a.map", GENERIC_WRITE, CREATE_NEW);
	CloseHandle(file);
	file = create("d:\\a.map", GENERIC_READ, OPEN_EXISTING);
	TEST_CHECK("CreateFileA", "opens the player's file", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);
	DeleteFileA("p:\\copy\\a.map");
	RemoveDirectoryA("p:\\copy");
	TEST_CHECK("CreateFileA", "fails once the player's folder has gone", create("d:\\a.map", GENERIC_READ, OPEN_EXISTING) ==
		INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND && !is_there("p:\\copy"));
	put("HALO2_PORT_DRIVE_U", "stick");
	file = create("u:\\profile", GENERIC_WRITE, CREATE_NEW);
	TEST_CHECK("CreateFileA", "a folder for another drive is made", file != INVALID_HANDLE_VALUE && is_there("p:\\stick\\profile"));
	CloseHandle(file);
	DeleteFileA("u:\\profile");
	RemoveDirectoryA("p:\\stick");
	TEST_CHECK("CreateFileA", "a folder that has gone is not made again", create("u:\\profile", GENERIC_WRITE, CREATE_NEW) ==
		INVALID_HANDLE_VALUE && !is_there("p:\\stick"));
	CreateDirectoryA("p:\\stick", NULL);
	file = create("u:\\profile", GENERIC_WRITE, CREATE_NEW);
	TEST_CHECK("CreateFileA", "goes on once it is back", file != INVALID_HANDLE_VALUE);
	CloseHandle(file);
}

int main()
{
	test_own_root();
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	char folder[1024];
	long lock = -1;
	if (!mode)
		mode = "";
	test_copy(g_root, getenv("HALO2_PORT_ROOT"));
	setenv("HALO2_PORT_DRIVE_P", g_root, 1); /* the root itself, to look at what is there */
	if (test_same(mode, "look"))
		TEST_CHECK("XMountSecondaryUtilityDrive", "the look before main makes no folder",
			!is_there("p:\\z") && !is_there("p:\\n"));
	printf("ROOT %s\n", g_root);
	port_host_path("z:\\", folder, sizeof(folder));
	if (test_same(mode, "second"))
	{
		bool have = port_host_folder_lock(folder, &lock) == 1;
		TEST_CHECK("XMountSecondaryUtilityDrive", "(another copy's lock is taken)", have);
		printf("done %s\n", test_failures ? "with failures" : "ok");
		fflush(NULL);
		if (have)
			XMountSecondaryUtilityDrive();
		printf("FAIL XMountSecondaryUtilityDrive ends a second copy of the game\n");
		return 1;
	}
	if (test_same(mode, "ending"))
	{
		DWORD from = GetTickCount();
		TEST_CHECK("XMountSecondaryUtilityDrive", "(another copy's lock is taken)", port_host_folder_lock(folder, &lock) == 1);
		CloseHandle(CreateThread(NULL, 0x4000, end_other_copy, &lock, 0, NULL));
		XMountSecondaryUtilityDrive();
		TEST_CHECK("XMountSecondaryUtilityDrive", "waits for a copy that is still ending", GetTickCount() - from >= 900);
	}
	else if (test_same(mode, "look"))
		TEST_CHECK("XMountSecondaryUtilityDrive", "the look before main leaves the folder free",
			port_host_folder_lock(folder, &lock) == 1);
	else
	{
		XMountSecondaryUtilityDrive();
		TEST_CHECK("XMountSecondaryUtilityDrive", "returns, and has the copies' folder for itself",
			port_host_folder_lock(folder, &lock) == 0);
		XMountSecondaryUtilityDrive();
		TEST_CHECK("XMountSecondaryUtilityDrive", "may be called again, and leaves no file of its own",
			is_empty_of_trials("z:\\*") && is_empty_of_trials("n:\\*") && is_empty_of_trials("u:\\*"));
		the_saves();
		if (test_same(mode, ""))
			the_reasons();
	}
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
