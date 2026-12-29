/* port/runtime/host_windows_files.c: the host layer's calls on files on
   Windows: opening, deleting, reading at a place, a file's status and
   renaming. They follow POSIX's rules for a file that is open where the
   system can. Start at port_host_open. host_windows_names.c says what these
   calls have to deal with, and turns the paths into the system's own names.
   Built only for Windows. */

#ifdef _WIN32

#include "host_windows_files.h"

/* ---- the system's calls ---- */

PORT_IMPORT void __stdcall AcquireSRWLockShared(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockShared(void **lock);
PORT_IMPORT int __stdcall GetVolumeInformationByHandleW(void *file, unsigned short *name, unsigned long name_size,
	unsigned long *serial, unsigned long *longest_name, unsigned long *flags, unsigned short *system,
	unsigned long system_size);
PORT_IMPORT int __stdcall GetFileTime(void *file, uint64_t *creation, uint64_t *access, uint64_t *write);
PORT_IMPORT int __stdcall DeleteFileW(const unsigned short *path);
PORT_IMPORT int __stdcall MoveFileExW(const unsigned short *from, const unsigned short *to, unsigned long flags);
/* a change made to an open file, by the kind of change (Windows Vista and
   later; a kind the system or the file system does not know fails) */
PORT_IMPORT int __stdcall SetFileInformationByHandle(void *file, int kind, const void *data, unsigned long size);
/* a question about an open file, by the kind of question. The one kind asked for here gives the entry's attributes and its
   tag, which tells whether an entry with the mark of a link stands for another name (port_is_link) */
PORT_IMPORT int __stdcall GetFileInformationByHandleEx(void *file, int kind, void *data, unsigned long size);
#define PORT_ASK_TAG 9 /* FileAttributeTagInfo */
struct port_entry_tag
{
	unsigned long attributes, tag;
};
#define PORT_TAG_OF_ANOTHER_NAME 0x20000000ul /* the bit of a tag whose entry stands for another name (the name surrogate bit) */

PORT_IMPORT void __stdcall RtlSetLastWin32Error(unsigned long error);
PORT_IMPORT unsigned long __stdcall RtlNtStatusToDosError(long status);
/* a read with its place in the call, through ntdll.dll, since ReadFile is among the runtime's own names */
struct port_read_result
{
	intptr_t status;
	uintptr_t bytes;
};
PORT_IMPORT long __stdcall NtReadFile(void *file, void *event, void *routine, void *context, struct port_read_result *result,
	void *data, unsigned long size, const int64_t *offset, unsigned long *key);

/* ---- the C library's ---- */

FILE *__cdecl _fdopen(int handle, const char *mode);

/* struct _stat64, as the C library lays it out */
struct port_stat64
{
	unsigned int st_dev;
	unsigned short st_ino;
	unsigned short st_mode;
	short st_nlink;
	short st_uid;
	short st_gid;
	unsigned int st_rdev;
	int64_t st_size;
	int64_t st_atime;
	int64_t st_mtime;
	int64_t st_ctime;
};
int __cdecl _fstat64(int handle, struct port_stat64 *status);

/* ---- opening and deleting ---- */

/* More values for CreateFileW: a file that must not be there yet, the flags, and
   the right to ask for a status. host_windows_calls.h and host_windows_files.h
   have the others. */
#define PORT_MAKE_NEW 1ul
#define PORT_FILE_NORMAL 0x80ul
#define PORT_OPEN_LINK_ITSELF 0x00200000ul /* a link's own entry, not its file */
#define PORT_OPEN_FOLDER_TOO 0x02000000ul
#define PORT_ACCESS_STATUS 0x80ul /* what a file is, and no more */

/* the kinds of SetFileInformationByHandle used, and the words of a delete:
   delete, at once by POSIX's rule, a read-only file too */
#define PORT_CHANGE_END_OF_FILE 6
#define PORT_CHANGE_DELETE_EX 21
#define PORT_CHANGE_NAME_EX 22
#define PORT_DELETE_WORDS 0x13ul

/* Keeps an open, a status or another rename from finding a name empty while
   a rename moves the old file aside and puts the new one in its place.
   An open, a status and the first try at a rename hold it shared. The
   rename that moves the old file aside holds it alone.
   A delete holds it alone too. The system lets two threads mark one file
   deleted and tells both that they did it. By POSIX's rule the second
   finds nothing. */
static void *port_names_lock; /* SRWLOCK */

static int port_delete(const unsigned short *wide);
static int port_is_link(const unsigned short *wide, unsigned long attributes);

/* the C library's words for a handle it is given */
#define PORT_O_APPEND 0x0008
#define PORT_O_TEXT 0x4000

/* Opens the file and returns a C library file descriptor, or -1 on failure.
   Windows uses flags to open the file. descriptor_flags tells the C library
   how to handle the descriptor, including text, binary and append modes.
   The caller must truncate the file if requested. *made tells the caller
   whether the file is new, so port_opened_undo can remove it if a later
   step fails and leave the disk as it was. */
static int port_open_file_descriptor(const unsigned short *wide, int flags, int descriptor_flags, int *made)
{
	/* a file is emptied through its handle, which needs the right to write */
	unsigned long access = (flags & O_RDWR) ? PORT_ACCESS_READ | PORT_ACCESS_WRITE :
		(flags & O_WRONLY) ? PORT_ACCESS_WRITE : PORT_ACCESS_READ | ((flags & O_TRUNC) ? PORT_ACCESS_WRITE : 0);
	unsigned long disposition = !(flags & O_CREAT) ? PORT_OPEN_EXISTING : (flags & O_EXCL) ? PORT_MAKE_NEW :
		PORT_OPEN_ALWAYS;
	int tries = 0, descriptor;
	for (;;)
	{
		unsigned long error;
		void *file;
		AcquireSRWLockShared(&port_names_lock);
		file = CreateFileW(wide, access, PORT_SHARE_ALL, NULL, disposition, PORT_FILE_NORMAL, NULL);
		/* The last error counts after a success too. With PORT_OPEN_ALWAYS it is
		   PORT_THERE_ALREADY if the file was there before. */
		error = file == PORT_INVALID_HANDLE ? port_name_error() : RtlGetLastWin32Error();
		ReleaseSRWLockShared(&port_names_lock);
		if (file == PORT_INVALID_HANDLE)
		{
			if (port_try_again(error, &tries, (flags & O_CREAT) ? PORT_NAME_MADE : PORT_NAME_FOUND))
				continue;
			port_fails_with(error == PORT_NAME_GOING && (flags & O_CREAT) ? PORT_DENIED : error);
			return -1;
		}
		*made = disposition == PORT_MAKE_NEW || (disposition == PORT_OPEN_ALWAYS && error != PORT_THERE_ALREADY);
		descriptor = _open_osfhandle((intptr_t)file, descriptor_flags);
		if (descriptor < 0)
		{
			NtClose(file);
			if (*made)
				port_delete(wide);
			errno = EMFILE;
		}
		return descriptor;
	}
}

/* Close the descriptor and remove a newly created file, preserving the original error. */
static void port_opened_undo(const unsigned short *wide, int descriptor, int made)
{
	int e = errno;
	_close(descriptor);
	if (made)
		port_delete(wide);
	errno = e;
}

int port_host_open(const char *path, int flags, int mode)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int descriptor, made = 0;
	(void)mode;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	descriptor = port_open_file_descriptor(wide, flags, PORT_O_BINARY, &made);
	if (descriptor >= 0 && (flags & O_TRUNC) && !made && port_host_ftruncate(descriptor, 0) != 0)
	{
		port_opened_undo(wide, descriptor, made);
		return -1;
	}
	return descriptor;
}

/* a stream on a file opened by the layer's own rules: it may be deleted or
   replaced while the stream is open, and is tried again when it is held.
   The modes are C's: r, w or a, then in any order + (reading and writing),
   b (bytes as they are; without it a line ends with CR LF in the file), x
   (a new file only with w or a), and e and t, which change nothing here */
FILE *port_host_fopen(const char *path, const char *mode)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	char plain[4];
	int both = strchr(mode, '+') != NULL, bytes = strchr(mode, 'b') != NULL, length = 0;
	int flags, descriptor, made = 0;
	FILE *stream;
	if (*mode != 'r' && *mode != 'w' && *mode != 'a')
	{
		errno = EINVAL;
		return NULL;
	}
	flags = both ? O_RDWR : *mode == 'r' ? O_RDONLY : O_WRONLY;
	if (*mode != 'r')
		flags |= O_CREAT | (*mode == 'w' ? O_TRUNC : 0) | (strchr(mode, 'x') ? O_EXCL : 0);
	plain[length++] = *mode;
	if (both)
		plain[length++] = '+';
	if (bytes)
		plain[length++] = 'b';
	plain[length] = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return NULL;
	descriptor = port_open_file_descriptor(wide, flags,
		(bytes ? PORT_O_BINARY : PORT_O_TEXT) | (*mode == 'a' ? PORT_O_APPEND : 0), &made);
	if (descriptor < 0)
		return NULL;
	stream = _fdopen(descriptor, plain);
	if (!stream)
	{
		errno = EMFILE;
		port_opened_undo(wide, descriptor, made);
	}
	else if ((flags & O_TRUNC) && !made && port_host_ftruncate(descriptor, 0) != 0)
	{
		int e = errno;
		fclose(stream); /* closes the descriptor too */
		errno = e;
		stream = NULL;
	}
	return stream;
}

int port_host_ftruncate(int handle, long long size)
{
	void *file = (void *)_get_osfhandle(handle);
	int tries = 0;
	if (file == PORT_INVALID_HANDLE)
		return -1; /* errno: the C library's */
	while (!SetFileInformationByHandle(file, PORT_CHANGE_END_OF_FILE, &size, sizeof(size)))
	{
		unsigned long error = RtlGetLastWin32Error();
		if (!port_try_again(error, &tries, PORT_NAME_FOUND))
			return port_fails_with(error);
	}
	return 0;
}

int port_host_disk_fills_room(int handle)
{
	unsigned short system[16];
	void *file = (void *)_get_osfhandle(handle);
	return file != PORT_INVALID_HANDLE && GetVolumeInformationByHandleW(file, NULL, 0, NULL, NULL, NULL, system, 16) &&
		system[0] == 'F' && system[1] == 'A' && system[2] == 'T';
}

/* Tries to delete a file. Returns 1 on success, 0 on failure with the
   last error set, or -1 for a folder that is not a link.
   First try the POSIX rule, which frees the name at once even if someone
   has the file open. Otherwise use the older call that every file system
   supports. It refuses read-only files. If we clear the read-only mark,
   we save the original attributes in *unmarked so the caller can restore
   them if it gives up. */
static int port_delete_once(const unsigned short *wide, unsigned long *unmarked)
{
	unsigned long words = PORT_DELETE_WORDS;
	struct port_file_data data;
	void *file = CreateFileW(wide, PORT_ACCESS_DELETE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_LINK_ITSELF,
		NULL);
	if (file != PORT_INVALID_HANDLE)
	{
		int done = SetFileInformationByHandle(file, PORT_CHANGE_DELETE_EX, &words, sizeof(words));
		NtClose(file);
		if (done)
			return 1;
	}
	else if (RtlGetLastWin32Error() == PORT_NO_FILE || RtlGetLastWin32Error() == PORT_NO_FOLDER)
		return 0;
	if (GetFileAttributesExW(wide, 0, &data))
	{
		if ((data.attributes & PORT_FILE_IS_FOLDER) && !port_is_link(wide, data.attributes))
			return -1;
		if ((data.attributes & (PORT_FILE_READ_ONLY | PORT_FILE_IS_FOLDER)) == PORT_FILE_READ_ONLY &&
			SetFileAttributesW(wide, data.attributes & ~PORT_FILE_READ_ONLY))
			*unmarked = data.attributes;
	}
	return DeleteFileW(wide) != 0;
}

/* a file deleted, tried again while another program holds it: 0, or -1
   with errno set. Not called with the names' lock held */
static int port_delete(const unsigned short *wide)
{
	unsigned long unmarked = 0;
	int tries = 0;
	for (;;)
	{
		unsigned long error;
		int done;
		AcquireSRWLockExclusive(&port_names_lock);
		done = port_delete_once(wide, &unmarked);
		error = port_name_error();
		ReleaseSRWLockExclusive(&port_names_lock);
		if (done > 0)
			return 0;
		if (done < 0)
		{
			errno = EISDIR;
			return -1;
		}
		/* a second delete of a name on its way out finds nothing */
		if (error != PORT_NAME_GOING && port_try_again(error, &tries, PORT_NAME_TAKEN))
			continue;
		if (unmarked)
			SetFileAttributesW(wide, unmarked); /* not deleted: its mark back */
		return port_fails_with(error);
	}
}

int port_host_unlink(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	return port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0 ? -1 : port_delete(wide);
}

/* all that a mode says of a file here is whether it may be written to */
int port_host_chmod(const char *path, unsigned int mode)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	struct port_file_data data;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	if (!GetFileAttributesExW(wide, 0, &data) || !SetFileAttributesW(wide, (mode & 0200) ?
		data.attributes & ~PORT_FILE_READ_ONLY : data.attributes | PORT_FILE_READ_ONLY))
		return port_fails_with(port_name_error());
	return 0;
}

/* ---- writing and reading ---- */

/* Writes up to size bytes and returns the number written, or -1 on failure.
   When the disk fills up, Wine's C library may report a partial write as
   a failure. It gives no byte count and may report an earlier system error
   such as "file not found". Clear that error before writing. If the write
   fails without a system error and the descriptor is valid, the change in
   file position gives the byte count. If the position does not advance,
   report that the disk is full. */
ssize_t port_host_write(int handle, const void *data, size_t size)
{
	const long long from = _lseeki64(handle, 0, SEEK_CUR);
	long long to;
	int written;
	RtlSetLastWin32Error(0);
	written = _write(handle, data, (unsigned int)size);
	if (written >= 0)
		return written;
	if (*__doserrno() != 0 || errno == EBADF)
		return port_host_io_failed(0);
	to = _lseeki64(handle, 0, SEEK_CUR);
	errno = ENOSPC;
	return from >= 0 && to > from ? (ssize_t)(to - from) : -1;
}

/* port_host_pwrite and port_host_pread run one at a time. Each moves the
   file's position and tries to put it back. port_host_read_at uses neither
   this lock nor the saved position. */
static pthread_mutex_t port_offset_calls = PTHREAD_MUTEX_INITIALIZER;

/* Seek under the lock and return the old position, or release the lock and return -1 on failure. */
static off_t port_seek_for_io(int handle, off_t offset)
{
	off_t position;
	pthread_mutex_lock(&port_offset_calls);
	position = _lseeki64(handle, 0, SEEK_CUR);
	if (position >= 0 && _lseeki64(handle, offset, SEEK_SET) >= 0)
		return position;
	pthread_mutex_unlock(&port_offset_calls);
	return -1;
}

/* Put the position back before unlocking, keeping the error from the read or write. */
static void port_restore_position(int handle, off_t position)
{
	int e = errno;
	_lseeki64(handle, position, SEEK_SET);
	errno = e;
	pthread_mutex_unlock(&port_offset_calls);
}

ssize_t port_host_pwrite(int handle, const void *data, size_t size, off_t offset)
{
	off_t position = port_seek_for_io(handle, offset);
	ssize_t written;
	if (position < 0)
		return -1;
	written = write(handle, data, size);
	port_restore_position(handle, position);
	return written;
}

ssize_t port_host_pread(int handle, void *data, size_t size, off_t offset)
{
	off_t position = port_seek_for_io(handle, offset);
	ssize_t got;
	if (position < 0)
		return -1;
	got = read(handle, data, size);
	port_restore_position(handle, position);
	return got;
}

ssize_t port_host_read_at(int handle, void *data, size_t size, off_t offset)
{
	enum { END_OF_FILE = (int)0xc0000011 };
	struct port_read_result result = {0, 0};
	void *file = (void *)_get_osfhandle(handle);
	const int64_t place = offset;
	long status;
	if (file == PORT_INVALID_HANDLE)
		return -1; /* errno: the C library's */
	status = NtReadFile(file, NULL, NULL, NULL, &result, data, (unsigned long)size, &place, NULL);
	if (status >= 0)
		return (ssize_t)result.bytes;
	return status == END_OF_FILE ? 0 : port_fails_with(RtlNtStatusToDosError(status));
}

/* ---- a file's status ---- */

int port_query_file_data(const unsigned short *wide, struct port_open_file_data *data)
{
	void *file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_FOLDER_TOO, NULL);
	int good;
	if (file == PORT_INVALID_HANDLE)
		return 0;
	good = GetFileInformationByHandle(file, data);
	NtClose(file);
	return good;
}

/* a status from the C library's, with the last write time from the system
   itself (units; 0: not known, and the C library's whole seconds stand).
   The C library rounds the time down to a second; the game compares file
   times exactly (its font table's with the one in its preferences), and the
   Linux build gives them in units of 100 ns too, so one file has one time
   to the game whichever build looks at it. */
static void port_status_from(struct stat *status, const struct port_stat64 *host, uint64_t units)
{
	status->st_mode = host->st_mode;
	status->st_size = host->st_size;
	status->st_mtim.tv_sec = host->st_mtime;
	status->st_mtim.tv_nsec = 0;
	if (units)
		port_time_from_units(&status->st_mtim, units);
}

/* the status of the file a link names: the link's own entry says nothing
   of it, so the file is opened, for its status alone (a folder too), and
   asked. 0 when that fails, the last error set */
static int port_link_status(const unsigned short *wide, struct port_file_data *data)
{
	struct port_open_file_data of_file;
	if (!port_query_file_data(wide, &of_file))
		return 0;
	data->attributes = of_file.attributes;
	data->write[0] = of_file.write[0];
	data->write[1] = of_file.write[1];
	data->size_high = of_file.size_high;
	data->size_low = of_file.size_low;
	return 1;
}

/* Whether an entry is a link, which stands for another name. ATTRIBUTES are
   the entry's own. A service that keeps files the same on several PCs, such
   as OneDrive, gives the mark of a link to plain files and folders too, with
   a tag of its own. An entry that cannot be asked counts as a link. */
static int port_is_link(const unsigned short *wide, unsigned long attributes)
{
	struct port_entry_tag entry;
	void *file;
	int asked;
	if (!(attributes & PORT_FILE_IS_MARKED))
		return 0;
	file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING,
		PORT_OPEN_LINK_ITSELF | PORT_OPEN_FOLDER_TOO, NULL);
	if (file == PORT_INVALID_HANDLE)
		return 1;
	asked = GetFileInformationByHandleEx(file, PORT_ASK_TAG, &entry, sizeof(entry));
	NtClose(file);
	return !asked || (entry.tag & PORT_TAG_OF_ANOTHER_NAME) != 0;
}

/* Gets the status of the file itself ("Status" in host_windows_names.c) or
   of the link's own entry. The path and its final zero must fit in PORT_HOST_WIDE_SIZE
   bytes before conversion to wide characters. An open can accept more
   bytes if they fit after conversion. This call strips trailing separators
   except at the root, even after a file's name where Linux's stat refuses
   them. */
static int port_name_status(const char *path, struct stat *status, int of_the_link)
{
	char trimmed[PORT_HOST_WIDE_SIZE];
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	const size_t length = strlen(path);
	struct port_file_data data;
	unsigned long error = 0;
	int is_link = 0;
	if (length >= sizeof(trimmed))
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	memcpy(trimmed, path, length + 1);
	port_drop_last_separators(trimmed);
	if (port_host_wide_name(trimmed, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	AcquireSRWLockShared(&port_names_lock);
	if (!GetFileAttributesExW(wide, 0 /* the standard block */, &data))
		error = port_name_error();
	else if (of_the_link)
		is_link = port_is_link(wide, data.attributes);
	else if ((data.attributes & PORT_FILE_IS_MARKED) && !port_link_status(wide, &data))
		error = port_name_error();
	ReleaseSRWLockShared(&port_names_lock);
	if (error)
		return port_fails_with(error);
	status->st_mode = (data.attributes & PORT_FILE_IS_FOLDER) ? S_IFDIR | 0777 :
		S_IFREG | ((data.attributes & PORT_FILE_READ_ONLY) ? 0444 : 0666);
	status->st_size = (data.attributes & PORT_FILE_IS_FOLDER) ? 0 :
		(int64_t)(((uint64_t)data.size_high << 32) | data.size_low);
	if (is_link)
		status->st_mode = S_IFLNK | 0777;
	port_time_from_units(&status->st_mtim, ((uint64_t)data.write[1] << 32) | data.write[0]);
	return 0;
}

int port_host_stat(const char *path, struct stat *status)
{
	return port_name_status(path, status, 0);
}

/* what tells a link to a folder from the folder: a tree is removed without
   what its links lead to (save_renames.c) */
int port_host_lstat(const char *path, struct stat *status)
{
	return port_name_status(path, status, 1);
}

int port_host_fstat(int handle, struct stat *status)
{
	struct port_stat64 host;
	uint64_t units = 0;
	if (_fstat64(handle, &host) != 0)
		return -1;
	if (!GetFileTime((void *)_get_osfhandle(handle), NULL, NULL, &units))
		units = 0;
	port_status_from(status, &host, units);
	return 0;
}

/* ---- renaming ---- */

/* a rename by the system's words (FILE_RENAME_INFO): how, a folder's
   handle (none), the new name's length in bytes and the
   name. Its three flags: a file there is replaced, by POSIX's rule (open or
   not; who has it open keeps it), a read-only one too */
struct port_new_name
{
	unsigned long flags;
	void *root;
	unsigned long bytes;
	unsigned short name[PORT_HOST_WIDE_SIZE];
};
#define PORT_RENAME_FLAGS 0x43ul
#define PORT_MOVEFILE_REPLACE_EXISTING 0x1

/* Renames a file over an open file where POSIX rename is unavailable
   (older Windows, a memory stick's file system, Wine). Returns 0 on
   success or the system's error on failure.
   An open file can move within its own folder. This call moves the old
   file aside and puts the new one in its place. If the second move fails,
   the call tries to put the old file back. If the second move succeeds,
   the call tries to delete the old file and ignores any error from that
   delete.
   The exclusive names lock keeps port_host_open, port_host_fopen,
   port_host_stat and port_host_lstat out during the moves. Other calls
   that bypass the lock and other programs can see the gap.
   If the program stops between moves, or restoration or deletion fails,
   the old file can remain under its other name ("port~", 8 hex digits,
   ".old"). The digits hold the low 24 bits of the thread's ID and a
   count. A file at that name may be replaced. The count wraps after
   256 tries. If a file is still open and cannot be replaced, the call
   tries the next name. */
static __attribute__((noinline)) unsigned long port_rename_aside(const unsigned short *from, const unsigned short *to)
{
	static const char digits[] = "0123456789abcdef", before[] = "port~", after[] = ".old";
	static unsigned long count;
	/* Count the final zero of after only. */
	enum { ASIDE_DIGITS = 8, ASIDE_ROOM = sizeof(before) - 1 + ASIDE_DIGITS + sizeof(after) };
	unsigned short aside[PORT_HOST_WIDE_SIZE + ASIDE_ROOM];
	struct port_file_data data;
	unsigned long number, error = 0;
	int i, folder = 0, length, place, restore_retries = 0, names_tried = 0;
	for (i = 0; to[i]; i++)
	{
		aside[i] = to[i];
		if (port_separator(to[i]) || (i == 1 && to[i] == ':'))
			folder = i + 1;
	}
	length = folder;
	for (i = 0; before[i]; i++)
		aside[length++] = (unsigned char)before[i];
	place = length;
	length += ASIDE_DIGITS;
	for (i = 0; after[i]; i++)
		aside[length++] = (unsigned char)after[i];
	aside[length] = 0;
	for (;;)
	{
		number = port_host_thread_id() << 8 | (__atomic_add_fetch(&count, 1, __ATOMIC_RELAXED) & 0xff);
		for (i = 0; i < ASIDE_DIGITS; i++)
			aside[place + i] = (unsigned char)digits[(number >> (4 * (ASIDE_DIGITS - 1 - i))) & 15];
		AcquireSRWLockExclusive(&port_names_lock);
		if (MoveFileExW(to, aside, PORT_MOVEFILE_REPLACE_EXISTING))
			break;
		error = RtlGetLastWin32Error();
		ReleaseSRWLockExclusive(&port_names_lock);
		/* the name is taken, or no file has it and it is the move itself that
		   fails */
		if (++names_tried == 256 || (!GetFileAttributesExW(aside, 0, &data) && RtlGetLastWin32Error() == PORT_NO_FILE))
			return error;
	}
	error = 0;
	if (!MoveFileExW(from, to, 0))
	{
		error = RtlGetLastWin32Error();
		/* tried again while another program holds it: without this the
		   file would be lost from its name */
		while (!MoveFileExW(aside, to, 0) && port_try_again(RtlGetLastWin32Error(), &restore_retries, PORT_NAME_TAKEN))
			;
	}
	ReleaseSRWLockExclusive(&port_names_lock);
	if (!error)
		port_delete(aside);
	return error;
}

/* one try at a rename: by POSIX's rule through the file's own handle; else
   by the system's plain call, which every file system has. Access denied
   with a file at the new name asks the caller to move it aside. To another
   drive it fails, as on Linux (EXDEV). 0, a system error or a PORT_NAME_ code */
static unsigned long port_rename_once(const unsigned short *from, const struct port_new_name *to)
{
	struct port_file_data data, source;
	unsigned long error;
	int done, there;
	void *file = CreateFileW(from, PORT_ACCESS_DELETE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING,
		PORT_OPEN_LINK_ITSELF | PORT_OPEN_FOLDER_TOO, NULL);
	if (file == PORT_INVALID_HANDLE)
	{
		error = port_name_error();
		return error == PORT_NAME_GOING ? PORT_NO_FILE : error;
	}
	done = SetFileInformationByHandle(file, PORT_CHANGE_NAME_EX, to,
		(unsigned long)offsetof(struct port_new_name, name) + to->bytes + sizeof(to->name[0]));
	NtClose(file);
	if (done)
		return 0;
	/* a folder does not take a file's name (ENOTDIR): it would go in by the
	   way aside, and the file be deleted */
	there = GetFileAttributesExW(to->name, 0, &data);
	if (there && !(data.attributes & PORT_FILE_IS_FOLDER) && GetFileAttributesExW(from, 0, &source) &&
		(source.attributes & PORT_FILE_IS_FOLDER))
		return PORT_NOT_A_FOLDER;
	if (MoveFileExW(from, to->name, PORT_MOVEFILE_REPLACE_EXISTING))
		return 0;
	error = port_name_error();
	if (error != PORT_DENIED || !there)
		return error;
	return (data.attributes & PORT_FILE_IS_FOLDER) ? PORT_NAME_IS_FOLDER : PORT_NAME_ASIDE;
}

/* Converts the destination path and renames the source, retrying temporary
   failures and moving the destination aside when necessary. Returns 0 on
   success or -1 with errno set. The caller converts the source separately
   because both paths in one stack frame would exceed 4 KB. For a larger
   frame the compiler calls a stack probe (_chkstk). noinline keeps the two
   frames apart. */
static __attribute__((noinline)) int port_rename_from(const unsigned short *from, const char *to)
{
	struct port_new_name name;
	unsigned long error;
	int tries = 0;
	if (port_host_wide_name(to, name.name, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	name.flags = PORT_RENAME_FLAGS;
	name.root = NULL;
	for (name.bytes = 0; name.name[name.bytes / 2]; name.bytes += 2)
		;
	for (;;)
	{
		AcquireSRWLockShared(&port_names_lock);
		error = port_rename_once(from, &name);
		ReleaseSRWLockShared(&port_names_lock);
		if (error == PORT_NAME_ASIDE)
			error = port_rename_aside(from, name.name);
		if (!error)
			return 0;
		if (!port_try_again(error, &tries, PORT_NAME_TAKEN))
			return port_fails_with(error == PORT_NAME_GOING ? PORT_DENIED : error);
	}
}

/* Keep the two wide paths in separate frames as in port_rename_from.
   With no flags MoveFileExW refuses to replace an existing name. */
static __attribute__((noinline)) int port_move_folder_from(const unsigned short *from, const char *to)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	if (port_host_wide_name(to, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	return MoveFileExW(from, wide, 0) ? 0 : port_fails_with(port_name_error());
}

int port_host_move_folder(const char *from, const char *to)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	if (port_host_wide_name(from, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	return port_move_folder_from(wide, to);
}

int port_host_rename(const char *from, const char *to)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	struct stat status;
	if (strcmp(from, to) == 0)
		return port_host_stat(from, &status); /* to its own name: nothing to do */
	if (port_host_wide_name(from, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	return port_rename_from(wide, to);
}

#endif
