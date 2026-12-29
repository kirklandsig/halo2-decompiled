/* port/runtime/host_windows_names.c converts file and folder paths for
   Windows and interprets errors from operations on those paths.
   Start at port_host_wide_name to see how a path supplied as bytes becomes
   a Windows path. Built only for Windows. */

#ifdef _WIN32

#include "host_windows_files.h"

PORT_IMPORT unsigned long __stdcall GetFullPathNameW(const unsigned short *path, unsigned long size,
	unsigned short *full, unsigned short **last);
/* the system's own word for the last failure, which tells apart what the
   last error does not (port_name_error, below) */
PORT_IMPORT long __stdcall RtlGetLastNtStatus(void);
#define PORT_STATUS_DELETE_PENDING 0xc0000056ul
/* whether a byte is the first of a letter of two in the process's code page; never where that is UTF-8 */
PORT_IMPORT int __stdcall IsDBCSLeadByte(unsigned char byte);

/* ---- names ----

   These are the Windows rules that the layer's calls on files and folders
   have to deal with. Some are hard to see under Wine. This file handles
   path conversion, error translation and retries.
   host_windows_files.c implements the file operations described below.
   host_windows_folders.c uses the same rules for folders.

   - Letters. The runtime's paths are bytes, and the plain calls read them
     in the process's code page. A folder with a letter that page lacks (a
     user's name in another alphabet) cannot be named at all. The start-up's
     manifest asks for UTF-8 (windows/start_image.h), so the bytes can
     name every file; the calls here turn them into the system's own 16-bit
     names by that page. A Windows before version 1903 of 10 keeps its own
     page. In the Japanese and the Chinese ones the second byte of a letter
     can have the backslash's number, so a path's bytes are read letter by
     letter (port_host_letter_size).
   - A path's length. The system's plain form of a path ends at 260 characters (248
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
     first (Windows 10 and later, on NTFS), then tries the plain rename.
     If that denies access and a file has the new name, it moves that
     file aside, puts the new one in its place and tries to delete the
     old one ("port_rename_aside").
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
   - A file's length. The C library makes a file longer by writing zeros, all
     of them; the system's own call sets the length at once (the game sets a
     map copy's whole length before it copies). */

/* Windows errors used only here. host_windows_files.h names the ones
   that file and folder operations also check directly. */
enum
{
	PORT_TOO_MANY_OPEN_FILES = 4,
	PORT_BAD_HANDLE = 6,
	PORT_NOT_ENOUGH_MEMORY = 8,
	PORT_OUT_OF_MEMORY = 14,
	PORT_INVALID_DRIVE = 15,
	PORT_CURRENT_DIRECTORY = 16,
	PORT_NOT_SAME_DEVICE = 17,
	PORT_WRITE_PROTECT = 19,
	PORT_HANDLE_DISK_FULL = 39,
	PORT_FILE_EXISTS = 80,
	PORT_INVALID_PARAMETER = 87,
	PORT_DISK_FULL = 112,
	PORT_INVALID_NAME = 123,
	PORT_BAD_PATHNAME = 161,
	PORT_FILENAME_TOO_LONG = 206,
	PORT_DISK_QUOTA_EXCEEDED = 1295
};

/* the system's error for a failed call, as an errno */
static int port_errno_from(unsigned long error)
{
	switch (error)
	{
	case PORT_NAME_GOING:
	case PORT_NO_FILE:
	case PORT_NO_FOLDER:
	case PORT_INVALID_DRIVE:
	case PORT_INVALID_NAME: /* a name the system does not take: nothing has it */
	case PORT_BAD_PATHNAME:
		return ENOENT;
	case PORT_NAME_IS_FOLDER: return EISDIR;
	case PORT_TOO_MANY_OPEN_FILES: return EMFILE;
	case PORT_DENIED:
	case PORT_CURRENT_DIRECTORY:
	case PORT_HELD:
	case PORT_PART_HELD:
	case PORT_MAPPED:
		return EACCES;
	case PORT_BAD_HANDLE: return EBADF;
	case PORT_NOT_ENOUGH_MEMORY:
	case PORT_OUT_OF_MEMORY: return ENOMEM;
	case PORT_NOT_SAME_DEVICE: return EXDEV;
	case PORT_WRITE_PROTECT: return EROFS;
	case PORT_HANDLE_DISK_FULL:
	case PORT_DISK_FULL:
	case PORT_DISK_QUOTA_EXCEEDED:
		return ENOSPC;
	case PORT_FILE_EXISTS:
	case PORT_THERE_ALREADY: return EEXIST;
	case PORT_INVALID_PARAMETER: return EINVAL;
	case PORT_FOLDER_NOT_EMPTY: return ENOTEMPTY;
	case PORT_FILENAME_TOO_LONG: return ENAMETOOLONG;
	case PORT_NOT_A_FOLDER: return ENOTDIR;
	/* (among the rest: 53 and 67, a network path or name that is not found. That says nothing of the file) */
	default: return EIO;
	}
}

int port_fails_with(unsigned long error)
{
	errno = port_errno_from(error);
	return -1;
}

int port_host_io_failed(int flush)
{
	/* __doserrno gives the system's error, or 0 where the C library found the
	   fault itself (an invalid handle, nothing written). errno then stays as
	   it is. It also stays for a write to a file opened only for reading, or
	   a read from one opened only for writing: the C library says EBADF there
	   and the system says access denied. On a flush, access denied means that
	   the disk refused the write. */
	unsigned long error = *__doserrno();
	if (error && !(error == PORT_DENIED && !flush && errno == EBADF))
		errno = port_errno_from(error);
	return -1;
}

unsigned long port_name_error(void)
{
	unsigned long error = RtlGetLastWin32Error();
	return error == PORT_DENIED && (unsigned long)RtlGetLastNtStatus() == PORT_STATUS_DELETE_PENDING ? PORT_NAME_GOING : error;
}

int port_try_again(unsigned long error, int *tries, enum port_name_use use)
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

int port_host_letter_size(const char *letter)
{
	return IsDBCSLeadByte((unsigned char)letter[0]) && letter[1] ? 2 : 1;
}

size_t port_last_letter(const char *path)
{
	size_t at = 0, last = 0;
	for (; path[at]; at += (size_t)port_host_letter_size(path + at))
		last = at;
	return last;
}

void port_drop_last_separators(char *path)
{
	size_t last;
	while ((last = port_last_letter(path)) > 0 && port_separator((unsigned char)path[last]) && !(last == 2 && path[1] == ':'))
		path[last] = 0;
}

/* Windows accepts 1 through 9 and superscript 1, 2 and 3 after COM or LPT. */
static int port_is_device_digit(unsigned short c)
{
	return (c >= '1' && c <= '9') || c == 0xb9 || c == 0xb2 || c == 0xb3;
}

/* Return 1 if Windows would treat a path component as a device or trim
   its ending. The directory references "." and ".." stay as they are. */
static int port_name_is_special(const unsigned short *name, int length)
{
	static const struct { char name[8]; int numbered; } devices[] = {
		{"CON", 0}, {"PRN", 0}, {"AUX", 0}, {"NUL", 0}, {"COM", 1}, {"LPT", 1}, {"CONIN$", 0}, {"CONOUT$", 0}
	};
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
		const int numbered = devices[i].numbered;
		for (k = 0; devices[i].name[k] && k < stem; k++)
			if ((name[k] >= 'a' && name[k] <= 'z' ? name[k] - 0x20 : name[k]) != devices[i].name[k])
				break;
		if (devices[i].name[k])
			continue;
		if (stem == k + numbered && (!numbered || port_is_device_digit(name[k])))
			return 1;
	}
	return 0;
}

/* Makes a relative path that contains a folder absolute by putting the
   current folder before it in the same buffer. Updates *length and
   returns 0 on success. Returns -1 if the current folder cannot be
   obtained or either path does not fit its buffer. With noinline, only
   paths that need the current folder pay for its stack buffer. */
static __attribute__((noinline)) int port_name_from_here(unsigned short *path, int *length, int size)
{
	static const unsigned short here[] = {'.', 0};
	unsigned short folder[PORT_HOST_WIDE_SIZE];
	unsigned long got = GetFullPathNameW(here, PORT_HOST_WIDE_SIZE, folder, NULL);
	int lead = (int)got;
	if (got == 0 || got >= PORT_HOST_WIDE_SIZE)
		return -1;
	if (!port_separator(folder[lead - 1]))
		folder[lead++] = '\\';
	if (*length + lead >= size)
		return -1;
	memmove(path + lead, path, (*length + 1) * sizeof(*path));
	memcpy(path, folder, lead * sizeof(*folder));
	*length += lead;
	return 0;
}

/* A full path of this many characters or more goes in the longer form.
   The number is the system's 260 with the end, less the 12 a folder's path
   must leave, less a few. */
#define PORT_PLAIN_PATH 240
/* the room in front for the longer form ("\\?\UNC\") */
#define PORT_NAME_LEAD 8

/* Builds the longer form of the path name in wide, the one with "\\?\" in
   front. name must lie PORT_NAME_LEAD words after wide in the same buffer.
   The result starts in that room and goes on over the part of name that is
   already read. network is true for a path on a share. Dot components are
   resolved here because the system takes the longer form literally. */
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
	/* Leave space at the start of the buffer so we can build the longer
	   form there without overwriting any part of the name still to be read. */
	unsigned short *name = wide + PORT_NAME_LEAD;
	int length, from, i, needs_longer_form, network;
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
	needs_longer_form = length >= PORT_PLAIN_PATH;
	for (from = 0; from < length && !needs_longer_form; from = i + 1)
	{
		for (i = from; i < length && !port_separator(name[i]); i++)
			;
		needs_longer_form = port_name_is_special(name + from, i - from);
	}
	if (!needs_longer_form || !(network || (name[1] == ':' && port_separator(name[2]))))
	{
		/* Keep the path as it is except for the separators. This covers
		   paths with nothing special in them, names alone, paths rooted
		   on the current drive, drive-relative paths and the longer form
		   given already, in which the system knows no other separator. */
		for (i = 0; i <= length; i++)
			wide[i] = name[i] == '/' ? '\\' : name[i];
		return 0;
	}
	port_build_extended_path(name, length, network, wide);
	return 0;
}

#endif
