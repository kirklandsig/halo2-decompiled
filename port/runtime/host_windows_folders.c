/* port/runtime/host_windows_folders.c implements the host layer's folder
   operations on Windows. Start at port_host_folder_take for the lock that
   keeps two copies of the game from using the same folder.
   port_host_user_folder starts the calls that find the user's folder and
   the program's folder and check whether standard error goes to the log
   beside the program. port_host_mkdir starts the calls that create, remove
   and list folders and report disk space.
   host_windows_names.c converts paths to Windows names.
   Built only for Windows. */

#ifdef _WIN32

#include "host_windows_files.h"

#define PORT_CODE_PAGE_UTF8 65001u
PORT_IMPORT unsigned int __stdcall GetACP(void);
PORT_IMPORT int __stdcall GetDiskFreeSpaceExW(const unsigned short *path, uint64_t *available, uint64_t *total,
	uint64_t *free_bytes);
PORT_IMPORT int __stdcall CreateDirectoryW(const unsigned short *path, void *security);
PORT_IMPORT int __stdcall RemoveDirectoryW(const unsigned short *path);

/* struct _wfinddata64_t, as the C library lays it out */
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

/* ---- a folder's lock and number ---- */

/* port_host_folder_take tries to reserve the folder for this copy of the
   game. It returns 1 with the handle in *lock, 0 if the lock appears to
   be in use, or -1 if the folder cannot be locked.
   A new lock file is hidden. An existing file keeps its hidden attribute
   if it has one. Nobody else may open the file while this handle is open.
   Windows deletes the file when the handle closes. */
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
	int denied_but_there;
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
		denied_but_there = error == PORT_DENIED && GetFileAttributesExW(wide, 0, &data);
		/* A backup made while the game ran can bring the lock file back
		   read-only. We need write access to take the lock, so clear
		   the mark if possible and try again. */
		if (!denied_but_there || !(data.attributes & PORT_FILE_READ_ONLY) ||
			!SetFileAttributesW(wide, data.attributes & ~PORT_FILE_READ_ONLY))
			break;
	}
	/* If access stays denied but Windows can read the lock file's attributes,
	   count the lock as in use. Another program may be deleting the file.
	   Without those attributes, treat access denied as a failure to lock
	   the folder. */
	return error == PORT_HELD || error == PORT_NAME_GOING || denied_but_there ? 0 : -1;
}

void port_host_folder_let_go(intptr_t lock)
{
	NtClose((void *)lock);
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

/* ---- the user's folder and the program's ---- */

/* Converts a Windows folder name to the process's code page, without
   the separators at its end except at a drive root. Returns 0 on success or
   -1 if the result is empty, the conversion fails or Windows uses its
   default character. A best-fit substitution can still pass. */
static int port_folder_from_wide(const unsigned short *name, char *folder, size_t size)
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
	result = ask && ask(NULL, 0x1c, NULL, 0, name) == 0 ? port_folder_from_wide(name, folder, size) : -1;
	if (library)
		port_host_dlclose(library);
	return result;
}

/* Cuts the program's name off its path. Returns the length of the folder
   that is left, including the final backslash, or zero if there is none.
   length is the path's length. The buffer must have room for one more
   character, the terminating zero. */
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
	return port_folder_from_wide(name, folder, size);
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
	/* The launcher holds the log open and lets others read it and no more
	   (launch_windows.c). Reading is all that is asked for here. */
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

/* ---- making, removing and listing ---- */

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
   The C library reports ENOENT for a missing folder or a search that
   finds no entries. When it reports EINVAL, use the system's own error:
   EACCES for an unreadable folder, EIO for a server that does not answer.
   noinline keeps the wide pattern off the stack when port_host_opendir
   calls port_host_stat after a failed search. */
static __attribute__((noinline)) intptr_t port_search_first(const char *pattern, struct port_finddata64 *data)
{
	unsigned short wide[PORT_HOST_WIDE_SIZE];
	intptr_t search;
	if (port_host_wide_name(pattern, wide, PORT_HOST_WIDE_SIZE) != 0)
		return -1;
	search = _wfindfirst64(wide, data);
	if (search == -1 && errno == EINVAL)
		port_fails_with(RtlGetLastWin32Error());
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
