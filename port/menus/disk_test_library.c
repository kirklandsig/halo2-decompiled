/* port/menus/disk_test_library.c: a disk that fails or stops at a chosen step, for the
   tests of the player's saves (port/menus/saves.py).

   LD_PRELOAD puts this library ahead of the host's C library when the Linux
   program runs. Both are 32-bit. Start at step_begins() and step_ends().
   See write() for an example of a call between them.

   The library counts operations in the saves folder. It counts opening a file
   for writing, writing bytes, setting the length, reserving space, syncing and
   closing the file. It also counts creating a folder, removing a file or folder
   and renaming a file. On a full disk, a write can fail without changing
   the file or write only the bytes that fit in space already allocated.
   The steps come in the same order in every run of one script on one set of
   saves, so a step has a number.

     HALO2_MENUS_DISK       the folder (without it the library does nothing)
     HALO2_MENUS_DISK_LOG   a file with one line per step. Each line gives the
                            step number, operation, path within the folder,
                            size, status and time in milliseconds. A write
                            logs the requested size. The status is 0 on
                            success or an error message on failure.
                            A stop logs the step number, "stopped", "-",
                            and zeros for size, status and time
     HALO2_MENUS_DISK_KEEP  a folder: a copy of the saves as they are before
                            each step, in a folder with the step's number. A
                            program ended there leaves just that
     HALO2_MENUS_DISK_FULL  a step's number: from there on the disk is full.
                            A step that needs room fails, and no room is free
     HALO2_MENUS_DISK_STOP  a step's number: the program is killed before it

   A length set to more than a file has takes no room on most of a PC's file
   systems, so it succeeds on a full disk here too. The runtime then asks
   for room (fallocate). That request fails if the file needs more space
   than it already has allocated. The library writes its copies
   and log only to the destinations named above. It passes other writes
   outside the saves folder through to the C library. */

#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* A place is the path relative to the saves folder, with the folder prefix and following slash removed. */
#define FILES 4096 /* descriptors that can have a place */
#define PLACE 1024 /* the longest place, as the runtime's paths */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static const char *root, *keep;
static size_t root_length;
static int log_file = -1, step, full, stop, ready;
static char *places[FILES]; /* the place of each file open for writing */

static int (*real_open)(const char *, int, ...);
static ssize_t (*real_write)(int, const void *, size_t);
static ssize_t (*real_pwrite)(int, const void *, size_t, off64_t);
static int (*real_close)(int);
static int (*real_mkdir)(const char *, mode_t);
static int (*real_rmdir)(const char *);
static int (*real_unlink)(const char *);
static int (*real_rename)(const char *, const char *);
static int (*real_ftruncate)(int, off64_t);
static int (*real_fallocate)(int, int, off64_t, off64_t);
static int (*real_fsync)(int);
static int (*real_statvfs)(const char *, struct statvfs64 *);

static int number_of(const char *name)
{
	const char *value = getenv(name);
	return value ? atoi(value) : 0;
}

/* the settings and the C library's own calls, looked up at the first call */
static void get_ready(void)
{
	const char *log;
	pthread_mutex_lock(&lock);
	if (!ready)
	{
		*(void **)&real_open = dlsym(RTLD_NEXT, "open64");
		*(void **)&real_write = dlsym(RTLD_NEXT, "write");
		*(void **)&real_pwrite = dlsym(RTLD_NEXT, "pwrite64");
		*(void **)&real_close = dlsym(RTLD_NEXT, "close");
		*(void **)&real_mkdir = dlsym(RTLD_NEXT, "mkdir");
		*(void **)&real_rmdir = dlsym(RTLD_NEXT, "rmdir");
		*(void **)&real_unlink = dlsym(RTLD_NEXT, "unlink");
		*(void **)&real_rename = dlsym(RTLD_NEXT, "rename");
		*(void **)&real_ftruncate = dlsym(RTLD_NEXT, "ftruncate64");
		*(void **)&real_fallocate = dlsym(RTLD_NEXT, "fallocate64");
		*(void **)&real_fsync = dlsym(RTLD_NEXT, "fsync");
		*(void **)&real_statvfs = dlsym(RTLD_NEXT, "statvfs64");
		root = getenv("HALO2_MENUS_DISK");
		root_length = root ? strlen(root) : 0;
		keep = getenv("HALO2_MENUS_DISK_KEEP");
		full = number_of("HALO2_MENUS_DISK_FULL");
		stop = number_of("HALO2_MENUS_DISK_STOP");
		log = getenv("HALO2_MENUS_DISK_LOG");
		if (root && log)
			log_file = real_open(log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
		ready = 1;
	}
	pthread_mutex_unlock(&lock);
}

/* the place of PATH in the folder, or NULL when it is somewhere else */
static const char *place_of(const char *path)
{
	if (!root_length || !path || strncmp(path, root, root_length) != 0 || path[root_length] != '/')
		return NULL;
	return path + root_length + 1;
}

/* copies the folders and regular files under FROM to TO */
static void copy_folder(const char *from, const char *to)
{
	DIR *folder = opendir(from);
	struct dirent64 *entry;
	real_mkdir(to, 0777);
	while (folder && (entry = readdir64(folder)) != NULL)
	{
		char source_path[PLACE * 2], destination_path[PLACE * 2], bytes[4096];
		struct stat64 status;
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		snprintf(source_path, sizeof(source_path), "%s/%s", from, entry->d_name);
		snprintf(destination_path, sizeof(destination_path), "%s/%s", to, entry->d_name);
		if (lstat64(source_path, &status) != 0)
			continue;
		if (S_ISDIR(status.st_mode))
			copy_folder(source_path, destination_path);
		else if (S_ISREG(status.st_mode))
		{
			int in = real_open(source_path, O_RDONLY | O_CLOEXEC);
			int out = real_open(destination_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
			ssize_t n;
			while (in >= 0 && out >= 0 && (n = read(in, bytes, sizeof(bytes))) > 0)
				if (real_write(out, bytes, (size_t)n) != n)
					break;
			if (in >= 0)
				real_close(in);
			if (out >= 0)
				real_close(out);
		}
	}
	if (folder)
		closedir(folder);
}

/* A step begins, with the lock held until step_ends(): its number is counted,
   the saves are kept as they are, and the program is killed if it is the
   step to stop at. Gives 1 when the disk is full by now. */
static int step_begins(void)
{
	pthread_mutex_lock(&lock);
	step++;
	if (keep)
	{
		char to[PLACE];
		snprintf(to, sizeof(to), "%s/%04d", keep, step);
		copy_folder(root, to);
	}
	if (stop && step >= stop)
	{
		char line[64];
		int n = snprintf(line, sizeof(line), "%d\tstopped\t-\t0\t0\t0\n", step);
		if (log_file >= 0)
			real_write(log_file, line, (size_t)n);
		kill(getpid(), SIGKILL);
	}
	return full && step >= full;
}

/* The step is done: its line for the log, and the lock is free again. errno
   stays what the step left. */
static void step_ends(const char *what, const char *place, long long size, long long answer)
{
	int e = errno;
	char line[PLACE * 2];
	struct timespec now = {0, 0};
	int n;
	clock_gettime(CLOCK_MONOTONIC, &now);
	n = snprintf(line, sizeof(line), "%d\t%s\t%s\t%lld\t%s\t%lld\n", step, what, place, size,
		answer < 0 ? strerror(e) : "0", now.tv_sec * 1000LL + now.tv_nsec / 1000000);
	if (log_file >= 0)
		real_write(log_file, line, (size_t)n);
	pthread_mutex_unlock(&lock);
	errno = e;
}

int open64(const char *path, int flags, ...)
{
	const char *place;
	mode_t mode = 0;
	int file;
	if (flags & O_CREAT)
	{
		va_list more;
		va_start(more, flags);
		mode = (mode_t)va_arg(more, int);
		va_end(more);
	}
	get_ready();
	place = (flags & O_ACCMODE) == O_RDONLY ? NULL : place_of(path);
	if (!place)
		return real_open(path, flags, mode);
	if (step_begins() && (flags & O_CREAT) && access(path, F_OK) != 0)
	{
		errno = ENOSPC;
		file = -1;
	}
	else
		file = real_open(path, flags, mode);
	if (file >= 0 && file < FILES)
	{
		free(places[file]);
		places[file] = strdup(place);
	}
	step_ends(flags & O_TRUNC ? "open anew" : flags & O_CREAT ? "open or make" : "open", place, 0, file);
	return file;
}

/* the place a file open for writing has in the folder, or NULL */
static const char *written_place(int file)
{
	get_ready();
	return root_length && file >= 0 && file < FILES ? places[file] : NULL;
}

/* Return how many of the requested bytes fit at AT when the disk is full.
   A file system allocates whole blocks, so count the space already allocated
   to the file. Return -1 if the file status is unavailable or no space remains
   at AT. In the latter case set errno to ENOSPC. */
static ssize_t room_for(int file, size_t size, off64_t at)
{
	struct stat64 status;
	off64_t room;
	if (fstat64(file, &status) != 0)
		return -1;
	room = (off64_t)status.st_blocks * S_BLKSIZE - at;
	if (room <= 0)
	{
		errno = ENOSPC;
		return -1;
	}
	return room < (off64_t)size ? (ssize_t)room : (ssize_t)size;
}

/* Write the requested bytes. On a full disk, write only what fits in the
   space already allocated to the file. Only write needs to look up the
   current offset, and only on a full disk. pwrite64 uses its supplied
   offset without moving the file position. */
ssize_t write(int file, const void *bytes, size_t size)
{
	const char *place = written_place(file);
	ssize_t n;
	if (!place)
		return real_write(file, bytes, size);
	if (step_begins())
	{
		n = room_for(file, size, lseek64(file, 0, SEEK_CUR));
		if (n > 0)
			n = real_write(file, bytes, (size_t)n);
	}
	else
		n = real_write(file, bytes, size);
	step_ends("write", place, (long long)size, n);
	return n;
}

ssize_t pwrite64(int file, const void *bytes, size_t size, off64_t at)
{
	const char *place = written_place(file);
	ssize_t n;
	if (!place)
		return real_pwrite(file, bytes, size, at);
	if (step_begins())
	{
		n = room_for(file, size, at);
		if (n > 0)
			n = real_pwrite(file, bytes, (size_t)n, at);
	}
	else
		n = real_pwrite(file, bytes, size, at);
	step_ends("write", place, (long long)size, n);
	return n;
}

int ftruncate64(int file, off64_t size)
{
	const char *place = written_place(file);
	int answer;
	if (!place)
		return real_ftruncate(file, size);
	step_begins();
	answer = real_ftruncate(file, size);
	step_ends("set length", place, (long long)size, answer);
	return answer;
}

int fallocate64(int file, int mode, off64_t at, off64_t size)
{
	const char *place = written_place(file);
	int answer;
	if (!place)
		return real_fallocate(file, mode, at, size);
	if (step_begins() && room_for(file, (size_t)size, at) < (ssize_t)size)
	{
		errno = ENOSPC;
		answer = -1;
	}
	else
		answer = real_fallocate(file, mode, at, size);
	step_ends("take room", place, (long long)size, answer);
	return answer;
}

int fsync(int file)
{
	const char *place = written_place(file);
	int answer;
	if (!place)
		return real_fsync(file);
	step_begins();
	answer = real_fsync(file);
	step_ends("sync", place, 0, answer);
	return answer;
}

int close(int file)
{
	const char *place = written_place(file);
	int answer;
	if (!place)
		return real_close(file);
	step_begins();
	answer = real_close(file);
	places[file] = NULL;
	step_ends("close", place, 0, answer);
	free((char *)place);
	return answer;
}

int mkdir(const char *path, mode_t mode)
{
	const char *place;
	int answer;
	get_ready();
	place = place_of(path);
	if (!place || access(path, F_OK) == 0)
		return real_mkdir(path, mode);
	if (step_begins())
	{
		errno = ENOSPC;
		answer = -1;
	}
	else
		answer = real_mkdir(path, mode);
	step_ends("make folder", place, 0, answer);
	return answer;
}

int rmdir(const char *path)
{
	const char *place;
	int answer;
	get_ready();
	place = place_of(path);
	if (!place)
		return real_rmdir(path);
	step_begins();
	answer = real_rmdir(path);
	step_ends("remove folder", place, 0, answer);
	return answer;
}

int unlink(const char *path)
{
	const char *place;
	int answer;
	get_ready();
	place = place_of(path);
	if (!place)
		return real_unlink(path);
	step_begins();
	answer = real_unlink(path);
	step_ends("delete", place, 0, answer);
	return answer;
}

int rename(const char *from, const char *to)
{
	const char *place;
	int answer;
	get_ready();
	place = place_of(from);
	if (!place)
		return real_rename(from, to);
	step_begins();
	answer = real_rename(from, to);
	step_ends("rename", place, 0, answer);
	return answer;
}

int statvfs64(const char *path, struct statvfs64 *status)
{
	int answer;
	get_ready();
	answer = real_statvfs(path, status);
	if (answer == 0 && root_length && full && step >= full && strncmp(path, root, root_length) == 0)
		status->f_bavail = status->f_bfree = 0;
	return answer;
}
