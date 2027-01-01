/* port/runtime/host_windows.c implements the Windows host calls in
   host_windows.h and the sound library loader in host_wave.h.

   Start in the text section for formatted output and the player's
   windows section for console messages and warning boxes.
   The memory sections cover allocation and shared views. Between them
   are the language, text conversion and a check of the program's path.
   For libraries loaded at run time,
   start at port_host_dlopen. For gamepads the usual library misses,
   start at port_host_other_gamepads. port_host_wave_calls loads the
   sound calls. The math functions come last.

   Files, folders and their names are in host_windows_files.c,
   host_windows_folders.c and host_windows_names.c. Clocks and threads are in
   host_windows_threads.c. */

#ifdef _WIN32

#include "host_windows_calls.h"
#include "host_wave.h"
#include "monotonic.h"

/* ---- the system's calls ---- */

PORT_IMPORT void *__stdcall GetCurrentProcess(void);
PORT_IMPORT void *__stdcall VirtualAllocEx(void *process, void *address, size_t size, unsigned long type,
	unsigned long protection);
PORT_IMPORT int __stdcall VirtualFreeEx(void *process, void *address, size_t size, unsigned long type);
PORT_IMPORT int __stdcall VirtualProtectEx(void *process, void *address, size_t size, unsigned long protection,
	unsigned long *old_protection);
/* SYSTEM_INFO on 32-bit Windows. Only the highest address and processor count are used. */
struct port_system_info
{
	unsigned long unused[3];
	unsigned long highest_address;
	unsigned long active_processor_mask;
	unsigned long processor_count;
	unsigned long rest[3];
};
PORT_IMPORT void __stdcall GetSystemInfo(struct port_system_info *information);
PORT_IMPORT unsigned long __stdcall GetEnvironmentVariableW(const unsigned short *name, unsigned short *value,
	unsigned long size);
PORT_IMPORT unsigned long __stdcall GetLongPathNameW(const unsigned short *path, unsigned short *whole,
	unsigned long size);

/* MEMORYSTATUSEX */
struct port_memory_status
{
	unsigned long length;
	unsigned long load;
	uint64_t total_physical;
	uint64_t available_physical;
	uint64_t total_page_file;
	uint64_t available_page_file;
	uint64_t total_virtual;
	uint64_t available_virtual;
	uint64_t available_extended_virtual;
};
PORT_IMPORT int __stdcall GlobalMemoryStatusEx(struct port_memory_status *status);

/* shared memory: a section of the page file's memory and its views */
PORT_IMPORT void *__stdcall CreateFileMappingA(void *file, void *security, unsigned long protection,
	unsigned long size_high, unsigned long size_low, const char *name);
PORT_IMPORT void *__stdcall MapViewOfFileEx(void *section, unsigned long access, unsigned long offset_high,
	unsigned long offset_low, size_t size, void *address);
PORT_IMPORT int __stdcall UnmapViewOfFile(const void *address);
PORT_IMPORT unsigned long __stdcall GetCurrentProcessId(void);
PORT_IMPORT int __stdcall GetConsoleMode(void *console, unsigned long *mode);
PORT_IMPORT int __stdcall WriteConsoleW(void *console, const unsigned short *text, unsigned long length,
	unsigned long *written, void *reserved);
PORT_IMPORT int __stdcall FreeLibrary(void *library);
/* the calling thread's error mode: with these two set, the loader tells
   only its caller of a library it cannot load, and shows no error window
   (SEM_FAILCRITICALERRORS, SEM_NOOPENFILEERRORBOX) */
PORT_IMPORT unsigned long __stdcall GetThreadErrorMode(void);
PORT_IMPORT int __stdcall SetThreadErrorMode(unsigned long mode, unsigned long *before);
#define PORT_NO_ERROR_WINDOWS 0x8001ul

/* ---- the C library's ---- */

int __cdecl _vsnprintf(char *buffer, size_t size, const char *format, va_list arguments);
/* the C library's fputs and fputc, under other names here (fputs and
   fputc are the header's) */
int __cdecl port_c_fputs(const char *text, FILE *stream) __asm__("_fputs");
int __cdecl port_c_fputc(int character, FILE *stream) __asm__("_fputc");

/* ---- text ---- */

/* Return the length of the text if it and its final zero leave a byte of the nonempty buffer over, or -1 to retry with a
   larger one. _vsnprintf gets one byte less, since it can fill its buffer without a final zero, and a text that fills
   that exactly may have been cut. */
static int port_print_if_fits(char *buffer, size_t size, const char *format, va_list arguments)
{
	const int printed = _vsnprintf(buffer, size - 1, format, arguments);
	if (printed < 0 || (size_t)printed >= size - 1)
		return -1;
	buffer[printed] = 0;
	return printed;
}

/* Returns the formatted text in a new block and its length in *length, or NULL on failure.
   The block grows because _vsnprintf gives no required size on overflow.
   The newer C library DLL lacks _vscprintf, and ntdll.dll's version crashed under Wine. */
static char *port_print_whole(const char *format, va_list arguments, int *length)
{
	size_t size = 512;
	for (;;)
	{
		char *text = (char *)malloc(size);
		va_list copy;
		int printed;
		if (!text)
			return NULL;
		va_copy(copy, arguments);
		printed = port_print_if_fits(text, size, format, copy);
		va_end(copy);
		if (printed >= 0)
		{
			*length = printed;
			return text;
		}
		free(text);
		if (size >= ((size_t)1 << 26))
			return NULL; /* the sizes end with 32 MB and 128 MB, so the block of 128 MB was the last */
		size *= 4;
	}
}

int port_host_snprintf(char *buffer, size_t size, const char *format, ...)
{
	va_list arguments;
	int needed = -1;
	char *text;
	if (size > 1)
	{
		/* most texts fit the caller's buffer at once */
		va_start(arguments, format);
		needed = port_print_if_fits(buffer, size, format, arguments);
		va_end(arguments);
		if (needed >= 0)
			return needed;
	}
	va_start(arguments, format);
	text = port_print_whole(format, arguments, &needed);
	va_end(arguments);
	if (!text)
		return -1;
	if (size > 0)
	{
		size_t kept = (size_t)needed < size ? (size_t)needed : size - 1;
		memcpy(buffer, text, kept);
		buffer[kept] = 0;
	}
	free(text);
	return needed;
}

static int port_errors_busy;

int port_host_errors_hold(void)
{
	/* Take the lock on stderr, for a write or while log_limit.c trims the log.
	   Return 1 on success or 0 after two seconds. Writers proceed even if the lock times out.
	   Use elapsed time because a 1 ms sleep can take 16 ms. */
	int64_t until = -1;
	while (__atomic_exchange_n(&port_errors_busy, 1, __ATOMIC_ACQUIRE))
	{
		const struct timespec moment = {0, 1000000};
		int64_t at = port_monotonic_ms();
		if (until < 0)
			until = at + 2000;
		if (at >= until)
			return 0;
		nanosleep(&moment, NULL);
	}
	return 1;
}

void port_host_errors_free(void)
{
	__atomic_store_n(&port_errors_busy, 0, __ATOMIC_RELEASE);
}

static int port_error_write(const char *text, size_t length)
{
	const int held = port_host_errors_hold();
	const int written = _write(2, text, (unsigned int)length);
	if (held)
		port_host_errors_free();
	return written;
}

void port_host_error_text(const char *text)
{
	port_error_write(text, strlen(text));
}

/* Writes the formatted text to the stream and returns its length, or -1 on
   failure. For stderr the text goes to handle 2 and is cut at 1023 bytes. The
   whole length is returned there even if the write fails. Any other stream
   gets the text through the C library's fwrite, since the newer C library
   DLL exports no vfprintf of its own. */
int port_host_fprintf(FILE *stream, const char *format, ...)
{
	va_list arguments;
	int needed = -1;
	char *whole;
	va_start(arguments, format);
	whole = port_print_whole(format, arguments, &needed);
	va_end(arguments);
	if (!whole)
		return -1;
	if (stream == stderr)
	{
		if (needed >= 1024)
			whole[1023] = 0;
		port_host_error_text(whole);
	}
	else if (needed > 0 && fwrite(whole, 1, (size_t)needed, stream) != (size_t)needed)
		needed = -1;
	free(whole);
	return needed;
}

/* Writes text to the stream without adding a newline. For stderr it
   returns 0 even if the write fails. For other streams it returns
   the C library's fputs result. */
int port_host_fputs(const char *text, FILE *stream)
{
	if (stream != stderr)
		return port_c_fputs(text, stream);
	port_host_error_text(text);
	return 0;
}

/* Writes one character to the stream. Returns it as an unsigned char, or
   EOF if it was not written, as C's fputc does. */
int port_host_fputc(int character, FILE *stream)
{
	const char byte = (char)character;
	if (stream != stderr)
		return port_c_fputc(character, stream);
	return port_error_write(&byte, 1) == 1 ? (unsigned char)byte : EOF;
}

int port_host_setenv(const char *name, const char *value, int overwrite)
{
	const size_t size = strlen(name) + strlen(value) + 2;
	char *setting;
	int result;
	if (!overwrite && getenv(name))
		return 0;
	setting = (char *)malloc(size);
	if (!setting)
		return -1;
	snprintf(setting, size, "%s=%s", name, value);
	result = _putenv(setting); /* it keeps a copy */
	free(setting);
	return result;
}

char *port_host_strtok_r(char *text, const char *separators, char **next)
{
	char *word;
	if (!text)
		text = *next;
	text += strspn(text, separators);
	if (!*text)
	{
		*next = text;
		return NULL;
	}
	word = text;
	text += strcspn(text, separators);
	if (*text)
		*text++ = 0;
	*next = text;
	return word;
}

/* ---- the player's windows ---- */

unsigned long port_host_process_id(void)
{
	return GetCurrentProcessId();
}

/* Release the caller's or worker's share of a line or message. The second to finish frees it. */
static void port_release_shared(volatile int *done, void *block)
{
	if (__atomic_exchange_n(done, 1, __ATOMIC_ACQ_REL))
		free(block);
}

/* a line for the player in the program's text window, when it has one and
   the standard error does not go there already (a start file sends that to
   a log). The window takes 16-bit characters, whatever page it reads bytes
   in */
struct port_console_line
{
	void *window;
	unsigned long length;
	volatile int done; /* The writer and caller each set this. The second frees the line. */
	unsigned short text[2 * PORT_HOST_WIDE_SIZE]; /* a folder's name and the words about it */
};

/* Closes a handle of the text window. Before Windows 8 that is a number of the window's own and none of the kernel's, and
   only the system's CloseHandle tells the two apart: NtClose would close another handle of the program's. The call is asked
   for by its name, since the runtime has one of that name. */
static void port_console_close(void *window)
{
	int (__stdcall *close_handle)(void *handle);
	*(void **)&close_handle = GetProcAddress(LoadLibraryA("kernel32.dll"), "CloseHandle");
	if (close_handle)
		close_handle(window);
}

static void __cdecl port_console_line_write(void *data)
{
	struct port_console_line *line = (struct port_console_line *)data;
	unsigned long written;
	WriteConsoleW(line->window, line->text, line->length, &written, NULL);
	port_console_close(line->window);
	port_release_shared(&line->done, line);
}

/* Writes the line to the console when standard error goes elsewhere.
   A click can start a text selection that blocks every write to the window indefinitely.
   A separate thread writes the line. The caller waits half a second by the clock,
   since a 1 ms sleep can take 16 ms and file operations in drives.c wait for the caller. */
void port_host_console_say(const char *line)
{
	static const unsigned short name[] = {'C', 'O', 'N', 'O', 'U', 'T', '$', 0};
	void *errors = (void *)_get_osfhandle(2);
	struct port_console_line *copy;
	unsigned long mode;
	int length;
	int64_t until;
	if (errors != PORT_INVALID_HANDLE && GetConsoleMode(errors, &mode))
		return;
	copy = (struct port_console_line *)calloc(1, sizeof(*copy));
	if (!copy)
		return;
	length = MultiByteToWideChar(0 /* the process's code page */, 0, line, -1, copy->text, 2 * PORT_HOST_WIDE_SIZE);
	copy->length = (unsigned long)length - 1;
	copy->window = length <= 1 ? PORT_INVALID_HANDLE :
		CreateFileW(name, PORT_ACCESS_READ | PORT_ACCESS_WRITE, PORT_SHARE_ALL, NULL, PORT_OPEN_EXISTING, 0, NULL);
	if (copy->window == PORT_INVALID_HANDLE)
	{
		free(copy);
		return;
	}
	if (_beginthread(port_console_line_write, 0, copy) == (uintptr_t)-1)
	{
		port_console_close(copy->window);
		free(copy);
		return;
	}
	until = port_monotonic_ms() + 500;
	while (!__atomic_load_n(&copy->done, __ATOMIC_ACQUIRE) && port_monotonic_ms() < until)
		SleepEx(1, 0);
	port_release_shared(&copy->done, copy);
}

/* The game's window uses this title with an optional build name (port/window/window_backend.h). */
#define PORT_MESSAGE_TITLE "Halo 2 (native port)"
/* with seconds zero, a program that ends this soon after its line shows no window */
#define PORT_MESSAGE_DELAY_MS 500

struct port_message
{
	volatile int done; /* The window thread and caller each set this. The second frees the message. */
	int delay_ms;
	unsigned short text[2 * PORT_HOST_WIDE_SIZE];
};

static void __cdecl port_message_show(void *data)
{
	static pthread_mutex_t message_box_lock = PTHREAD_MUTEX_INITIALIZER;
	struct port_message *message = (struct port_message *)data;
	unsigned short title[sizeof(PORT_MESSAGE_TITLE)];
	int (__stdcall *show)(void *owner, const unsigned short *text, const unsigned short *title, unsigned int kind);
	void *library;
	SleepEx((unsigned long)message->delay_ms, 0);
	pthread_mutex_lock(&message_box_lock);
	/* Look up the call by name as the window does for its optional calls (port/window/window_system_calls.c).
	   A program with no message window needs no MessageBoxW call. */
	library = LoadLibraryA("user32.dll");
	*(void **)&show = library ? GetProcAddress(library, "MessageBoxW") : NULL;
	MultiByteToWideChar(0, 0, PORT_MESSAGE_TITLE, -1, title, (int)sizeof(PORT_MESSAGE_TITLE));
	/* one button, a warning sign (0x30) and a request for a topmost
	   window in the foreground (0x50000), so the game need not hide it */
	if (show)
		show(NULL, message->text, title, 0x50030);
	if (library)
		FreeLibrary(library);
	pthread_mutex_unlock(&message_box_lock);
	port_release_shared(&message->done, message);
}

void port_host_message(const char *text, int seconds)
{
	struct port_message *message = (struct port_message *)calloc(1, sizeof(*message));
	struct timespec began, now;
	if (!message)
		return;
	message->delay_ms = seconds ? 0 : PORT_MESSAGE_DELAY_MS;
	if (MultiByteToWideChar(0 /* the process's code page */, 0, text, -1, message->text, 2 * PORT_HOST_WIDE_SIZE) <= 1 ||
		_beginthread(port_message_show, 0, message) == (uintptr_t)-1)
	{
		free(message);
		return;
	}
	began = port_monotonic_time();
	do
	{
		if (seconds)
			SleepEx(10, 0);
		now = port_monotonic_time();
	}
	while ((now.tv_sec - began.tv_sec) * 1000LL + (now.tv_nsec - began.tv_nsec) / 1000000 < seconds * 1000LL &&
		!__atomic_load_n(&message->done, __ATOMIC_ACQUIRE));
	port_release_shared(&message->done, message);
}

/* ---- memory ---- */

/* Query the address range and logical processors visible to this process. */
static struct port_system_info port_get_system_info(void)
{
	struct port_system_info information = {0};
	GetSystemInfo(&information);
	return information;
}

long port_host_sysconf(int name)
{
	if (name == _SC_PAGESIZE)
		return 4096L;
	if (name == _SC_NPROCESSORS_ONLN)
	{
		const unsigned long count = port_get_system_info().processor_count;
		return count ? (long)count : 1L;
	}
	errno = EINVAL;
	return -1L;
}

void *port_host_virtual_alloc(void *address, size_t size, unsigned long type, unsigned long protection)
{
	void *result = VirtualAllocEx(GetCurrentProcess(), address, size, type, protection);
	if (!result)
		errno = ENOMEM;
	return result;
}

int port_host_virtual_free(void *address, size_t size, unsigned long type)
{
	return VirtualFreeEx(GetCurrentProcess(), address, size, type) ? 0 : -1;
}

int port_host_virtual_protect(void *address, size_t size, unsigned long protection)
{
	unsigned long old;
	if (VirtualProtectEx(GetCurrentProcess(), address, size, protection, &old))
		return 0;
	errno = EINVAL;
	return -1;
}

uint64_t port_host_free_memory(void)
{
	struct port_memory_status status;
	memset(&status, 0, sizeof(status));
	status.length = sizeof(status);
	return GlobalMemoryStatusEx(&status) ? status.available_physical : 0;
}

uintptr_t port_host_highest_address(void)
{
	return port_get_system_info().highest_address;
}

/* ---- language, text conversion and the program's path ---- */

/* the low ten bits of a language's number are the primary language, the
   rest its sublanguage */
PORT_IMPORT unsigned short __stdcall GetUserDefaultUILanguage(void);

const char *port_host_language(void)
{
	static const struct { unsigned short number; char letters[3]; } languages[] = {
		{0x09, "en"}, {0x11, "ja"}, {0x07, "de"}, {0x0c, "fr"}, {0x0a, "es"}, {0x10, "it"}, {0x12, "ko"},
		{0x04, "zh"}, {0x16, "pt"},
	};
	unsigned short number = GetUserDefaultUILanguage() & 0x3ff;
	size_t i;
	for (i = 0; i < sizeof(languages) / sizeof(languages[0]); i++)
		if (languages[i].number == number)
			return languages[i].letters;
	return NULL;
}

char *port_host_from_utf8(const char *text)
{
	const int count = MultiByteToWideChar(65001 /* UTF-8 */, 8 /* reject invalid UTF-8 */, text, -1, NULL, 0);
	unsigned short *wide = count > 0 ? (unsigned short *)malloc((size_t)count * 2) : NULL;
	unsigned short *back = count > 0 ? (unsigned short *)malloc((size_t)count * 2) : NULL;
	char *letters = NULL;
	int size, exact = 0;
	if (!wide || !back || MultiByteToWideChar(65001, 8, text, -1, wide, count) != count)
		goto done;
	size = WideCharToMultiByte(0 /* the process's code page */, 0, wide, -1, NULL, 0, NULL, NULL);
	if (size <= 0)
		goto done;
	letters = (char *)malloc((size_t)size);
	if (!letters)
		goto done;
	if (WideCharToMultiByte(0, 0, wide, -1, letters, size, NULL, NULL) != size)
		goto done;
	/* Convert back to catch characters the process's code page can only approximate. */
	exact = MultiByteToWideChar(0, 0, letters, -1, back, count) == count && memcmp(wide, back, (size_t)count * 2) == 0;
done:
	if (!exact)
	{
		free(letters);
		letters = NULL;
	}
	free(wide);
	free(back);
	return letters;
}

static unsigned short port_fold_path_char(unsigned short letter)
{
	return letter == '/' ? '\\' : letter >= 'A' && letter <= 'Z' ? (unsigned short)(letter + 32) : letter;
}

int port_host_program_inside(const unsigned short *variable)
{
	unsigned short given[PORT_HOST_WIDE_SIZE], outer[PORT_HOST_WIDE_SIZE], program[PORT_HOST_WIDE_SIZE];
	unsigned long length = GetEnvironmentVariableW(variable, given, PORT_HOST_WIDE_SIZE), i;
	if (!length || length >= PORT_HOST_WIDE_SIZE)
		return 0;
	/* both names whole: the system may give either with a short form of a
	   long folder's name in it */
	length = GetLongPathNameW(given, outer, PORT_HOST_WIDE_SIZE);
	if (!length || length >= PORT_HOST_WIDE_SIZE)
		return 0;
	i = GetModuleFileNameW(NULL, given, PORT_HOST_WIDE_SIZE);
	if (!i || i >= PORT_HOST_WIDE_SIZE)
		return 0;
	i = GetLongPathNameW(given, program, PORT_HOST_WIDE_SIZE);
	if (!i || i >= PORT_HOST_WIDE_SIZE)
		return 0;
	while (length && port_fold_path_char(outer[length - 1]) == '\\')
		length--;
	for (i = 0; i < length; i++)
		if (port_fold_path_char(outer[i]) != port_fold_path_char(program[i]))
			return 0;
	return length && port_fold_path_char(program[length]) == '\\';
}

/* ---- memory seen at more than one address ---- */

#define PORT_PAGE_READWRITE 0x04
#define PORT_FILE_MAP_WRITE 0x0002 /* reading and writing */
#define PORT_ERROR_INVALID_ADDRESS 487

void *port_host_shared_new(size_t size)
{
	/* backed by the page file: no file handle, no name */
	void *section = CreateFileMappingA(PORT_INVALID_HANDLE, NULL, PORT_PAGE_READWRITE, 0, (unsigned long)size, NULL);
	if (!section)
		errno = ENOMEM;
	return section;
}

void *port_host_shared_map(void *block, void *address, size_t size)
{
	void *view;
	if (((uintptr_t)address & (PORT_HOST_SHARED_UNIT - 1)) || size == 0)
	{
		errno = EINVAL;
		return NULL;
	}
	view = MapViewOfFileEx(block, PORT_FILE_MAP_WRITE, 0, 0, size, address);
	if (view == address)
		return view;
	/* the system's word for an address in use (ERROR_INVALID_ADDRESS).
	   Asking first whether the range is free does not work under Wine,
	   which reports the free space above 2 GB of a large-address program
	   as reserved, yet maps there. */
	errno = !view && RtlGetLastWin32Error() == PORT_ERROR_INVALID_ADDRESS ? EEXIST : ENOMEM;
	if (view)
		UnmapViewOfFile(view);
	return NULL;
}

int port_host_shared_unmap(void *address)
{
	if (UnmapViewOfFile(address))
		return 0;
	errno = EINVAL;
	return -1;
}

int port_host_shared_close(void *block)
{
	return NtClose(block) >= 0 ? 0 : -1;
}

/* ---- libraries loaded at run time ---- */

/* Loads the named library and returns its handle, or NULL on failure.
   Each successful load needs a matching port_host_dlclose. The flags
   have no effect. A NULL name returns NULL. POSIX uses that name for
   the program itself.
   Windows can ask for a click when it finds a library but cannot load
   it because a dependency is missing or the file is the wrong kind.
   A program without a desktop could wait forever. This call asks Windows
   to suppress those error windows for the calling thread and to restore
   its previous error mode after the load. */
void *port_host_dlopen(const char *name, int flags)
{
	unsigned long before;
	void *library;
	(void)flags;
	if (!name)
		return NULL;
	before = GetThreadErrorMode();
	SetThreadErrorMode(before | PORT_NO_ERROR_WINDOWS, NULL);
	library = LoadLibraryA(name);
	SetThreadErrorMode(before, NULL);
	return library;
}

void *port_host_dlsym(void *library, const char *name)
{
	return (void *)(uintptr_t)GetProcAddress(library, name);
}

int port_host_dlclose(void *library)
{
	return FreeLibrary(library) ? 0 : -1;
}

unsigned long port_host_last_error(void)
{
	return RtlGetLastWin32Error();
}

/* ---- gamepads that Windows has and its gamepad library does not ---- */

/* The system's list of input devices, as its documentation has it: the
   list's entries, what one entry is (a device of the general kind, with its
   maker, its model and its use) and its name. The name of a device that
   the gamepad library presents has "IG_" in it; that is the documented way
   to tell the two apart. */
struct port_input_device
{
	void *device;
	unsigned long kind; /* 2: neither a mouse nor a keyboard */
};

struct port_input_device_info
{
	unsigned long size, kind;
	unsigned long maker, model, version;
	unsigned short page, use; /* page 1: use 4 a joystick, use 5 a gamepad */
	unsigned long rest[2];
};

#define PORT_INPUT_NAME 0x20000007u
#define PORT_INPUT_INFO 0x2000000bu

typedef unsigned int (__stdcall *port_input_list_call)(struct port_input_device *, unsigned int *, unsigned int);
typedef unsigned int (__stdcall *port_input_info_call)(void *, unsigned int, void *, unsigned int *);

/* Return true if this library supplies both calls for enumerating raw input devices. */
static int port_find_input_calls(void *library, port_input_list_call *list, port_input_info_call *get_info)
{
	if (!library)
		return 0;
	*list = (port_input_list_call)port_host_dlsym(library, "GetRawInputDeviceList");
	*get_info = (port_input_info_call)port_host_dlsym(library, "GetRawInputDeviceInfoA");
	return *list && *get_info;
}

static int port_input_known_to_library(const char *name)
{
	for (; *name; name++)
		if ((name[0] | 0x20) == 'i' && (name[1] | 0x20) == 'g' && name[2] == '_')
			return 1;
	return 0;
}

/* every device on the raw input list, to be freed, and how many; NULL when Windows
   does not say. It is asked for the number first: a PC with lamps, fans and
   headsets of their own programs can have a hundred. (Room for a few more, as
   one may be plugged in between the two questions) */
static struct port_input_device *port_input_devices(port_input_list_call list, unsigned int *count)
{
	struct port_input_device *devices = NULL;
	unsigned int room = 0;
	if (list(NULL, &room, sizeof(*devices)) == 0 && room)
	{
		room += 8;
		devices = (struct port_input_device *)malloc(room * sizeof(*devices));
	}
	*count = devices ? list(devices, &room, sizeof(*devices)) : 0;
	if (*count == (unsigned int)-1)
	{
		free(devices);
		return NULL;
	}
	return devices;
}

/* Count joysticks and gamepads outside the gamepad library. Store only
   the first most entries in pads. The returned count can exceed most.
   Look for the device queries in the supplied library first, if any, then in user32.dll. */
int port_host_other_gamepads(void *library, struct port_host_pad *pads, int most)
{
	port_input_list_call list;
	port_input_info_call get_info;
	struct port_input_device *devices;
	unsigned int count, i;
	int found = 0;
	if (!port_find_input_calls(library, &list, &get_info))
	{
		/* Load once. The search asks every second, or every 250 ms while a pad outside the library is missing
		   from a port it had. */
		static void *system;
		if (!system)
			system = port_host_dlopen("user32.dll", RTLD_NOW);
		if (!port_find_input_calls(system, &list, &get_info))
			return 0;
	}
	devices = port_input_devices(list, &count);
	for (i = 0; devices && i < count; i++)
	{
		struct port_input_device_info info;
		char name[PORT_HOST_PAD_NAME];
		unsigned int size = sizeof(info);
		if (devices[i].kind != 2)
			continue;
		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if ((int)get_info(devices[i].device, PORT_INPUT_INFO, &info, &size) <= 0 ||
			info.page != 1 || (info.use != 4 && info.use != 5))
			continue;
		memset(name, 0, sizeof(name));
		size = sizeof(name) - 1;
		if ((int)get_info(devices[i].device, PORT_INPUT_NAME, name, &size) <= 0 || port_input_known_to_library(name))
			continue;
		if (found < most)
		{
			pads[found].model = (info.maker & 0xffff) << 16 | (info.model & 0xffff);
			memcpy(pads[found].name, name, sizeof(name));
		}
		found++;
	}
	free(devices);
	return found;
}

int port_host_report_pad(unsigned long model)
{
	switch (model)
	{
	case 0x054c05c4ul: /* PlayStation 4, first and second make */
	case 0x054c09ccul:
	case 0x054c0ba0ul: /* the wireless adapter for these */
	case 0x054c0ce6ul: /* PlayStation 5, the plain one and the Edge */
	case 0x054c0df2ul:
		return PORT_HOST_PAD_PLAYSTATION;
	case 0x057e2009ul:
		return PORT_HOST_PAD_SWITCH;
	case PORT_HOST_JOY_CON_LEFT:
	case PORT_HOST_JOY_CON_RIGHT:
	case PORT_HOST_JOY_CON_GRIP:
		return PORT_HOST_PAD_JOY_CON;
	default:
		return 0;
	}
}

/* ---- the system's wave calls (host_wave.h) ---- */

#define PORT_WAVE_LIBRARY_NAME_SIZE 260

/* the libraries loaded so far, by name, each with its table; guarded by
   one slim lock (a load is rare) */
static struct
{
	char name[PORT_WAVE_LIBRARY_NAME_SIZE];
	struct port_wave_calls calls;
} port_wave_loaded[PORT_WAVE_LIBRARIES];
static int port_wave_count;
static void *port_wave_lock; /* SRWLOCK */

/* each call's name and its place in the table */
static const struct
{
	const char *name;
	size_t offset;
} port_wave_names[] = {
	{"waveInOpen", offsetof(struct port_wave_calls, in_open)},
	{"waveInPrepareHeader", offsetof(struct port_wave_calls, in_prepare)},
	{"waveInAddBuffer", offsetof(struct port_wave_calls, in_add)},
	{"waveInStart", offsetof(struct port_wave_calls, in_start)},
	{"waveInReset", offsetof(struct port_wave_calls, in_reset)},
	{"waveInUnprepareHeader", offsetof(struct port_wave_calls, in_unprepare)},
	{"waveInClose", offsetof(struct port_wave_calls, in_close)},
	{"waveOutOpen", offsetof(struct port_wave_calls, out_open)},
	{"waveOutPrepareHeader", offsetof(struct port_wave_calls, out_prepare)},
	{"waveOutWrite", offsetof(struct port_wave_calls, out_write)},
	{"waveOutReset", offsetof(struct port_wave_calls, out_reset)},
	{"waveOutUnprepareHeader", offsetof(struct port_wave_calls, out_unprepare)},
	{"waveOutClose", offsetof(struct port_wave_calls, out_close)},
	{"waveOutPause", offsetof(struct port_wave_calls, out_pause)},
	{"waveOutRestart", offsetof(struct port_wave_calls, out_restart)},
	{"waveOutGetPosition", offsetof(struct port_wave_calls, out_position)},
};
#define PORT_WAVE_INPUT_CALLS 7  /* the first seven are the input's set */
#define PORT_WAVE_OUTPUT_CALLS 6 /* the next six the output's; the rest do not affect the output flag */
#define PORT_WAVE_CALLS ((int)(sizeof(port_wave_names) / sizeof(port_wave_names[0])))

const struct port_wave_calls *PORT_HOST_CALL port_host_wave_calls(const char *library)
{
	const struct port_wave_calls *result = NULL;
	const char *name = library && *library ? library : "winmm.dll";
	int i;
	if (strlen(name) >= sizeof(port_wave_loaded[0].name))
		return NULL;
	AcquireSRWLockExclusive(&port_wave_lock);
	for (i = 0; i < port_wave_count && !result; i++)
		if (strcmp(port_wave_loaded[i].name, name) == 0)
			result = &port_wave_loaded[i].calls;
	if (!result && port_wave_count < PORT_WAVE_LIBRARIES)
	{
		void *loaded = port_host_dlopen(name, 0);
		if (loaded)
		{
			struct port_wave_calls *calls = &port_wave_loaded[port_wave_count].calls;
			memset(calls, 0, sizeof(*calls));
			calls->input = calls->output = 1;
			for (i = 0; i < PORT_WAVE_CALLS; i++)
			{
				port_library_call call = GetProcAddress(loaded, port_wave_names[i].name);
				/* Copy the function pointer into the field at this offset.
				   Each field has its own function type. The loop uses the
				   same byte copy for all of them. */
				memcpy((char *)calls + port_wave_names[i].offset, &call, sizeof(call));
				if (call)
					continue;
				if (i < PORT_WAVE_INPUT_CALLS)
					calls->input = 0;
				else if (i < PORT_WAVE_INPUT_CALLS + PORT_WAVE_OUTPUT_CALLS)
					calls->output = 0;
			}
			strcpy(port_wave_loaded[port_wave_count].name, name);
			result = calls;
			port_wave_count++;
		}
	}
	ReleaseSRWLockExclusive(&port_wave_lock);
	return result;
}

/* ---- math ---- */

/* This covers every finite nonzero power of two in a double, down to
   2^-1074, while keeping the whole exponent safe to convert to int. */
#define PORT_EXP2_SPLIT_LIMIT 2000.0

/* Returns 2 raised to the power x. When the floor is strictly within
   the split limit, ldexp applies the whole power and exp handles the fraction.
   For other exponents, including NaN, exp handles the whole calculation. */
double port_host_exp2(double x)
{
	const double ln2 = 0.693147180559945309417;
	double whole = floor(x);
	if (!(whole > -PORT_EXP2_SPLIT_LIMIT && whole < PORT_EXP2_SPLIT_LIMIT))
		return exp(x * ln2);
	return ldexp(exp((x - whole) * ln2), (int)whole);
}

/* Returns x raised to the power y as a float. Keeping the definition
   outside host_windows.h hides a constant base of 2 from the compiler.
   Otherwise it can replace pow with exp2, which msvcrt.dll lacks. */
float port_host_powf(float x, float y)
{
	return (float)pow(x, y);
}

/* SSE's conversions round in the current rounding mode. The compiler's
   own vector forms are used directly: its SSE header includes a C library
   header, which a Windows build here does not have. */
typedef double port_two_doubles __attribute__((__vector_size__(16)));
typedef float port_four_floats __attribute__((__vector_size__(16)));

__attribute__((target("sse2"))) long port_host_lrint(double x)
{
	port_two_doubles value = {x, 0};
	return __builtin_ia32_cvtsd2si(value);
}

__attribute__((target("sse2"))) long port_host_lrintf(float x)
{
	port_four_floats value = {x, 0, 0, 0};
	return __builtin_ia32_cvtss2si(value);
}

#endif
