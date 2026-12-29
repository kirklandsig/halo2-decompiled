/* port/runtime/windows/start_calls.h: what every part of the port's Windows start-up (start.c) uses: the calls of the C
   library and of the system, the calls of the port's that an image may be without, and words for the standard error. */
#ifndef PORT_WINDOWS_START_CALLS_H
#define PORT_WINDOWS_START_CALLS_H

#include <stddef.h>

#define PORT_IMPORT __declspec(dllimport)

/* ---- the C library's calls (start_ucrtbase.c supplies atexit for ucrtbase.dll) ---- */

int __cdecl atexit(void (__cdecl *function)(void));
void __cdecl _cexit(void);
int __cdecl _flushall(void);
long __cdecl strtol(const char *text, char **end, int base);
int __cdecl _write(int handle, const void *data, unsigned int size);
/* whether a file is there (mode 0; the result is 0 when it is), and a file's removal. start_watch.h removes the request
   file, by which somebody asks for the threads' places */
int __cdecl _access(const char *path, int mode);
int __cdecl _unlink(const char *path);
unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, void *argument);

/* ---- the system's (kernel32.dll, ntdll.dll, winmm.dll; standard calls) ---- */

PORT_IMPORT __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
PORT_IMPORT void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT int __stdcall SetConsoleCtrlHandler(int (__stdcall *handler)(unsigned long event), int add);
PORT_IMPORT void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
/* ntdll.dll's wait and close: the usual ones are names the game uses */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const long long *timeout);
PORT_IMPORT long __stdcall NtClose(void *handle);
/* a crash's report and the process's end: kernel32.dll's stack
   guarantee, ntdll.dll's memory query, kernel32.dll's protection change,
   ntdll.dll's thread start, which takes no lock of the C library's or the
   heap's, and kernel32.dll's process end, which runs no DLL's code
   (port_end_process in start_exit.h) */
PORT_IMPORT int __stdcall SetThreadStackGuarantee(unsigned long *size);
PORT_IMPORT long __stdcall NtQueryVirtualMemory(void *process, const void *address, int information, void *data,
	unsigned long size, unsigned long *written);
PORT_IMPORT int __stdcall VirtualProtectEx(void *process, void *address, unsigned long size, unsigned long protection,
	unsigned long *old_protection);
PORT_IMPORT long __stdcall RtlCreateUserThread(void *process, void *security, unsigned char suspended,
	unsigned long zero_bits, unsigned long stack_reserve, unsigned long stack_commit,
	long (__stdcall *routine)(void *argument), void *argument, void **thread, void *client_id);
PORT_IMPORT int __stdcall TerminateProcess(void *process, unsigned int status);
PORT_IMPORT unsigned int __stdcall timeBeginPeriod(unsigned int milliseconds);
/* this process, for the calls that ask for one */
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
/* LoadLibraryA and GetProcAddress let port_system_rules look up
   SetProcessInformation by name. Windows versions before 8 lack that
   call. If the program imports it directly, those versions refuse to
   start the program and show a window that names the missing call
   without telling the player what to do. */
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT void *__stdcall GetProcAddress(void *library, const char *name);
/* SetProcessInformation (kernel32.dll) sets the system's rules for the program. Kind 4 is its power throttling. The data
   is then three words: the structure's version (1), the rules the program sets and their states */
typedef int (__stdcall *port_process_information_call)(void *process, int kind, void *data, unsigned long size);
PORT_IMPORT unsigned int __stdcall GetErrorMode(void);
PORT_IMPORT unsigned int __stdcall SetErrorMode(unsigned int mode);
/* a thread held still while a report reads its registers and stack, and let go again (start_places.h) */
PORT_IMPORT unsigned long __stdcall SuspendThread(void *thread);
PORT_IMPORT unsigned long __stdcall ResumeThread(void *thread);
PORT_IMPORT int __stdcall GetThreadContext(void *thread, void *context);
/* the process's threads, listed for the reports of their places (a snapshot:
   0x4 lists the threads), and a thread's information block (ntdll.dll's;
   class 0 gives its address) */
PORT_IMPORT void *__stdcall CreateToolhelp32Snapshot(unsigned long flags, unsigned long process);
PORT_IMPORT int __stdcall Thread32First(void *snapshot, void *entry);
PORT_IMPORT int __stdcall Thread32Next(void *snapshot, void *entry);
PORT_IMPORT long __stdcall NtQueryInformationThread(void *thread, int information, void *data, unsigned long size,
	unsigned long *written);

/* The linker defines __ImageBase at the first byte of the loaded PE image. */
extern char __ImageBase[];

/* ---- the gamepad backend's motor stop (port/runtime/gamepad_windows.c;
   host_input.h): a weak name, null in an image without the backend ---- */

void __cdecl port_windows_gamepads_motors_off(void) __attribute__((weak));

static void port_motors_off(void)
{
	if (port_windows_gamepads_motors_off)
		port_windows_gamepads_motors_off();
}

/* ---- port_log_ready makes the log ready for the lines the program ends
   with. Call it before them. A log that has grown too long loses its middle
   (a cut, port/runtime/log_limit.c), and a line written during a cut could
   be cut off with it. The call waits for a cut that is under way, two
   seconds at most, and lets no more begin. The lines are written then all
   the same. port_log_settle (runtime.h) is a weak name too ---- */

void __cdecl port_log_settle(void) __attribute__((weak));

static void port_log_ready(void)
{
	if (port_log_settle)
		port_log_settle();
}

/* ---- text to the standard error, without the C library's print calls
   (ucrtbase.dll exports none of the old ones; its own are inline in
   Microsoft's headers) ---- */

static void port_say(const char *text)
{
	size_t length = 0;
	while (text[length])
		length++;
	_write(2, text, (unsigned int)length);
}

/* port_hex, port_text and port_decimal append text and return the next
   free position. The caller supplies enough room and adds the terminating
   zero after the last call. port_hex writes "0x" and eight hex digits. */
static char *port_hex(char *text, unsigned long value)
{
	int i;
	*text++ = '0';
	*text++ = 'x';
	for (i = 28; i >= 0; i -= 4)
		*text++ = "0123456789abcdef"[(value >> i) & 15];
	return text;
}

static char *port_text(char *at, const char *text)
{
	while (*text)
		*at++ = *text++;
	return at;
}

/* a number in decimal at text */
static char *port_decimal(char *text, unsigned long value)
{
	char digits[12], *at = digits + sizeof(digits);
	*--at = 0;
	do
		*--at = (char)('0' + value % 10);
	while ((value /= 10) != 0);
	return port_text(text, at);
}

/* the calling thread's id, from its thread information block (the
   system's call for it is a name the game uses) */
static unsigned long port_thread_id(void)
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

#endif
