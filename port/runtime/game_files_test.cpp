/* port/runtime/game_files_test.cpp: the game's own file layer on the
   runtime. test.py links this with the game's files.cpp (file references:
   create, open, read, write, seek, truncate, size, time, close, delete) and
   unknown_136770.cpp (paths and the folder search), compiled as the game's
   objects are, so each check runs the game's code, which calls the runtime
   the way the game does. It needs the compiler layer's C headers (the
   game's files include <string.h>). */

#include "test.h"
#include "test_root.h"
#include "files.h"

/* unknown_136770.cpp's own types and the listing call */
struct file_reference_data
{
	dword signature;
	word flags;
	word unknown06;
	char path[256];
	byte unknown108[8];
};
long function_136770(dword flags, file_reference_data *directory, long maximum_count, file_reference_data *files);

static s_type_acf665 g_directory;
static s_type_acf665 g_file;
static s_type_acf665 g_other;
static file_reference_data g_list[8];

int main()
{
	test_own_root();
	char data[100], back[100];
	dword error = 99;
	dword size = 0;
	for (long i = 0; i < 100; i++)
		data[i] = (char)(i * 3 + 1);

	/* a folder, then a file in it (function_1367d0 creates either) */
	file_ref_create(&g_directory, true, "z:\\saves");
	TEST_CHECK("files.cpp", "function_1367d0 makes a folder", function_1367d0(&g_directory));
	TEST_CHECK("files.cpp", "function_1368f0 finds it", function_1368f0(&g_directory));
	file_ref_create(&g_file, false, "z:\\saves\\data.bin");
	TEST_CHECK("files.cpp", "function_1368f0: a missing file does not exist", !function_1368f0(&g_file));
	TEST_CHECK("files.cpp", "function_1367d0 makes an empty file", function_1367d0(&g_file) && function_1368f0(&g_file));

	/* open, write, read back */
	TEST_CHECK("files.cpp", "function_136970 opens for reading and writing",
		function_136970(&g_file, _file_open_flag_read | _file_open_flag_write, &error) && error == _file_open_error_none);
	TEST_CHECK("files.cpp", "function_136d00 writes at the position", function_136d00(&g_file, 100, data) && g_file.position == 100);
	test_fill(back, 0, sizeof(back));
	bool same = file_ref_read_at(&g_file, 10, 20, false, back);
	for (long i = 0; i < 20; i++)
		same = same && back[i] == data[10 + i];
	TEST_CHECK("files.cpp", "file_ref_read_at seeks and reads", same && g_file.position == 30);
	SetLastError(0);
	TEST_CHECK("files.cpp", "file_ref_read past the end fails with ERROR_HANDLE_EOF",
		!file_ref_read(&g_file, 100, back, true) && GetLastError() == ERROR_HANDLE_EOF && g_file.position == 100);
	TEST_CHECK("files.cpp", "file_ref_write_at writes at a position", file_ref_write_at(&g_file, 0, 4, "ABCD") && g_file.position == 4);
	TEST_CHECK("files.cpp", "file_ref_truncate ends the file", file_ref_truncate(&g_file, 50));
	TEST_CHECK("files.cpp", "function_136bb0 closes", function_136bb0(&g_file) && g_file.handle == 0);
	TEST_CHECK("files.cpp", "file_ref_size gives the size", file_ref_size(&g_file, &size) && size == 50);
	FILETIME written, now;
	file_ref_clock_time(&now);
	TEST_CHECK("files.cpp", "file_ref_modified_time gives a time at or before now",
		file_ref_modified_time(&g_file, &written) && CompareFileTime(&written, &now) <= 0 && written.dwHighDateTime != 0);

	/* append, and the open errors function_136970 tells apart */
	TEST_CHECK("files.cpp", "function_136970 with append starts at the end",
		function_136970(&g_file, _file_open_flag_write | _file_open_flag_append, &error) && g_file.position == 50);
	function_136bb0(&g_file);
	file_ref_create(&g_other, false, "z:\\saves\\missing.bin");
	TEST_CHECK("files.cpp", "function_136970: a missing file is _file_open_error_file_not_found",
		!function_136970(&g_other, _file_open_flag_read | _file_open_flag_silent, &error) && error == _file_open_error_file_not_found);
	file_ref_create(&g_other, false, "z:\\nowhere\\missing.bin");
	TEST_CHECK("files.cpp", "function_136970: a missing folder is _file_open_error_path_not_found",
		!function_136970(&g_other, _file_open_flag_read | _file_open_flag_silent, &error) && error == _file_open_error_path_not_found);

	/* the folder search (function_136770 lists the files, not the folders) */
	file_ref_create(&g_other, false, "z:\\saves\\second.bin");
	function_1367d0(&g_other);
	file_ref_create(&g_other, true, "z:\\saves\\inner");
	function_1367d0(&g_other);
	long count = function_136770(0, (file_reference_data *)&g_directory, 8, g_list);
	bool named = false;
	for (long i = 0; i < count; i++)
		named = named || test_same(g_list[i].path, "z:\\saves\\data.bin");
	TEST_CHECK("unknown_136770.cpp", "function_136770 lists the folder's two files", count == 2 && named);
	count = function_136770(4 | 2, (file_reference_data *)&g_directory, 8, g_list);
	TEST_CHECK("unknown_136770.cpp", "function_136770 lists files and folders with flags 6", count == 3);

	/* delete (file_ref_delete sets the attributes, then deletes) */
	TEST_CHECK("files.cpp", "file_ref_delete deletes a file", file_ref_delete(&g_file) && !function_1368f0(&g_file));
	file_ref_create(&g_other, false, "z:\\saves\\second.bin");
	file_ref_delete(&g_other);
	file_ref_create(&g_other, true, "z:\\saves\\inner");
	file_ref_delete(&g_other);
	TEST_CHECK("files.cpp", "file_ref_delete removes an empty folder", file_ref_delete(&g_directory) && !function_1368f0(&g_directory));

	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
