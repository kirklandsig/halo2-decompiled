/* A small disk for save_renames_order_test.py. All paths, including the
   ones returned to the game, go through the runtime. No host files or
   sockets. One clock tick for all files, on a disk too small for a reserve. */
#define _GNU_SOURCE
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <time.h>
#define PORT_SAVE_CAMPAIGN_FILE "auxilary.bin"

enum { BODY = 80, SIZE = BODY + 20, ENTRIES = 28 };
struct entry
{
	char path[56];
	int folder, size;
	unsigned char data[SIZE];
};
static struct entry disk[ENTRIES];
static struct descriptor
{
	struct entry *file;
	int position, dead;
} opened[8];
static int calls, pull, slow, away, full, fresh;
static int interrupted, torn;
/* On a separate saves disk fail one call or stay away until the next lookup.
   A failed read can leave the next lookup seeing no file. */
static int disk_error, through, missing_name, trials, warning, busy;
static int fail_mark, fail_search, fail_root, stay, disconnected;
/* A folder whose files another program holds: nothing in it can be renamed
   or removed, and its campaign cannot be opened either. */
static const char *held;
/* A folder whose main file another program has for itself from one host call
   up to another, and again from a third one on: it cannot be opened, renamed
   or removed then. */
static const char *scanned;
static int scan_from, scan_until, scan_again, scan_calls;
static int flush_fault; /* Instead of the hold, each flush of that file fails with this error. */
static int fail_look; /* The next look at the marker of an old save gets no answer. */
static int lost(void);
static int swapped; /* A disk that goes comes back as another one. */
static int come_back(void);

/* Lose every open descriptor just before one host call. A quick return
   fails one call. A slow return shows folders until the real wait in
   lost_files.c, or the end of the step if nothing noticed the loss. */
static int missing(int folder)
{
	if (through && calls >= pull && calls < through)
	{
		calls++;
		errno = ENOENT;
		return -1;
	}
	if (away && !slow)
		away = 0;
	if (++calls == pull)
	{
		away = 1;
		for (int i = 0; i < 8; i++)
			if (opened[i].file)
				opened[i].dead = 1;
	}
	if (!away || (slow && folder))
		return 0;
	errno = disk_error ? disk_error : slow ? ENOENT : EIO;
	return -1;
}

static int fail(int error)
{
	errno = error;
	return -1;
}

static int is_in(const char *folder, const char *path)
{
	size_t n = folder ? strlen(folder) : 0;
	return n && !strncmp(folder, path, n) && path[n] == '/';
}

static int is_scanned(const char *path)
{
	return is_in(scanned, path) && strstr(path, "/profile") &&
		((calls >= scan_from && calls < scan_until) || calls >= scan_again);
}

/* Does another program keep this file from being renamed or removed? */
static int is_held(const char *path)
{
	return is_in(held, path) || (is_scanned(path) && !flush_fault);
}

/* A raw look at the disk, also for the checks while the game cannot see it. */
static struct entry *find(const char *path)
{
	for (int i = 0; i < ENTRIES; i++)
		if (!strcmp(path, disk[i].path))
			return &disk[i];
	return NULL;
}

static struct entry *add(const char *path, int folder)
{
	struct entry *file = find("");
	assert(file && strlen(path) < sizeof(file->path));
	strcpy(file->path, path);
	file->folder = folder;
	return file;
}

/* Do not let a write succeed in a directory the port already removed. */
static int parent(const char *path)
{
	char folder[56];
	const char *slash = strrchr(path, '/');
	if (!slash)
		return 1;
	snprintf(folder, sizeof(folder), "%.*s", (int)(slash - path), path);
	struct entry *file = find(folder);
	return file && file->folder;
}

static int disk_open(const char *path, int flags, ...)
{
	struct entry *file = find(path);
	if (missing(file && file->folder))
		return -1;
	if (file && ((is_in(held, path) && strstr(path, PORT_SAVE_CAMPAIGN_FILE)) || (is_scanned(path) && !flush_fault)))
		return fail(EACCES);
	if (!file)
	{
		if (!(flags & O_CREAT) || !parent(path))
			return fail(ENOENT);
		if (full)
			return fail(ENOSPC);
		file = add(path, 0);
	}
	else if ((flags & O_CREAT) && (flags & O_EXCL))
		return fail(EEXIST);
	if (flags & O_TRUNC)
	{
		file->size = 0;
		memset(file->data, 0, SIZE);
		interrupted |= lost();
	}
	for (int i = 0; i < 8; i++)
		if (!opened[i].file)
		{
			opened[i] = (struct descriptor){file};
			return i;
		}
	abort();
}

/* The kernel still knows a dead file's offset. Reads, writes and flushes fail. */
static int check_fd(int fd)
{
	assert(opened[fd].file);
	missing(0);
	return opened[fd].dead ? fail(disk_error ? disk_error : EIO) : 0;
}

static int disk_flush(int fd)
{
	const int result = check_fd(fd);
	return !result && flush_fault && is_scanned(opened[fd].file->path) ? fail(flush_fault) : result;
}

static int disk_close(int fd)
{
	int result = check_fd(fd);
	opened[fd] = (struct descriptor){0};
	return result;
}

static off_t disk_seek(int fd, off_t offset, int how)
{
	struct descriptor *d = &opened[fd];
	offset += how == SEEK_CUR ? d->position : how == SEEK_END ? d->file->size : 0;
	return offset < 0 ? fail(EINVAL) : (d->position = offset);
}

static ssize_t disk_pread(int fd, void *data, size_t size, off_t at)
{
	struct entry *file = opened[fd].file;
	if (check_fd(fd))
		return -1;
	if (at >= file->size)
		return 0;
	if (size > file->size - at)
		size = file->size - at;
	memcpy(data, file->data + at, size);
	return size;
}

static ssize_t disk_read(int fd, void *data, size_t size)
{
	ssize_t n = disk_pread(fd, data, size, opened[fd].position);
	if (n > 0)
		opened[fd].position += n;
	return n;
}

static int disk_length(int fd, off_t size)
{
	struct entry *file = opened[fd].file;
	if (check_fd(fd))
		return -1;
	assert(size >= 0 && size <= SIZE);
	if (full && (size > file->size || (torn && !size)))
		return fail(ENOSPC);
	memset(file->data + size, 0, SIZE - size);
	file->size = size;
	interrupted |= lost();
	return 0;
}

static ssize_t disk_write(int fd, const void *data, size_t size)
{
	struct descriptor *d = &opened[fd];
	size_t end = d->position + size;
	if (end > d->file->size ? disk_length(fd, end) : check_fd(fd))
		return -1;
	memcpy(d->file->data + d->position, data, size);
	d->position = end;
	interrupted |= lost();
	return size;
}

static int describe(struct entry *file, struct stat *status)
{
	if (!file)
		return fail(ENOENT);
	*status = (struct stat){.st_mode = (file->folder ? S_IFDIR : S_IFREG) | 0777, .st_size = file->size};
	if (fresh)
		status->st_mtim.tv_sec = time(NULL);
	return 0;
}

static int disk_stat(const char *path, struct stat *status)
{
	struct entry *file = find(path);
	if (fail_root && !strcmp(path, "u"))
	{
		fail_root--;
		disconnected = stay;
		return fail(disk_error);
	}
	if (fail_look && strstr(path, "savename.old-"))
	{
		fail_look = 0;
		return fail(EIO);
	}
	return missing(file && file->folder) ? -1 : describe(file, status);
}

static int disk_make(const char *path, int mode)
{
	if (missing(0))
		return -1;
	if (find(path))
		return fail(EEXIST);
	if (full)
		return fail(ENOSPC);
	add(path, 1);
	return 0;
}

static int child(const char *folder, const char *path)
{
	size_t n = strlen(folder);
	return !strncmp(folder, path, n) && path[n] == '/' && !strchr(path + n + 1, '/');
}

static int disk_remove(const char *path)
{
	struct entry *file = find(path);
	if (missing(0))
		return -1;
	if (!file)
		return fail(ENOENT);
	if (is_held(path))
		return fail(EACCES);
	if (file->folder)
		for (int i = 0; i < ENTRIES; i++)
			if (child(path, disk[i].path))
				return fail(ENOTEMPTY);
	memset(file, 0, sizeof(*file));
	interrupted |= lost();
	return 0;
}

static int disk_rename(const char *from, const char *to)
{
	struct entry *file = find(from), *other = find(to);
	if (fail_mark && strstr(to, "savename.old-"))
	{
		fail_mark--;
		disconnected = stay;
		missing_name = disk_error == ENOENT;
		return fail(disk_error);
	}
	if (missing(0))
		return -1;
	if (!file)
		return fail(ENOENT);
	if (is_held(from) || is_held(to))
		return fail(EACCES);
	if (!parent(to))
		return fail(ENOENT);
	if (full && !other && strlen(to) > strlen(from))
		return fail(ENOSPC);
	if (other)
		memset(other, 0, sizeof(*other));
	assert(!file->folder && strlen(to) < sizeof(file->path));
	memset(file->path, 0, sizeof(file->path));
	strcpy(file->path, to);
	interrupted |= lost();
	return 0;
}

/* Directory reads are never nested. While the folders alone are back
   a search in a save sees an empty directory. */
static int cursor;
static DIR *disk_folder(const char *path)
{
	struct entry *file = find(path);
	if (fail_search && !strcmp(path, "u") && !--fail_search)
	{
		disconnected = stay;
		missing_name = disk_error == ENOENT;
		errno = disk_error;
		return NULL;
	}
	if (missing(1))
		return NULL;
	if (!file || !file->folder)
	{
		errno = file ? ENOTDIR : ENOENT;
		return NULL;
	}
	cursor = 0;
	return (DIR *)file;
}

static struct dirent *disk_next(DIR *dir)
{
	static struct dirent result;
	if (missing(1))
		return NULL;
	while (cursor < ENTRIES)
	{
		struct entry *file = &disk[cursor++];
		if ((!away || file->folder) && child(((struct entry *)dir)->path, file->path))
		{
			strcpy(result.d_name, strrchr(file->path, '/') + 1);
			return &result;
		}
	}
	return NULL;
}

/* Half a second goes by at each look at the clock, so that the runtime
   loses its patience with a held file at once. The date is the real one. */
static int test_clock(clockid_t clock, struct timespec *now)
{
	static long looks;
	*now = (struct timespec){0};
	if (clock == CLOCK_REALTIME)
		now->tv_sec = time(NULL);
	else
	{
		looks++;
		now->tv_sec = looks / 2;
		now->tv_nsec = looks % 2 * 500000000;
	}
	return 0;
}

#define open disk_open
#define close(fd) disk_close(fd)
#define read disk_read
#define pread disk_pread
#define write disk_write
#define lseek disk_seek
#define fsync disk_flush
#define fchmod(fd, mode) check_fd(fd)
#define ftruncate disk_length
#define fallocate(fd, mode, start, size) check_fd(fd)
#define stat(path, s) disk_stat(path, s)
#define lstat disk_stat
#define fstat(fd, s) (check_fd(fd) ? -1 : describe(opened[fd].file, s))
#define statvfs(path, s) (-1)
#define mkdir disk_make
#define rmdir disk_remove
#define unlink disk_remove
#define rename disk_rename
#define renameat2(...) fail(EEXIST)
#define opendir disk_folder
#define readdir disk_next
#define closedir(dir) ((void)0)
#define nanosleep(t, rest) come_back()
#define clock_gettime test_clock
#define PORT_SYMBOL_NAMES_H
#define PORT_SYMBOL(name, symbol)
#include "files.c"
#include "saves.c"
#include "save_folders.c"
#include "save_contents.c"
#include "save_names.c"
#include "save_known.c"
#include "save_renames.c"
#include "save_search.c"
#include "save_full_disk.c"
#include "save_lost_disk.c"
#include "save_signatures.c"
#include "lost_files.c"
#undef close
#include "handles.c"
#include "errors.c"

/* Normally the three drives share a disk. In the delete tests only u:
   disappears. ENOENT indicates a lost drive only while its root is gone.
   The save root can always be locked. */
int port_drive_lost(char drive, int error)
{
	if (drive == 'u' && (missing_name || disconnected))
	{
		missing_name = 0;
		return 1;
	}
	return (away && !slow) || error == EIO || (disk_error && error == disk_error &&
		error != ENOENT && error != EACCES && error != ENOSPC && error != EDQUOT);
}
int port_drive_answers(char drive) { trials++; return !away && !(drive == 'u' && disconnected); }
void port_drive_back(char drive) {}
void port_drive_fault(char drive, int error, enum port_drive_use use) { warning = error; }
int port_host_path(const char *path, char *out, size_t size)
{
	if (!path || !*path)
		return fail(path ? ENOENT : EINVAL);
	assert(strlen(path) < size);
	strcpy(out, !strcmp(path, "u:\\") ? "u" : path);
	return 0;
}
char port_path_drive(const char *path) { return path && *path ? *path : 'd'; }
int port_parent_exists(const char *path) { return 1; }
int port_host_folder_lock(const char *path, intptr_t *lock) { *lock = 1; return 1; }
void port_host_folder_unlock(intptr_t lock) {}
int port_host_folder_identity(const char *path, uint64_t id[2]) { id[0] = id[1] = 1; return 0; }
unsigned long port_host_process_id(void) { return 1; }
void port_host_player_note(const char *prefix, const char *text) { busy += strstr(text, "no other program") != NULL; }
void port_pack_file_fault(const char *path, int e) {}
void port_work_begin(int work) {}
void port_work_end(void) {}
int port_disc_in_image(const char *path) { return 0; }
int port_disc_open(const char *path, struct port_disc_file *file) { abort(); }
unsigned long port_copy_length(const char *path) { return 0; }
int port_behind_open(const char *path, int file) { return -1; }
int port_copy_length_promised(struct port_file *file, off_t length) { return 0; }
void port_copy_promise(struct port_file *file) {}
void port_behind_move(struct port_file *file, int fd) { disk_close(file->descriptor); file->descriptor = fd; }
void port_behind_abandon(struct port_file *file) {}
void port_behind_add(HANDLE handle, struct port_file *file, DWORD size) {}
int port_behind_owed(struct port_file *file) { return 0; }
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds) { return 1; }
void port_file_time_store(FILETIME *t, uint64_t time) { t->dwLowDateTime = time; }
void port_make_folders(const char *folder) {}
long port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size) { abort(); }
DWORD port_promised_read(struct port_file *file, char *buffer, DWORD size) { return 0; }
