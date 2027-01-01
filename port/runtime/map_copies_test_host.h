/* Native side of map_copies_order_test.py. Like linux/saves_test_calls.c,
   keep files and handles real. The game's file thread takes one turn at
   a time. The disk can refuse just that turn or all remaining turns. */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <unistd.h>

int fault, once, startup_read, held, read_body;

/* Refuse one operation or keep failing until the test repairs the disk. */
static int refuses(char op)
{
	if (fault != op && !(fault == 'F' && op == 'W'))
		return 0;
	errno = fault == 'F' ? ENOSPC : EIO;
	if (once)
		fault = 0;
	return 1;
}

#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#define fsync(fd) (refuses('D') ? -1 : 0)
#define read(fd, data, size) (refuses('R') ? -1 : read(fd, data, size))
#define write(fd, data, size) (held ? (errno = EACCES, -1) : refuses('W') ? -1 : write(fd, data, size))
#define unlink(name) (held ? (errno = EACCES, -1) : unlink(name))
#include "files.c"
#include "map_copies.c"
#include "map_packs.c"
#include "handles.c"
#include "errors.c"
#include "clock_threads.c"

/* Stand in for the two search results. The runtime resolves the game's
   names, including two identical leaf names in different packs. */
void packs(void)
{
	static struct port_packs found;
	assert(!unsetenv("HALO2_PORT_KEEP_COPIES"));
	port_packs = &found;
	strcpy(port_package_add(&found, "00000001", "first")->patch, "patch");
	strcpy(port_package_add(&found, "00000002", "second")->patch, "patch");
}

int port_host_path(const char *path, char *out, size_t size)
{
	size_t used = port_map_pack_path(path, out, size);
	if (!used)
		*out = 0;
	assert(strlen(out) + strlen(path + used) < size);
	strcat(out, path + used);
	return 0;
}

static int unreadable = -1;
int port_disc_open(const char *path, struct port_disc_file *file)
{
	struct stat s;
	file->descriptor = open(path, O_RDONLY);
	if (file->descriptor < 0)
		return -1;
	assert(!fstat(file->descriptor, &s));
	file->size = s.st_size;
	if ((startup_read == 1 && !strcmp(path, "n:\\cache003.map")) ||
		(startup_read == 2 && !strcmp(path, "first\\x.map")))
		unreadable = file->descriptor;
	return 0;
}

long port_disc_read(const struct port_disc_file *file, long long at, void *bytes, size_t size)
{
	if (at + size > PORT_COPY_HEADER)
		read_body = 1;
	if (file->descriptor == unreadable)
	{
		unreadable = -1;
		startup_read = 0;
		errno = EIO;
		return -1;
	}
	return pread(file->descriptor, bytes, size, at);
}

void port_disc_close(struct port_disc_file *file) { close(file->descriptor); }

/* The game keeps the slot handles open until exit. A restart forgets
   pending flush errors and recovers the lengths from the files alone. */
static struct port_file files[12];
static HANDLE handles[12];
static char names[12][PORT_PATH_SIZE];

void attach(int i, const char *name)
{
	struct port_file *file = &files[i];
	if (handles[i])
	{
		close(file->descriptor);
		port_handle_close(handles[i]);
	}
	memset(file, 0, sizeof(*file));
	port_host_path(name, names[i], PORT_PATH_SIZE);
	file->drive = port_path_drive(name);
	file->copy_length = port_copy_length(name);
	file->unbuffered = 1;
	file->descriptor = open(names[i], file->copy_length ? O_RDWR | O_CREAT : O_RDONLY, 0600);
	assert(file->descriptor >= 0);
	file->beside = file->descriptor;
	if (file->copy_length)
		port_copy_promise(file);
	handles[i] = port_handle_new(PORT_HANDLE_FILE, file, NULL);
}

int transfer(int i, int at, void *data, int n, int writing)
{
	DWORD count;
	assert(port_SetFilePointer(handles[i], at, NULL, FILE_BEGIN) == (DWORD)at);
	if (writing)
	{
		assert(files[i].copy_length);
		return port_WriteFile(handles[i], data, n, &count, NULL) ? count : 0;
	}
	return port_ReadFile(handles[i], data, n, &count, NULL) ? count : 0;
}

long length(int i) { return port_GetFileSize(handles[i], NULL); }
void flush(int i) { port_FlushFileBuffers(handles[i]); }
int owed(int i) { return files[i].owed; }

char port_path_drive(const char *path) { return *path; }
int port_root_folder(char *path, size_t size) { return -1; }
int port_host_program_folder(char *path, size_t size) { return -1; }
int port_disc_in_image(const char *path) { return 0; }
void port_pack_look(struct port_packs *found, const char *folder, const struct port_names *files, enum port_pack_fault why) { abort(); }
void port_pack_file_fault(const char *path, int e) {}
void port_drive_fault(char drive, int e, enum port_drive_use use) {}
void port_work_begin(int work) {}
void port_work_end(void) {}
int port_game_waits_long(void) { return 0; }
int port_host_fault_stack(void) { return 1; }
int port_file_found_again(struct port_file *file, enum port_drive_use use) { return 0; }
int port_file_usable(struct port_file *file, enum port_drive_use use) { return 1; }
void port_file_wrote(struct port_file *file, const void *data, DWORD size) {}
void port_file_flush_failed(struct port_file *file, int error) {}
int port_save_release_room(struct port_file *file) { return 0; }
int port_save_written_again(struct port_file *file) { return 0; }
void port_save_kept_write(struct port_file *file, const void *data, DWORD size) {}
int port_save_gathered_write(struct port_file *file, const void *data, DWORD size) { abort(); }
void port_shown(const char *path, char *out, size_t size) { abort(); }
