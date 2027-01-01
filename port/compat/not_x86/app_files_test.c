/* Tests that shutdown closes two unfinished saves without replacing either old file.
   One save still has an open handle. The other still has a reference after CloseHandle. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../../runtime/runtime.h"
#include "../../runtime/save_files.h"

#define TEST_SAVE_FOLDER "1234ABCD"
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); } } while (0)
void port_app_files_close(void);
static int committed;
int port_parent_exists(const char *path) { return 1; }
void port_save_file_done(const char *path) { committed++; }
void port_save_file_failed(const char *path, enum port_game_step step) {}
void port_save_flush_names(const char *folder, char drive) {}
int port_save_file_signed(const char *path) { return 1; }
char *port_folder_names(const char *folder) { return calloc(1, 1); }
void port_save_say(const char *folder, const char *what) { abort(); }
void port_save_not_made_forget(void) {}
int port_save_bring_back(const char *path) { return 0; }
void port_drive_fault(char drive, int e, enum port_drive_use use) { abort(); }
void port_pack_file_fault(const char *host_path, int e) { abort(); }
int port_drive_lost(char drive, int e) { abort(); }
int port_drive_answers(char drive) { abort(); }
void port_drive_back(char drive) { abort(); }
char port_path_drive(const char *path) { return 'u'; }
const char *port_setting(const char *name) { return NULL; }
unsigned long port_host_process_id(void) { return (unsigned long)getpid(); }
int port_host_path(const char *path, char *out, size_t size)
{
	return snprintf(out, size, "./" TEST_SAVE_FOLDER "/%s", path) >= size;
}

static int begin_unfinished_save(const char *name, int keep_reference_after_close)
{
	char path[128];
	CHECK(!port_host_path(name, path, sizeof(path)));
	FILE *old = fopen(path, "w");
	CHECK(old && fputs("whole", old) >= 0 && !fclose(old));
	HANDLE handle = CreateFileA(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	struct port_file *file = port_handle_hold(handle, PORT_HANDLE_FILE);
	CHECK(file && file->side_target);
	int fd = file->descriptor;
	CHECK(write(fd, "part", 4) == 4);
	if (keep_reference_after_close)
		CHECK(CloseHandle(handle));
	else
		port_handle_drop(handle);
	return fd;
}

static void check_old(const char *name, int fd)
{
	char path[128], contents[16];
	CHECK(fcntl(fd, F_GETFD) == -1);
	CHECK(!port_host_path(name, path, sizeof(path)));
	FILE *old = fopen(path, "r");
	CHECK(old && fgets(contents, sizeof(contents), old) && !strcmp(contents, "whole"));
	fclose(old);
}

int main(void)
{
	CHECK(!mkdir(TEST_SAVE_FOLDER, 0700));
	CHECK(!close(creat(TEST_SAVE_FOLDER "/" PORT_SAVE_NAME_FILE, 0600)));
	int first = begin_unfinished_save("first", 0);
	int second = begin_unfinished_save("second", 1);
	port_app_files_close();
	check_old("first", first);
	check_old("second", second);
	CHECK(!committed);
	puts("PASS abandoned saves closed without replacing either file");
	return 0;
}
