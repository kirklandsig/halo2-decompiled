/* save_order_test.py supplies the host calls that change the disk. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int (*call)(const char *, const char *, const char *, int, const void *, int);
static int result(int value)
{
	if (value >= 0)
		return value;
	errno = -value;
	return -1;
}
#define open(path, flags, ...) result(call("open", path, "", flags, NULL, 0))
#define write(fd, ptr, n) result(call("write", "", "", fd, ptr, n))
/* A reservation from the start of the file, with its length kept or changed. */
#define fallocate(fd, mode, at, n) result(call("reserve", (mode) == FALLOC_FL_KEEP_SIZE ? "keep" : "set", "", fd, NULL, (at) ? -1 : (n)))
#define fsync(fd) result(call("flush", "", "", fd, NULL, 0))
#define rename(from, to) result(call("rename", from, to, -1, NULL, 0))
#define unlink(path) result(call("unlink", path, "", -1, NULL, 0))
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#include "../files.c"
#include "../saves.c"
#include "../save_folders.c"
#include "../save_contents.c"
#include "../save_names.c"
#include "../save_known.c"
#include "../save_renames.c"
#include "../save_search.c"
#include "../save_full_disk.c"
#include "../save_lost_disk.c"
#include "../save_signatures.c"
#include "../handles.c"
#include "../errors.c"
#include "../settings.c"
const char *port_settings_place(void) { return NULL; }

/* One fixed drive. No disc, map copies, clock waits or removable devices. */
int port_host_path(const char *path, char *out, size_t size)
{
	return snprintf(out, size, "%s", !strcmp(path, "u:\\") ? "u" : path) < (int)size ? 0 : -1;
}
char port_path_drive(const char *path) { return *path; }
int port_parent_exists(const char *path) { return 1; }
int port_host_folder_lock(const char *path, intptr_t *lock) { *lock = 1; return 1; }
void port_host_folder_unlock(intptr_t lock) {}
int port_host_folder_identity(const char *path, uint64_t id[2]) { id[0] = id[1] = 1; return 0; }
unsigned long port_host_process_id(void) { return 1; }
void port_host_player_note(const char *prefix, const char *text) {}
static int reported;
void port_drive_fault(char drive, int e, enum port_drive_use use) { if (e == ENOSPC || e == EDQUOT) reported = drive; }
void port_pack_file_fault(const char *path, int e) {}
void port_name_waits(char drive) {}
int port_name_again(char drive, int e, int *tries) { return 0; }
/* ENODEV stands for the disk returning after the failed flush. */
int port_copies_waited(char drive, enum port_drive_use use) { return errno == ENODEV; }
int port_file_is_dead(const struct port_file *file) { return 0; }
int port_file_found_again(struct port_file *file, enum port_drive_use use) { return 0; }
void port_file_lasts(struct port_file *file, int flags) {}
int port_file_usable(struct port_file *file, enum port_drive_use use) { return 1; }
void port_file_wrote(struct port_file *file, const void *data, DWORD size) {}
void port_work_begin(int work) {}
void port_work_end(void) {}
int port_disc_in_image(const char *path) { return 0; }
unsigned long port_copy_length(const char *path) { return 0; }
int port_behind_open(const char *path, int file) { return -1; }
int port_copy_length_promised(struct port_file *file, off_t length) { return 0; }
void port_copy_promise(struct port_file *file) {}
void port_behind_abandon(struct port_file *file) {}
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size) {}
int port_behind_owed(struct port_file *file) { return 0; }
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds) { return seconds; }
void port_file_time_store(FILETIME *t, uint64_t time) { t->dwLowDateTime = time; }
void port_make_folders(const char *folder) {}

#define TEST __attribute__((visibility("default")))
static HANDLE writer[2];
TEST int finish(int i)
{
	HANDLE file = writer[i];
	writer[i] = NULL;
	return port_handle_close(file);
}

TEST void reset(__typeof__(call) callback)
{
	for (int i = 0; i < 2; i++)
		if (writer[i])
			finish(i);
	port_save_known_forget_all();
	call = callback;
	reported = 0;
}

TEST int begin(int i, const char *path)
{
	writer[i] = port_CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
	return writer[i] != INVALID_HANDLE_VALUE;
}

TEST int last_error(void) { return port_GetLastError(); }
TEST int position(void) { return port_SetFilePointer(writer[0], 0, NULL, 1); }
TEST int resize(int size)
{
	return port_SetFilePointer(writer[0], size, NULL, FILE_BEGIN) == (DWORD)size && port_SetEndOfFile(writer[0]);
}

static DWORD done;
TEST int written(void) { return done; }
TEST int piece(int i, int offset, const char *bytes, int size)
{
	done = 123;
	return port_SetFilePointer(writer[i], offset, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
		port_WriteFile(writer[i], bytes, size, &done, NULL) && done == (DWORD)size;
}

/* A listed save must lead the game back to the folder we searched. */
TEST int listed(const char *folder)
{
	XGAME_FIND_DATA data;
	char directory[PORT_PATH_SIZE];
	int result = port_save_fill("u:\\", "u", folder, &data);
	snprintf(directory, sizeof(directory), "u:\\%s\\", folder);
	if (result > 0 && (strcmp(data.wfd.cFileName, folder) || strcmp(data.szSaveGameDirectory, directory)))
		return -1;
	return result;
}
TEST int erase(const char *path) { return port_DeleteFileA(path); }
TEST int warning(void) { return reported; }
TEST void settings(void) { strcpy(port_settings_path, "u/settings.txt"); port_settings_start(); }
