/* port/runtime/game_files_test.cpp: the game's own file layer on the
   runtime. test.py links this with the game's files.cpp (file references:
   create, open, read, write, seek, truncate, size, time, close, delete) and
   file_search.cpp (paths and the folder search), compiled as the game's
   objects are, so each check runs the game's code, which calls the runtime
   the way the game does. It needs the compiler layer's C headers (the
   game's files include <string.h>). */

#include "test.h"
#include "test_root.h"
#include "files.h"
#include "file_search.h"

enum { truncated_bytes = 50 };
static s_file_location g_directory;
static s_file_location g_file;
static s_file_location g_second_bin;
static s_file_location g_inner_folder;
static s_file_location g_list[8];

/* a folder, then a file in it (file_ref_create_on_disk creates either) */
static void makes_a_folder_and_a_file()
{
	file_ref_create(&g_directory, true, "z:\\saves");
	TEST_CHECK("files.cpp", "file_ref_create_on_disk makes a folder", file_ref_create_on_disk(&g_directory));
	TEST_CHECK("files.cpp", "file_ref_exists finds it", file_ref_exists(&g_directory));
	file_ref_create(&g_file, false, "z:\\saves\\data.bin");
	TEST_CHECK("files.cpp", "file_ref_exists: a missing file does not exist", !file_ref_exists(&g_file));
	TEST_CHECK("files.cpp", "file_ref_create_on_disk makes an empty file", file_ref_create_on_disk(&g_file) && file_ref_exists(&g_file));
}

static void writes_and_reads_back()
{
	char data[100], back[100];
	dword error = 99;
	dword size = 0;
	for (long i = 0; i < 100; i++)
		data[i] = (char)(i * 3 + 1);
	TEST_CHECK("files.cpp", "file_ref_open opens for reading and writing",
		file_ref_open(&g_file, _file_open_flag_read | _file_open_flag_write, &error) && error == _file_open_error_none);
	TEST_CHECK("files.cpp", "file_ref_write writes at the position", file_ref_write(&g_file, 100, data) && g_file.position == 100);
	test_fill(back, 0, sizeof(back));
	bool same = file_ref_read_at(&g_file, 10, 20, false, back);
	for (long i = 0; i < 20; i++)
		same = same && back[i] == data[10 + i];
	TEST_CHECK("files.cpp", "file_ref_read_at seeks and reads", same && g_file.position == 30);
	SetLastError(0);
	TEST_CHECK("files.cpp", "file_ref_read past the end fails with ERROR_HANDLE_EOF",
		!file_ref_read(&g_file, 100, back, true) && GetLastError() == ERROR_HANDLE_EOF && g_file.position == 100);
	TEST_CHECK("files.cpp", "file_ref_write_at writes at a position", file_ref_write_at(&g_file, 0, 4, "ABCD") && g_file.position == 4);
	TEST_CHECK("files.cpp", "file_ref_truncate ends the file", file_ref_truncate(&g_file, truncated_bytes));
	TEST_CHECK("files.cpp", "file_ref_close closes", file_ref_close(&g_file) && g_file.handle == 0);
	TEST_CHECK("files.cpp", "file_ref_size gives the size", file_ref_size(&g_file, &size) && size == truncated_bytes);
	FILETIME written, now;
	file_ref_clock_time(&now);
	TEST_CHECK("files.cpp", "file_ref_modified_time gives a time at or before now",
		file_ref_modified_time(&g_file, &written) && CompareFileTime(&written, &now) <= 0 && written.dwHighDateTime != 0);
}

/* append, and the open errors file_ref_open tells apart */
static void opens_and_says_why_not()
{
	s_file_location missing;
	dword error = 99;
	TEST_CHECK("files.cpp", "file_ref_open with append starts at the end",
		file_ref_open(&g_file, _file_open_flag_write | _file_open_flag_append, &error) && g_file.position == truncated_bytes);
	file_ref_close(&g_file);
	file_ref_create(&missing, false, "z:\\saves\\missing.bin");
	TEST_CHECK("files.cpp", "file_ref_open: a missing file is _file_open_error_file_not_found",
		!file_ref_open(&missing, _file_open_flag_read | _file_open_flag_silent, &error) && error == _file_open_error_file_not_found);
	file_ref_create(&missing, false, "z:\\nowhere\\missing.bin");
	TEST_CHECK("files.cpp", "file_ref_open: a missing folder is _file_open_error_path_not_found",
		!file_ref_open(&missing, _file_open_flag_read | _file_open_flag_silent, &error) && error == _file_open_error_path_not_found);
}

/* the folder search (file_search_list_files lists only files by default) */
static void lists_a_folder()
{
	file_ref_create(&g_second_bin, false, "z:\\saves\\second.bin");
	file_ref_create_on_disk(&g_second_bin);
	file_ref_create(&g_inner_folder, true, "z:\\saves\\inner");
	file_ref_create_on_disk(&g_inner_folder);
	long count = file_search_list_files(0, &g_directory, 8, g_list);
	bool named = false;
	for (long i = 0; i < count; i++)
		named = named || test_same(g_list[i].path, "z:\\saves\\data.bin");
	TEST_CHECK("file_search.cpp", "file_search_list_files lists the folder's two files", count == 2 && named);
	/* Files still count when the directories-only flag is also set. */
	const dword flags = _file_search_files_and_directories_flag | _file_search_directories_flag;
	count = file_search_list_files(flags, &g_directory, 8, g_list);
	TEST_CHECK("file_search.cpp", "file_search_list_files lists files and folders with flags 6", count == 3);
}

/* file_ref_delete sets the attributes before deleting a file and removes empty folders */
static void deletes()
{
	TEST_CHECK("files.cpp", "file_ref_delete deletes a file", file_ref_delete(&g_file) && !file_ref_exists(&g_file));
	file_ref_delete(&g_second_bin);
	file_ref_delete(&g_inner_folder);
	TEST_CHECK("files.cpp", "file_ref_delete removes an empty folder", file_ref_delete(&g_directory) && !file_ref_exists(&g_directory));
}

int main()
{
	test_own_root();
	makes_a_folder_and_a_file();
	writes_and_reads_back();
	opens_and_says_why_not();
	lists_a_folder();
	deletes();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
