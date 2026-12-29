// Tests that writing a save ends when its signature or its size cannot be had, as on a PC without memory left. The game
// writes a save in turns: an empty start, the body, the real start and the signature. The player waits until the last.

#include "../../../src/saves/saved_game_file_tasks.cpp"
#include "../network_limits/limits.h"

enum { START = 64, BODY = 1000, MOST_TURNS = 1000, A_FILE = 7, A_SIGNATURE = 9 };

static bool has_signature, has_size;
static long open_files, position;
static byte disk[4096];
static s_saved_game_file_task task;
static union { byte bytes[64]; long alignment; } parameters_copy;
static async_task_work_function work;

long async_task_add_work(async_task_work_function callback, long size, void *parameters, long, bool volatile *)
{
	work = callback;
	memcpy(parameters_copy.bytes, parameters, size);
	return 0;
}

HANDLE WINAPI CreateFileA(char const *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE)
{
	open_files++;
	return (HANDLE)A_FILE;
}

BOOL WINAPI CloseHandle(HANDLE)
{
	open_files--;
	return TRUE;
}

DWORD WINAPI GetFileSize(HANDLE, DWORD *) { return has_size ? 0 : INVALID_FILE_SIZE; }

DWORD WINAPI SetFilePointer(HANDLE, LONG offset, LONG *, DWORD)
{
	position = offset;
	return offset;
}

BOOL WINAPI WriteFile(HANDLE, void const *bytes, DWORD size, DWORD *written, void *)
{
	memcpy(disk + position, bytes, size);
	*written = size;
	return TRUE;
}

HANDLE WINAPI XCalculateSignatureBegin(DWORD) { return has_signature ? (HANDLE)A_SIGNATURE : INVALID_HANDLE_VALUE; }
DWORD WINAPI XCalculateSignatureUpdate(HANDLE, BYTE const *, DWORD) { return ERROR_SUCCESS; }
DWORD WINAPI XCalculateSignatureEnd(HANDLE, XCALCSIG_SIGNATURE *signature)
{
	if (signature)
		memset(signature, A_SIGNATURE, sizeof(*signature));
	return ERROR_SUCCESS;
}

/* Writes a save or reserves space for one. Returns the number of turns it takes.
   If the task is still pending after MOST_TURNS, returns MOST_TURNS + 1. */
static long turns_of(bool only_room)
{
	static byte start[START], body[BODY], buffer[256];
	long turns = 0;

	memset(start, 1, sizeof(start));
	memset(body, 2, sizeof(body));
	memset(disk, 0, sizeof(disk));
	g_async_scratch_buffer.buffer = buffer;
	g_async_scratch_buffer.size = sizeof(buffer);
	open_files = 0;
	signed_file_write_begin("save", only_room ? NULL : start, START, body, BODY, false, &task);
	while (turns < MOST_TURNS && work(NULL, parameters_copy.bytes, sizeof(parameters_copy)) == _save_work_pending)
		turns++;
	return turns + 1;
}

static void port_test(void)
{
	has_signature = has_size = true;
	limit_check(turns_of(false) == 4 && task.succeeded && open_files == 0, "a save is written in four turns");
	limit_check(disk[0] == 1 && disk[START] == 2 && disk[START + BODY] == A_SIGNATURE, "all of it is there");
	limit_check(turns_of(true) == 4 && task.succeeded && open_files == 0, "so is the room for one");
	has_signature = false;
	limit_check(turns_of(false) == 1 && !task.succeeded && open_files == 0, "without a signature it ends, and counts as failed");
	has_size = false;
	limit_check(turns_of(true) == 1 && !task.succeeded && open_files == 0, "so does the room for a save in a file of unknown size");
}
