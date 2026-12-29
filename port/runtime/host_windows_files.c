/* port/runtime/host_windows_files.c implements the host layer's file and
   folder calls on Windows. It uses wide paths, supports POSIX rules for
   open files where possible and lists folders through the C library.
   Built only for Windows.

   Start at "names" for the Windows rules these calls have to handle.
   Follow port_host_wide_name to see how a path reaches Windows and
   port_host_open to see how a Windows handle becomes a file descriptor. */

#ifdef _WIN32

#include "host_windows_calls.h"

/* ---- the system's calls ---- */

#define PORT_CODE_PAGE_UTF8 65001u
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT void __stdcall AcquireSRWLockShared(void **lock);
PORT_IMPORT void __stdcall ReleaseSRWLockShared(void **lock);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall GetVolumeInformationByHandleW(void *file, unsigned short *name, unsigned long name_size,
	unsigned long *serial, unsigned long *longest_name, unsigned long *flags, unsigned short *system,
	unsigned long system_size);

/* a file's attributes, times and size by its name (WIN32_FILE_ATTRIBUTE_DATA,
   36 bytes). Each time is two words, the low one first, since the system
   aligns the block to 4 bytes */
struct port_file_data
{
	unsigned long attributes;
	unsigned long creation[2], access[2], write[2];
	unsigned long size_high, size_low;
};
PORT_IMPORT int __stdcall GetFileAttributesExW(const unsigned short *path, int level, struct port_file_data *data);
/* the same of an open file or folder, and which one it is
   (BY_HANDLE_FILE_INFORMATION, 52 bytes): its disk's number and its own on
   that disk, in two halves */
struct port_open_file_data
{
	unsigned long attributes;
	unsigned long creation[2], access[2], write[2];
	unsigned long disk;
	unsigned long size_high, size_low;
	unsigned long names; /* how many it has */
	unsigned long number_high, number_low;
};
PORT_IMPORT int __stdcall GetFileInformationByHandle(void *file, struct port_open_file_data *data);
PORT_IMPORT int __stdcall GetFileTime(void *file, uint64_t *creation, uint64_t *access, uint64_t *write);
#define PORT_FILE_READ_ONLY 0x1ul  /* FILE_ATTRIBUTE_READONLY */
#define PORT_FILE_IS_FOLDER 0x10ul /* FILE_ATTRIBUTE_DIRECTORY */
#define PORT_FILE_IS_LINK 0x400ul  /* FILE_ATTRIBUTE_REPARSE_POINT */

/* files and folders by their wide names (below) */
PORT_IMPORT int __stdcall DeleteFileW(const unsigned short *path);
PORT_IMPORT int __stdcall CreateDirectoryW(const unsigned short *path, void *security);
PORT_IMPORT int __stdcall RemoveDirectoryW(const unsigned short *path);
PORT_IMPORT int __stdcall MoveFileExW(const unsigned short *from, const unsigned short *to, unsigned long flags);
PORT_IMPORT int __stdcall SetFileAttributesW(const unsigned short *path, unsigned long attributes);
PORT_IMPORT unsigned long __stdcall GetFullPathNameW(const unsigned short *path, unsigned long size,
	unsigned short *full, unsigned short **last);
/* a change made to an open file, by the kind of change (Windows Vista and
   later; a kind the system or the file system does not know fails) */
PORT_IMPORT int __stdcall SetFileInformationByHandle(void *file, int kind, const void *data, unsigned long size);
/* a question about an open file, by the kind of question. The one kind asked for here gives the entry's attributes and its
   tag, which tells whether an entry with the mark of a link stands for another name (port_is_another_name) */
PORT_IMPORT int __stdcall GetFileInformationByHandleEx(void *file, int kind, void *data, unsigned long size);
#define PORT_ASK_TAG 9 /* FileAttributeTagInfo */
struct port_entry_tag
{
	unsigned long attributes, tag;
};
#define PORT_TAG_OF_ANOTHER_NAME 0x20000000ul /* the bit of a tag whose entry stands for another name (the name surrogate bit) */

/* whether a byte is the first of a letter of two in the process's code page; never where that is UTF-8 */
PORT_IMPORT int __stdcall IsDBCSLeadByte(unsigned char byte);

PORT_IMPORT void __stdcall RtlSetLastWin32Error(unsigned long error);
/* the system's own word for the last failure, which tells apart what the
   last error does not (port_name_error, below) */
PORT_IMPORT long __stdcall RtlGetLastNtStatus(void);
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

int __cdecl _open_osfhandle(intptr_t file, int flags);
FILE *__cdecl _fdopen(int handle, const char *mode);

/* struct _stat64 and struct _wfinddata64_t, as the C library lays them out */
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

struct port_finddata64
{
	unsigned int attrib;
	int64_t time_create;
	int64_t time_access;
	int64_t time_write;
	int64_t size;
	unsigned short name[260];
};
intptr_t __cdecl _wfindfirst64(const unsigned short *pattern, struct port_finddata64 *data);
int __cdecl _wfindnext64(intptr_t handle, struct port_finddata64 *data);
int __cdecl _findclose(intptr_t handle);

/* ---- names ----

   What a Windows PC does with a file's name and Wine does not show (or
   shows only in part), and what the calls below do about it:

   - Letters. The runtime's paths are bytes, and the plain calls read them
     in the process's code page. A folder with a letter that page lacks (a
     user's name in another alphabet) cannot be named at all. The start-up's
     manifest asks for UTF-8 (windows/start_image.h), so the bytes can
     name every file; the calls here turn them into the system's own 16-bit
     names by that page. A Windows before version 1903 of 10 keeps its own
     page. In the Japanese and the Chinese ones the second byte of a letter
     can have the backslash's number, so a path's bytes are read letter by
     letter (port_host_letter_size).
   - Length. The system's plain form of a path ends at 260 characters (248
     for a folder that is made); Wine has no such limit. The form with
     "\\?\" in front takes 32,767. It is read as it is: whole from the
     drive, backslashes only, no "." or "..", so the path is put in order
     first.
   - Names. The plain form takes "con", "prn", "aux", "nul", "com1" to
     "com9" and "lpt1" to "lpt9", with any ending, for a device, and drops a
     dot or a space at a name's end. The longer form does neither.
   - Sharing. The C library's open lets no one delete the file or put
     another in its place while it is open; the game does not know such a
     rule, and Linux has none. The open here allows both, and the delete
     takes the name away at once (POSIX's rule) where the file system can.
   - Renames. The system's plain rename refuses to replace a file that is
     open, however it was opened. The rename here asks for POSIX's rule
     first (Windows 10 and later, on NTFS), and where that is not known
     moves the open file aside, puts the new one in its place and deletes
     the old one ("port_rename_aside").
   - Names on their way out. A file that was deleted and is still open
     somewhere (or whose delete is just being made on another thread) may
     keep its name, with calls on that name failing with access denied. The
     file is gone for its deleter, so an open, a status or a delete says
     that nothing has the name; a call that wants the name for a new file
     tries again.
   - Tables. The C library has room for 2,048 open files in all (8,192 in
     the newer one) and 512 streams. An open that finds no room must leave
     the disk as it was, as Linux's does, so a file is emptied only once it
     has its place in the table, and one just made is taken away again.
   - Other programs. A virus scanner, an indexer or a backup may hold a file
     for a moment after it was written, or have it mapped, and a delete, a
     rename, an open or a cut then fails though nothing is wrong. Those are
     tried up to four more times. Each retry loop asks Windows to wait
     a total of up to 71 ms. A rename and an attempt to put the old file
     back have separate retry loops.
   - Status. The C library in the system folder reads a file's size from
     its folder's entry, which Windows brings up to date only when the file
     is closed: the size of a file being written comes back old. The size,
     the kind and the time are asked of the file itself here.
   - Length again: the C library makes a file longer by writing zeros, all
     of them; the system's own call sets the length at once (the game sets a
     map copy's whole length before it copies). */

/* the system's errors that the calls below ask for (port_errno_from has more) */
#define PORT_NO_FILE 2ul
#define PORT_NO_FOLDER 3ul
#define PORT_DENIED 5ul /* no right to it, a file's mark, or a name whose file is not gone yet */
#define PORT_HELD 32ul /* another program has it open and does not share it */
#define PORT_PART_HELD 33ul
#define PORT_FOLDER_NOT_EMPTY 145ul
#define PORT_THERE_ALREADY 183ul
#define PORT_NOT_A_FOLDER 267ul
#define PORT_MAPPED 1224ul /* another program has it mapped, so it cannot be cut */

/* three more of the layer's own, in numbers the system does not use: a name
   whose file is deleted and not gone yet (port_name_error); a file that is to
   take a folder's name; a rename that has to move the old file aside
   (port_rename_once) */
#define PORT_NAME_GOING 0x20000056ul
#define PORT_NAME_IS_FOLDER 0x20000010ul
#define PORT_NAME_ASIDE 0x20000011ul

/* the system's error for a failed call, as an errno */
static int port_errno_from(unsigned long error)
{
	switch (error)
	{
	case PORT_NAME_GOING:
	case PORT_NO_FILE:
	case PORT_NO_FOLDER:
	case 15:  /* no such drive */
	case 53:  /* no such network path */
	case 67:  /* no such network name */
	case 123: /* a name the system does not take: nothing has it */
	case 161: /* a bad path */
		return ENOENT;
	case PORT_NAME_IS_FOLDER: return EISDIR;
	case 4: return EMFILE;
	case PORT_DENIED:
	case 16: /* the current folder */
	case PORT_HELD:
	case PORT_PART_HELD:
	case PORT_MAPPED:
		return EACCES;
	case 6: return EBADF;
	case 8:
	case 14: return ENOMEM;
	case 17: return EXDEV;
	case 19: return EROFS;
	case 39:
	case 112:
	case 1295: /* the user's share of the disk */
		return ENOSPC;
	case 80:
	case PORT_THERE_ALREADY: return EEXIST;
	case 87: return EINVAL;
	case PORT_FOLDER_NOT_EMPTY: return ENOTEMPTY;
	case 206: return ENAMETOOLONG;
	case PORT_NOT_A_FOLDER: return ENOTDIR;
	default: return EIO;
	}
}

static int port_fails_with(unsigned long error)
{
	errno = port_errno_from(error);
	return -1;
}

int port_host_io_failed(int flush)
{
	/* the error the library got from the system; 0 where it found the fault
	   itself (a handle that is none, nothing written). A file that was opened
	   for the other way is a bad handle to it and denied to the system. On a
	   flush, denied means that the disk refused the write */
	unsigned long error = *__doserrno();
	if (error && !(error == PORT_DENIED && !flush && errno == EBADF))
		errno = port_errno_from(error);
	return -1;
}

/* the last call's failure, with the one case of access denied that means
   something else told apart: the name's file is deleted and not gone yet
   ("Names on their way out", above; the system's status for it is
   0xc0000056) */
static unsigned long port_name_error(void)
{
	unsigned long error = RtlGetLastWin32Error();
	return error == PORT_DENIED && (unsigned long)RtlGetLastNtStatus() == 0xc0000056ul ? PORT_NAME_GOING : error;
}

/* what a failed call wanted with its name, for port_try_again */
enum port_name_use
{
	PORT_NAME_FOUND, /* a file that is there */
	PORT_NAME_MADE,  /* the name for something new */
	PORT_NAME_TAKEN  /* the name taken away, or given to another file */
};

/* whether a failed call is worth another try, after a wait: another
   program holds the file; or the name is wanted for a new file and its old
   one is on its way out; or, for a call that takes a name away, another
   program may hold it (access denied, or a folder not empty: a file deleted
   while another program has it open keeps its name until it is closed, on a
   file system without POSIX's delete) */
static int port_try_again(unsigned long error, int *tries, enum port_name_use use)
{
	static const unsigned char waits[] = {1, 10, 20, 40}; /* ms */
	if (*tries >= (int)sizeof(waits) ||
		!(error == PORT_HELD || error == PORT_PART_HELD || error == PORT_MAPPED ||
		(use != PORT_NAME_FOUND && error == PORT_NAME_GOING) ||
		(use == PORT_NAME_TAKEN && (error == PORT_DENIED || error == PORT_FOLDER_NOT_EMPTY))))
		return 0;
	SleepEx(waits[(*tries)++], 0);
	return 1;
}

static int port_separator(unsigned short c)
{
	return c == '/' || c == '\\';
}

int port_host_letter_size(const char *letter)
{
	return IsDBCSLeadByte((unsigned char)letter[0]) && letter[1] ? 2 : 1;
}

/* where a path's last letter begins */
static size_t port_last_letter(const char *path)
{
	size_t at = 0, last = 0;
	for (; path[at]; at += (size_t)port_host_letter_size(path + at))
		last = at;
	return last;
}

/* Takes the separators off a path's end, but for the one that names a whole disk. */
static void port_drop_last_separators(char *path)
{
	size_t last;
	while ((last = port_last_letter(path)) > 0 && port_separator((unsigned char)path[last]) && !(last == 2 && path[1] == ':'))
		path[last] = 0;
}

/* whether the plain form reads a path's part as something else than its
   own name (above); "." and ".." are not names */
static int port_name_is_special(const unsigned short *name, int length)
{
	static const char devices[][8] = {"CON", "PRN", "AUX", "NUL", "COM", "LPT", "CONIN$", "CONOUT$"};
	int stem = 0, i, k;
	if (length == 0 || (name[0] == '.' && (length == 1 || (length == 2 && name[1] == '.'))))
		return 0;
	if (name[length - 1] == '.' || name[length - 1] == ' ')
		return 1;
	while (stem < length && name[stem] != '.' && name[stem] != ':')
		stem++;
	while (stem > 0 && name[stem - 1] == ' ')
		stem--;
	for (i = 0; i < (int)(sizeof(devices) / sizeof(devices[0])); i++)
	{
		int numbered = i == 4 || i == 5; /* COM and LPT, with one digit */
		for (k = 0; devices[i][k] && k < stem; k++)
			if ((name[k] >= 'a' && name[k] <= 'z' ? name[k] - 0x20 : name[k]) != devices[i][k])
				break;
		if (devices[i][k])
			continue;
		/* (a raised 1, 2 or 3 counts as the digit) */
		if (numbered ? stem == k + 1 && ((name[k] >= '1' && name[k] <= '9') || name[k] == 0xb9 || name[k] == 0xb2 ||
			name[k] == 0xb3) : stem == k)
			return 1;
	}
	return 0;
}

/* a relative path with a folder in it, made whole: the current folder in
   front of it, in the same buffer */
static __attribute__((noinline)) int port_name_from_here(unsigned short *path, int *length, int size)
{
	static const unsigned short here[] = {'.', 0};
	unsigned short folder[PORT_HOST_WIDE_SIZE];
	unsigned long got = GetFullPathNameW(here, PORT_HOST_WIDE_SIZE, folder, NULL);
	int i, lead = (int)got;
	if (got == 0 || got >= PORT_HOST_WIDE_SIZE)
		return -1;
	if (!port_separator(folder[lead - 1]))
		folder[lead++] = '\\';
	if (*length + lead >= size)
		return -1;
	for (i = *length; i >= 0; i--)
		path[i + lead] = path[i];
	for (i = 0; i < lead; i++)
		path[i] = folder[i];
	*length += lead;
	return 0;
}

/* the characters a plain path may have: the system's 260 with the end,
   less the 12 a folder's path must leave, less a few */
#define PORT_PLAIN_PATH 240
/* the room in front for the longer form ("\\?\UNC\") */
#define PORT_NAME_LEAD 8

/* Build the extended form in the space before name. Resolve dot components
   here because the system takes an extended path literally. */
static void port_build_extended_path(const unsigned short *name, int length, int network, unsigned short *wide)
{
	int from = 2, to = 0, i;
	int root;   /* the parts of a share's root that are still to come */
	int bottom; /* ".." goes no further up than this */
	wide[to++] = '\\';
	wide[to++] = '\\';
	wide[to++] = '?';
	wide[to++] = '\\';
	if (network)
	{
		/* the server and its share are the root */
		wide[to++] = 'U';
		wide[to++] = 'N';
		wide[to++] = 'C';
		root = 2;
	}
	else
	{
		wide[to++] = name[0];
		wide[to++] = ':';
		root = 0;
	}
	bottom = to;
	while (from < length)
	{
		int start;
		while (from < length && port_separator(name[from]))
			from++;
		start = from;
		while (from < length && !port_separator(name[from]))
			from++;
		if (from == start || (from - start == 1 && name[start] == '.'))
			continue;
		if (from - start == 2 && name[start] == '.' && name[start + 1] == '.')
		{
			while (to > bottom && wide[to - 1] != '\\')
				to--;
			if (to > bottom)
				to--;
			continue;
		}
		wide[to++] = '\\';
		for (i = start; i < from; i++)
			wide[to++] = name[i];
		if (root > 0 && --root == 0)
			bottom = to;
	}
	if (!network && to == bottom)
		wide[to++] = '\\'; /* the drive's own folder */
	wide[to] = 0;
}

int port_host_wide_name(const char *path, unsigned short *wide, int size)
{
	/* read behind the room, so the longer form is built from the buffer's
	   start: what is written never passes what is still to be read */
	unsigned short *name = wide + PORT_NAME_LEAD;
	int length, from, i, special, network;
	length = size > PORT_NAME_LEAD ? MultiByteToWideChar(0 /* the process's code page */, 0, path, -1, name,
		size - PORT_NAME_LEAD) : 0;
	if (length <= 0)
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	length--;
	for (i = 0; i < length && !port_separator(name[i]); i++)
		;
	if (i < length && !port_separator(name[0]) && name[1] != ':' &&
		port_name_from_here(name, &length, size - PORT_NAME_LEAD) != 0)
	{
		errno = ENAMETOOLONG;
		return -1;
	}
	network = port_separator(name[0]) && port_separator(name[1]) && name[2] != '?' && name[2] != '.';
	special = length >= PORT_PLAIN_PATH;
	for (from = 0; from < length && !special; from = i + 1)
	{
		for (i = from; i < length && !port_separator(name[i]); i++)
			;
		special = port_name_is_special(name + from, i - from);
	}
	if (!special || !(network || (name[1] == ':' && port_separator(name[2]))))
	{
		/* the plain form: a name alone, a whole path with nothing special
		   in it, or the longer form given already, in which the system
		   knows no other separator */
		for (i = 0; i <= length; i++)
			wide[i] = name[i] == '/' ? '\\' : name[i];
		return 0;
	}
	port_build_extended_path(name, length, network, wide);
	return 0;
}

/* ---- files ---- */

/* the system's words for an open: reading, writing and deleting; shared
   with readers, writers and deletes; the dispositions */
#define PORT_ACCESS_DELETE 0x00010000ul
#define PORT_MAKE_NEW 1ul
#define PORT_OPEN_ALWAYS 4ul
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

/* held shared by an open, a status and the first try at a rename, and
   alone by a rename that has to move the old file aside first (none of
   those calls finds the name empty between its steps), and a delete
   (the system lets two threads mark one
   file deleted and tells both that they did it; by POSIX's rule the second
   finds nothing) */
static void *port_names_lock; /* SRWLOCK */

static int port_delete(const unsigned short *wide);

/* the C library's words for a handle it is given */
#define PORT_O_APPEND 0x0008
#define PORT_O_TEXT 0x4000
#define PORT_O_BINARY 0x8000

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
		if ((data.attributes & (PORT_FILE_IS_FOLDER | PORT_FILE_IS_LINK)) == PORT_FILE_IS_FOLDER)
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

/* The lock is a hidden file that nobody else may open while it is open, made
   new or not. The system deletes it as its one handle closes. */
#define PORT_FILE_HIDDEN 0x2ul
#define PORT_FILE_GOES_WITH_HANDLE 0x04000000ul /* FILE_FLAG_DELETE_ON_CLOSE */

int port_host_folder_take(const char *folder, intptr_t *lock)
{
	static const char name[] = "/port~saves.lock";
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	char path[PORT_HOST_WIDE_SIZE];
	struct port_file_data data;
	size_t length = strlen(folder);
	unsigned long error;
	void *file;
	int there;
	if (length + sizeof(name) > sizeof(path))
		return -1;
	memcpy(path, folder, length);
	memcpy(path + length, name, sizeof(name));
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	for (;;)
	{
		file = CreateFileW(wide, PORT_ACCESS_WRITE | PORT_ACCESS_DELETE, 0, NULL, PORT_OPEN_ALWAYS,
			PORT_FILE_HIDDEN | PORT_FILE_GOES_WITH_HANDLE, NULL);
		if (file != PORT_INVALID_HANDLE)
		{
			*lock = (intptr_t)file;
			return 1;
		}
		error = port_name_error();
		there = error == PORT_DENIED && GetFileAttributesExW(wide, 0, &data);
		/* one of a backup made as the game ran, marked against writing: with
		   the mark nobody could ever have the lock */
		if (!there || !(data.attributes & PORT_FILE_READ_ONLY) ||
			!SetFileAttributesW(wide, data.attributes & ~PORT_FILE_READ_ONLY))
			break;
	}
	/* denied: another program's file on its way out, or a folder this program
	   may not write to, which has no such file */
	return error == PORT_HELD || error == PORT_NAME_GOING || there ? 0 : -1;
}

void port_host_folder_let_go(intptr_t lock)
{
	NtClose((void *)lock);
}

/* Return true if Windows supplied the status of the file or folder this path leads to. */
static int port_query_file_data(const unsigned short *wide, struct port_open_file_data *data)
{
	void *file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, PORT_OPEN_FOLDER_TOO, NULL);
	int good;
	if (file == PORT_INVALID_HANDLE)
		return 0;
	good = GetFileInformationByHandle(file, data);
	NtClose(file);
	return good;
}

int port_host_folder_identity(const char *folder, uint64_t identity[2])
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	struct port_open_file_data data;
	if (port_host_wide_name(folder, wide, PORT_HOST_WIDE_SIZE) != 0 || !port_query_file_data(wide, &data))
		return -1;
	if (!data.number_high && !data.number_low)
		return -1; /* some network drives number no folder */
	identity[0] = data.disk;
	identity[1] = (uint64_t)data.number_high << 32 | data.number_low;
	return 0;
}

/* Converts a Windows folder name to the process's code page, without
   the separators at its end except at a drive root. Returns 0 on success or
   -1 if the result is empty, the conversion fails or Windows uses its
   default character. A best-fit substitution can still pass. */
static int port_host_folder_given(const unsigned short *name, char *folder, size_t size)
{
	int lost = 0;
	const int length = WideCharToMultiByte(0 /* the process's code page */, 0, name, -1, folder, (int)size, NULL,
		GetACP() == PORT_CODE_PAGE_UTF8 ? NULL : &lost);
	if (length <= 1 || lost)
		return -1;
	port_drop_last_separators(folder);
	return 0;
}

/* Writes the path of the user's local application data folder into
   folder. Returns 0 on success or -1 if the path cannot be obtained
   or converted to fit. This is the only call that needs shell32.dll,
   so it looks up SHGetFolderPathW by name. */
int port_host_user_folder(char *folder, size_t size)
{
	unsigned short name[PORT_HOST_WIDE_SIZE];
	long (__stdcall *ask)(void *owner, int which, void *user, unsigned long flags, unsigned short *name);
	int result;
	void *library = LoadLibraryA("shell32.dll");
	*(void **)&ask = library ? GetProcAddress(library, "SHGetFolderPathW") : NULL;
	name[0] = 0;
	/* 0x1c: the user's application data that stays on this PC */
	result = ask && ask(NULL, 0x1c, NULL, 0, name) == 0 ? port_host_folder_given(name, folder, size) : -1;
	if (library)
		port_host_dlclose(library);
	return result;
}

/* Strip the program name from a path that fits and return the folder
   length including the final backslash, or zero if there is none. */
static unsigned long port_strip_program_name(unsigned short *path, unsigned long length)
{
	while (length && path[length - 1] != '\\')
		length--;
	path[length] = 0;
	return length;
}

int port_host_program_folder(char *folder, size_t size)
{
	unsigned short name[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetModuleFileNameW(NULL, name, PORT_HOST_WIDE_SIZE);
	if (length >= PORT_HOST_WIDE_SIZE)
		return -1; /* cut off */
	port_strip_program_name(name, length);
	return port_host_folder_given(name, folder, size);
}

int port_host_own_log(const char *name, int *writes, int *reads)
{
	unsigned short path[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetModuleFileNameW(NULL, path, PORT_HOST_WIDE_SIZE);
	struct port_open_file_data log, beside;
	void *errors = (void *)_get_osfhandle(2), *file;
	int same;
	if (!length || length + strlen(name) >= PORT_HOST_WIDE_SIZE || errors == PORT_INVALID_HANDLE)
		return 0;
	length = port_strip_program_name(path, length);
	do
		path[length++] = (unsigned char)*name;
	while (*name++);
	/* a start file's own handle lets others read and no more, which is all
	   that is asked for here */
	file = CreateFileW(path, PORT_ACCESS_READ, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, 0, NULL);
	if (file == PORT_INVALID_HANDLE)
		return 0;
	same = GetFileInformationByHandle(errors, &log) && GetFileInformationByHandle(file, &beside) &&
		log.disk == beside.disk && log.number_high == beside.number_high && log.number_low == beside.number_low;
	*reads = same ? _open_osfhandle((intptr_t)file, PORT_O_BINARY) : -1;
	if (*reads < 0)
	{
		NtClose(file);
		return 0;
	}
	/* never closed: the handle is the standard error's */
	*writes = _open_osfhandle((intptr_t)errors, PORT_O_BINARY);
	if (*writes < 0)
		_close(*reads);
	return *writes >= 0;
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

int port_host_mkdir(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int tries = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	while (!CreateDirectoryW(wide, NULL))
	{
		unsigned long error = port_name_error();
		/* a name still on its way out is taken (EEXIST): a caller that can
		   use another one goes on to it (a new save's folder) */
		if (!port_try_again(error, &tries, PORT_NAME_MADE))
			return port_fails_with(error == PORT_NAME_GOING ? PORT_THERE_ALREADY : error);
	}
	return 0;
}

int port_host_rmdir(const char *path)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	int tries = 0;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	while (!RemoveDirectoryW(wide))
	{
		unsigned long error = port_name_error();
		if (error == PORT_NAME_GOING || !port_try_again(error, &tries, PORT_NAME_TAKEN))
			return port_fails_with(error);
	}
	return 0;
}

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

/* the writes and reads at an offset, one at a time (each moves the
   file's position and puts it back) */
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

/* Whether an entry with the mark of a link stands for another name. A
   service that keeps files the same on several PCs, such as OneDrive, gives
   the mark to plain files too, with a tag of its own. An entry that cannot
   be asked counts as a link. */
static int port_is_another_name(const unsigned short *wide)
{
	struct port_entry_tag entry;
	void *file = CreateFileW(wide, PORT_ACCESS_STATUS, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING,
		PORT_OPEN_LINK_ITSELF | PORT_OPEN_FOLDER_TOO, NULL);
	int asked;
	if (file == PORT_INVALID_HANDLE)
		return 1;
	asked = GetFileInformationByHandleEx(file, PORT_ASK_TAG, &entry, sizeof(entry));
	NtClose(file);
	return !asked || (entry.tag & PORT_TAG_OF_ANOTHER_NAME);
}

/* Gets the status of the file itself (above, "Status") or of the link's
   own entry. The path and its final zero must fit in PORT_HOST_WIDE_SIZE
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
	int link = 0;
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
	else if (data.attributes & PORT_FILE_IS_LINK)
	{
		if (of_the_link)
			link = port_is_another_name(wide);
		else if (!port_link_status(wide, &data))
			error = port_name_error();
	}
	ReleaseSRWLockShared(&port_names_lock);
	if (error)
		return port_fails_with(error);
	status->st_mode = (data.attributes & PORT_FILE_IS_FOLDER) ? S_IFDIR | 0777 :
		S_IFREG | ((data.attributes & PORT_FILE_READ_ONLY) ? 0444 : 0666);
	status->st_size = (data.attributes & PORT_FILE_IS_FOLDER) ? 0 :
		(int64_t)(((uint64_t)data.size_high << 32) | data.size_low);
	if (link)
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
   The exclusive names lock keeps this layer's opens and status checks
   out during the moves. Another program can see the gap.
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
   because both paths in one stack frame would exceed 4 KB. */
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

int port_host_statvfs(const char *path, struct statvfs *status)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE + 1];
	uint64_t available, total, free_bytes;
	if (port_host_wide_name(path, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	/* Windows asks for the last backslash on a network share. */
	if (wide[0] == '\\' && wide[1] == '\\')
	{
		int length = 2;
		while (wide[length])
			length++;
		if (wide[length - 1] != '\\')
		{
			wide[length] = '\\';
			wide[length + 1] = 0;
		}
	}
	if (!GetDiskFreeSpaceExW(wide, &available, &total, &free_bytes))
	{
		errno = ENOENT;
		return -1;
	}
	status->f_bavail = available;
	status->f_blocks = total;
	status->f_bfree = free_bytes;
	status->f_frsize = 1;
	return 0;
}

struct port_host_directory
{
	intptr_t search; /* -1: an empty folder for which we supply "." and ".." */
	int pending_entries; /* one buffered name or the remaining entries for an empty drive */
	struct port_finddata64 data;
	struct dirent entry;
};

/* Starts a search for the folder's pattern, puts the first entry in data
   and returns the search handle. Returns -1 with errno set on failure.
   The C library reports EINVAL for every failure except a missing folder.
   Check the system error in that case so an unreadable folder gets EACCES.
   Keep EINVAL for a server that does not answer because ENOENT would say
   the folder is missing. */
static __attribute__((noinline)) intptr_t port_search_first(const char *pattern, struct port_finddata64 *data)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	intptr_t search;
	if (port_host_wide_name(pattern, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	search = _wfindfirst64(wide, data);
	if (search == -1 && errno == EINVAL)
	{
		port_fails_with(RtlGetLastWin32Error());
		if (errno == ENOENT)
			errno = EINVAL;
	}
	return search;
}

DIR *port_host_opendir(const char *path)
{
	enum { PATH_CAPACITY = 1024, PATTERN_ALLOWANCE = 4 };
	char pattern[PATH_CAPACITY + PATTERN_ALLOWANCE];
	size_t length = strlen(path);
	DIR *directory;
	if (length + sizeof("/*") > sizeof(pattern))
	{
		errno = ENAMETOOLONG;
		return NULL;
	}
	memcpy(pattern, path, length + 1);
	if (length && !port_separator((unsigned char)pattern[port_last_letter(pattern)]))
		pattern[length++] = '/';
	pattern[length++] = '*';
	pattern[length] = 0;
	directory = (DIR *)calloc(1, sizeof(*directory));
	if (!directory)
	{
		errno = ENOMEM;
		return NULL;
	}
	directory->search = port_search_first(pattern, &directory->data);
	directory->pending_entries = 1;
	if (directory->search == -1)
	{
		/* a drive's own folder has no "." and "..", so an empty one (a new
		   memory stick) has nothing to find, and looks like a folder that is
		   not there */
		int e = errno;
		struct stat status;
		if (e != ENOENT || port_host_stat(path, &status) != 0 || !S_ISDIR(status.st_mode))
		{
			free(directory);
			errno = e;
			return NULL;
		}
		directory->pending_entries = 2;
	}
	return directory;
}

/* Returns the next entry in the folder, or NULL at the end or if the search fails.
   If name conversion fails, the entry has an empty name.
   Outside UTF-8, a letter the code page lacks may come back as a similar
   letter or "?", so the name listed may not open the same file. */
struct dirent *port_host_readdir(DIR *directory)
{
	if (directory->search == -1)
	{
		if (!directory->pending_entries)
			return NULL;
		strcpy(directory->entry.d_name, directory->pending_entries-- == 2 ? "." : "..");
		return &directory->entry;
	}
	if (!directory->pending_entries)
	{
		int e = errno;
		if (_wfindnext64(directory->search, &directory->data) != 0)
		{
			if (errno == ENOENT)
				errno = e; /* the list's end is no failure: POSIX leaves errno alone there */
			return NULL;
		}
	}
	directory->pending_entries = 0;
	if (!WideCharToMultiByte(0 /* the process's code page */, 0, directory->data.name, -1, directory->entry.d_name,
		sizeof(directory->entry.d_name), NULL, NULL))
		directory->entry.d_name[0] = 0;
	return &directory->entry;
}

int port_host_closedir(DIR *directory)
{
	if (directory->search != -1)
		_findclose(directory->search);
	free(directory);
	return 0;
}

#endif
