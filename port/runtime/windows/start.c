/* port/runtime/windows/start.c: the port's start-up on Windows, the
   program's entry point (link with /ENTRY:port_windows_start). It takes
   the place of the static part of Microsoft's C library, so a Windows
   build of the port needs only the C library DLL and the system DLLs, each
   through an import library (which can be made from the DLL's own export
   list). One more object goes with it, the one for the C library DLL the
   image is linked against: start_msvcrt.c for msvcrt.dll, the older system
   library, or start_ucrtbase.c for ucrtbase.dll, today's.

   In order, the start-up:
   1. sets a crash filter: an exception nothing handles writes its code,
      its address and, for an access violation, the address read or
      written, with the image's callers found on the faulting thread's
      stack (below), to the standard error, stops the gamepads' motors
      (below), writes where every thread of the process is (the threads
      at a crash, below), says in a last line in words what happened and
      in which library, and ends the program with status 3 (rather than
      starting a debugger or the system's error window), and keeps room
      at the bottom of the main thread's stack for a stack overflow's
      report (below);
   2. asks for the system timer's 1 ms period (winmm.dll's
      timeBeginPeriod): the runtime's sleeps are Windows sleeps, which
      otherwise end only on the timer's default period of about 15.6 ms,
      so a sleep to the next 60 Hz frame (16.7 ms) would take two periods,
      31 ms. The system drops the request when the program ends. Windows 11
      also stops honouring it while the program's window is hidden or
      covered, unless the program says otherwise, so the start-up does
      (SetProcessInformation, looked up by its name since a Windows before
      8 has none; one that does not know that rule refuses the call, which
      changes nothing there). It also asks for no
      window when a drive is not ready (SetErrorMode): the call that met it
      fails instead, as the runtime expects;
   3. has the C library DLL make the program's arguments and environment
      (the DLL's own file, port_windows_c_library_start);
   4. sets a handler for the console's events (Ctrl+C and the others,
      below), so the program ends through exit when one comes;
      Then it has the runtime hold the program's fixed places in memory
      (port/runtime/places_windows.c). Where something sits in one, the
      program goes on from here in a new process, whose places were held
      before it ran, and this one waits and ends with its status;
   5. runs the C++ initializers, the static constructors, that clang lists
      in the .CRT$XC sections (constructors with a priority in .CRT$XCA
      and a number, the rest in .CRT$XCU), between the two markers below:
      the linker sorts the .CRT$XC sections by the text after the $;
   6. calls main with the arguments and the environment. That is the C
      function main (symbol _main); a main under the plain symbol "main",
      as port/link/start.cpp names its own so that ELF builds of every
      target find it, is taken when no _main is defined (the linker's
      alternate name below);
   7. writes out the C library's buffered streams (_flushall) and calls
      exit with main's result. The streams are written before exit, not
      left to it: under Wine a program whose other thread is in its last
      steps when the main thread calls exit can end there and then, before
      the C library has written anything (seen with the runtime's clock and
      threads test on a busy host, about one run in five).
   Whatever ends the program, exit's functions have 15 seconds, and then the
   process ends with no last call of any library's (port_end_process).

   The program's manifest. Windows reads a few settings of a program from
   a text inside it, before its first instruction runs. This file carries
   that text (a resource, made below by hand, so that a build needs no
   resource compiler), with three settings:
   - the code page of the plain calls is UTF-8 (Windows 10 version 1903 and
     later). The port keeps paths, settings and arguments as bytes; in the
     system's old code page a folder with a letter from another alphabet, a
     user's own folder among them, comes to the program with "?" in its
     place and nothing in it can be opened (host_windows.c, "names");
   - paths longer than 260 characters are taken where the system's owner
     has allowed them (the host layer needs no such leave for its own
     calls; the C library's and other libraries' do);
   - the program runs with its caller's rights. Without this line Windows
     treats a 32-bit program as one from before it had such rules: what it
     writes under a protected folder goes, unsaid, to a hidden copy
     elsewhere, and a file name such as "setup" or "update" makes it ask
     for the administrator's rights.
   An image has one manifest: the linker (lld-link) refuses a second object
   or .res file with resources, so an icon or another setting has to be
   added here.

   exit and on_exit. glibc's on_exit registers an exit-time function that
   gets the status exit was called with; port/link/start.cpp registers the
   end of a run with it (the run ends at once with that status, so the
   game's static destructors, registered earlier, never run). The Windows
   C libraries have no on_exit, and their atexit functions get no status.
   So this file defines exit: it keeps the status, then runs the C
   library's exit-time functions and writes its streams (_cexit, as the
   DLL's own exit does) and ends the process with that status. The image's
   objects call exit by its plain name and the linker takes this
   definition, an object, before any import library; nothing may import
   the DLL's exit (__imp__exit), whose import library member would then
   define exit a second time. Each on_exit registration takes one of
   PORT_ON_EXIT_PLACES places, each a function registered with the C
   library's atexit, so it runs in its turn among the atexit functions, as
   on Linux, and gets the kept status (main's result when main returns).
   Only one thread ends the program: a thread that calls exit while
   another is already in it waits there until the process ends (the C
   library would give the second an empty list at once, and it would end
   the process while the first one's exit-time functions were still
   running).

   Ctrl+C. By the system's default a console program ends at once on
   Ctrl+C, Ctrl+Break, the console window's closing, a log-off or a
   shutdown: no exit-time function runs, so the gamepads' motors would be
   left running (the runtime stops them at exit), the sound output's file
   unfinished. The start-up's handler says which event came on the
   standard error and ends the program through exit, with the status the
   system's default gives (0xc000013a). The system calls a handler on a
   thread it makes for the event and holds the next event back until the
   handler returns. So for Ctrl+C and Ctrl+Break the handler starts a
   thread of the program's own to call exit and returns at once: a second
   press then reaches the handler again, which leaves it to the system's
   default, and the process ends there and then (the way out when an
   exit-time function never finishes), with no exit-time function: the
   handler stops the gamepads' motors first (below). For the other events
   the system ends the process as soon as the handler returns, and after a
   few seconds whatever it does, so exit runs on the event's own thread,
   after the handler has stopped the motors (an exit-time function that
   takes longer than the system waits would leave them running). The
   game's threads keep running while the exit-time functions run, as they
   do when a thread of the game's calls exit.

   The callers. A report names the image's callers found on a thread's
   stack, most recent first: the words from the stack pointer to the
   stack's top (its bounds from the thread information block, so a bad
   stack pointer makes no second fault in here) that point into the
   image's code just after a call instruction (a direct call, or an
   indirect one through a register or memory), up to
   PORT_REPORT_CALLERS of them. Other words that point into the image
   (data, function addresses, stale values) are left out. A caller may
   still be stale: a return address an earlier call left on the stack.

   Thread-local variables. A variable a thread has its own copy of
   (__thread in the port's C code) needs, in a Windows image, what the
   static part of Microsoft's C library gives: the image's thread-local
   directory (_tls_used, which the linker finds by its name and puts in
   the image's header), the first and last bytes of the variables'
   initial values (_tls_start and _tls_end, around the compiler's .tls$
   section), the index the system gives the image (_tls_index) and the
   place of the threads' array of blocks in the thread information block
   (_tls_array, the number 0x2c). This file defines them, so a port file
   may use __thread on Windows as on Linux: the system makes each
   thread's block at its start, for every thread however it was started.
   The list of thread-local callbacks (between the two markers in
   .CRT$XLA and .CRT$XLZ) holds one of the start-up's own, in .CRT$XLB:
   the threads as they start (below); a port file that adds one, as C++
   variables with constructors would, has it called by the system too.

   The threads as they start: the system
   calls the image's thread-local callbacks on each thread as it begins
   (the main thread before the entry point) and as it ends, before any of
   the thread's own code, however the thread was made. The start-up's
   callback keeps each thread's id and its stack's range (from its
   thread information block: the stack's lowest reserved address and its
   top), and with HALO2_PORT_WINDOWS_NEW_THREADS=1 writes a line for each
   on the standard error, "port windows: new thread ID (the main thread);
   stack LOW to TOP", and "port windows: ended thread ID" at its end: the
   threads seen before the start-up read the setting (the main thread,
   and any the system or the C library made before it) when it reads it,
   every later one as it begins. So a host's record of a fault, which
   gives the faulting thread's stack pointer, tells a thread of the
   program from one a host library made: only the program's threads, the
   ones that run its code, have lines, and the image's own threads have
   8 MB stacks (the link's /STACK), as many host library threads do. The
   callback reads only the thread's own information block and keeps its
   numbers without a lock; with the setting off it writes nothing and
   calls nothing.

   A timed run: with HALO2_PORT_WINDOWS_SECONDS set to a number of
   seconds, the start-up says on the standard error when it calls main,
   and a thread (started before the static constructors, and running
   before main is called: under Wine a program that ended while that
   thread was still starting was killed with signal 11, 73 and 98 of 1,200
   short runs) ends the program after that many seconds, saying so, with
   where the main thread is at that moment (its instruction and its
   callers), and then where every thread of the process is: its
   instruction and stack pointers, its stack's top and the words from its
   stack pointer up (HALO2_PORT_WINDOWS_STACK_WORDS of them, 256 unless
   set, at most 4096), one line a thread in the crash report's form, as
   the Linux run reads its threads at its time limit (port/link.py, which
   names the words by the image's map). It ends the program through exit with status 5, as the Linux
   port's time limit does (port/link/time_limit.c), so the exit-time
   functions run (the sound output is closed, the gamepads' motors
   stopped); should they not be done in PORT_TIME_FALLBACK_SECONDS, the
   process ends there and then with the same status, and so it does when
   the threads' places are not done in PORT_PLACES_SECONDS (the fallback's
   thread starts before they are read). port/probe.py's Wine
   runs use it: the probe never stops a Wine process, the program ends
   itself.

   The threads at a crash. After the crash
   line the report gives every thread's place, in the lines of the time
   limit's list, under a line of its own: "port windows: the threads at
   the crash: N ...". The thread that crashed comes first, with the
   registers the exception left (its instruction and stack pointers at
   the fault, and the stack words from there up: the exception's own
   frames lie below them); the others are held still in turn as at the
   time limit. A thread of the report's own writes the list (started
   through ntdll.dll's call, as after a stack overflow) and ends the
   program, while the thread that crashed waits for it: the list of
   threads takes the heap's lock, which the thread that crashed, or one
   that never runs again, may hold. Should the list not be done in
   PORT_PLACES_SECONDS, the thread that crashed says so and ends the
   process at once (the system's call that runs no DLL's code); should
   no thread start, it says so and ends the program as before. The
   motors are stopped before the list and again after it. One list is
   written a run: a crash after the time limit's list has begun writes
   its line alone, and the time limit's thread, waking while a crash's
   report is being written, leaves the end to it. A second thread that
   crashes meanwhile writes its line and waits; a fault in the report
   itself, on the thread that crashed first, ends the process at once.
   HALO2_PORT_WINDOWS_STACK_WORDS sets the words a thread here too.

   The threads on request (for the samples
   of a run nobody stops from outside): with
   HALO2_PORT_WINDOWS_PLACES_FILE set to a file's path, a thread of the
   start-up's own (started before the static constructors, as the time
   limit's) looks for that file every PORT_REQUEST_MS milliseconds. When
   the file is there it writes every thread's place but its own, as at
   the time limit, under "port windows: the threads at request N: ...",
   N counting the requests from 1, and then removes the file: whoever
   made it finds the whole answer on the standard error once the file is
   gone. The lists never mix: each list is written under one lock, which
   the time limit's and a crash's wait for, and no request is answered
   once either has begun. The request thread is one more thread in those
   two lists. Should the file not go away when removed, the thread says
   so and answers no more.

   port_host_interrupt (port/runtime/host_faults.h): the port's own code
   (the window, when its close button is pressed) ends the run as Ctrl+C
   does: the same line on the standard error, a thread of the program's
   own calls exit with the status the system's default gives
   (0xc000013a), and the call returns at once, as the console's handler
   does. It counts as the first console event: a Ctrl+C after it ends the
   process there and then. Once a console event or an interrupt is ending
   the program, another interrupt does nothing.

   The gamepads' motors. The runtime stops them at exit (an exit-time
   function, input.c), and a host may leave a gamepad's motors running
   after the program that started them has ended. The crash report ends
   the program with no exit-time function, and the time limit's exit-time
   functions may not finish, so each stops them itself first, through the gamepad backend's
   port_windows_gamepads_motors_off (gamepad_windows.c), which takes no
   lock: the thread that crashed may hold one. So does the console's
   handler on a second event (the system's default then ends the process
   with no exit-time function: the first event's exit-time functions may
   hold a lock and never finish) and before exit after the console's
   closing or the session's end (the system ends the process a few
   seconds after the event, whatever its exit-time functions are doing).
   A game thread that sets the motors going again after the stop keeps
   them so until the process ends, a moment later. The name is a weak one
   here, so an image without the backend (the start-up's own test, the
   compiler layer's runtime test) links and has nothing to stop. After a
   stack overflow a fresh thread stops them (below).

   Started by itself. A player's folder (port/window/demo.py) holds the
   game's program, halo2-port.exe (image-LIBRARY.exe in the link's own
   folder), and play.cmd, which starts it with
   the settings that name the player's files and open the window. A player
   may double-click the program instead: it would run with no window and
   none of the game's files, behind a text window that says nothing. So a
   program whose file name begins with either, started with none of the
   settings play.cmd always makes (HALO2_PORT_DRIVE_D, HALO2_PORT_ROOT and
   HALO2_PORT_WINDOW), says that play.cmd starts it and ends with status 2,
   before anything of the program has run, when play.cmd is beside it, or
   when the text window is the program's alone, as after a double click.
   The second also holds inside a ZIP file, from which the system takes the
   one file that was clicked, so the words then say to unpack the whole
   file. A text window that is the program's alone would close with the
   words unread, so it waits for Enter. A program with another name, or one
   of the settings, starts as ever.

   A stack overflow. The system raises it when a thread's stack reaches
   its last pages, and the crash filter then runs on what is left of that
   stack. Under Wine that was less than a page: Wine commits a thread's
   whole stack, with one guard page near its bottom, and raises the
   overflow there, so the exception's own frames (3,144 bytes down to the
   filter, measured) reached the last page, and Wine ended the thread
   there and then (the process with status 1 when it was the only one),
   before the filter had written a word. So each thread keeps room, of
   PORT_STACK_ROOM bytes (port_windows_stack_room: the main thread here,
   before main; each thread the runtime starts in host_windows.c): the
   system's stack guarantee of that many bytes (on Windows that is what
   the system leaves after an overflow) and, when that place of the stack
   is already committed (Wine's stacks; on Windows a stack is committed as
   it grows, and the guarantee does it alone), a guard page there, so the
   overflow comes when the stack reaches it. A stack smaller than
   PORT_STACK_ROOM_LEAST bytes is left as it is. The stack a thread can
   use is that much smaller.
   After an overflow the filter, on the faulting thread, starts a fresh
   thread with a stack of its own (through ntdll.dll's call, which takes
   no lock of the C library's or the heap's) to write the line, stop the
   motors, write the threads' places and end the program, and waits for
   it. Should it not start, or
   not end the program in PORT_OVERFLOW_SECONDS and the places' time (a lock it waits for that
   the faulting thread holds: the loader's at a thread's start, or one in
   the gamepad library), the faulting thread writes the line if the fresh
   one had not, stops the motors itself in the room left, and ends the
   process through the system's call that runs no DLL's code.

   Every Windows call here is one whose name the game does not use, so no
   import clashes with the runtime's own names (host_windows.h). Plain C;
   only the compiler's own headers. Built only for Windows. */

#ifdef _WIN32

#include <stddef.h>

#include "../host_settings.h"

#define PORT_IMPORT __declspec(dllimport)

/* ---- the C library's calls (both DLLs export these) ---- */

int __cdecl atexit(void (__cdecl *function)(void));
void __cdecl _cexit(void);
int __cdecl _flushall(void);
long __cdecl strtol(const char *text, char **end, int base);
int __cdecl _write(int handle, const void *data, unsigned int size);
int __cdecl _read(int handle, void *data, unsigned int size);
/* the request file (above): whether it is there (mode 0), and its removal */
int __cdecl _access(const char *path, int mode);
int __cdecl _unlink(const char *path);
unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, void *argument);

/* ---- the system's (kernel32.dll, winmm.dll; standard calls) ---- */

PORT_IMPORT __declspec(noreturn) void __stdcall ExitProcess(unsigned int status);
PORT_IMPORT void *__stdcall SetUnhandledExceptionFilter(long (__stdcall *filter)(void *information));
PORT_IMPORT unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
PORT_IMPORT int __stdcall SetConsoleCtrlHandler(int (__stdcall *handler)(unsigned long event), int add);
/* the programs that share this one's text window: how many there are */
PORT_IMPORT unsigned long __stdcall GetConsoleProcessList(unsigned long *list, unsigned long size);
PORT_IMPORT void *__stdcall OpenThread(unsigned long access, int inherit, unsigned long id);
/* ntdll.dll's wait and close: the usual ones are names the game uses */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const long long *timeout);
PORT_IMPORT long __stdcall NtClose(void *handle);
/* a stack overflow (above): kernel32.dll's stack guarantee, ntdll.dll's
   memory query, kernel32.dll's protection change, ntdll.dll's thread
   start, which takes no lock of the C library's or the heap's, and
   kernel32.dll's process end, which runs no DLL's code */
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
/* the system's rules for the program (kernel32.dll): kind 4 is its power
   throttling, three words: the form's version (1), the rules the program
   sets and their states */
PORT_IMPORT void *__stdcall GetCurrentProcess(void);
/* the rule's call, looked up by name: a Windows before 8 has none, and a
   program that imports it is refused there before its first line, with a
   window that names the call and nothing the player could do */
PORT_IMPORT void *__stdcall LoadLibraryA(const char *name);
PORT_IMPORT void *__stdcall GetProcAddress(void *library, const char *name);
typedef int (__stdcall *port_process_information_call)(void *process, int kind, void *data, unsigned long size);
PORT_IMPORT unsigned int __stdcall GetErrorMode(void);
PORT_IMPORT unsigned int __stdcall SetErrorMode(unsigned int mode);
/* the main thread held still while the time limit reads its place */
PORT_IMPORT unsigned long __stdcall SuspendThread(void *thread);
PORT_IMPORT unsigned long __stdcall ResumeThread(void *thread);
PORT_IMPORT int __stdcall GetThreadContext(void *thread, void *context);
/* the process's threads, listed for the time limit's report (a snapshot:
   0x4 lists the threads), and a thread's information block (ntdll.dll's;
   class 0 gives its address) */
PORT_IMPORT void *__stdcall CreateToolhelp32Snapshot(unsigned long flags, unsigned long process);
PORT_IMPORT int __stdcall Thread32First(void *snapshot, void *entry);
PORT_IMPORT int __stdcall Thread32Next(void *snapshot, void *entry);
PORT_IMPORT long __stdcall NtQueryInformationThread(void *thread, int information, void *data, unsigned long size,
	unsigned long *written);

/* ---- the gamepad backend's motor stop (port/runtime/gamepad_windows.c;
   host_input.h): a weak name, null in an image without the backend ---- */

void __cdecl port_windows_gamepads_motors_off(void) __attribute__((weak));

static void port_motors_off(void)
{
	if (port_windows_gamepads_motors_off)
		port_windows_gamepads_motors_off();
}

/* ---- the log's cut (port/runtime/player.c, runtime.h): a weak name too.
   Before the lines the program ends with: the log's middle may be on its way
   out just then, and a line written meanwhile would be cut off with it. Two
   seconds at most, then the lines are written all the same ---- */

void __cdecl port_log_settle(void) __attribute__((weak));

static void port_log_ready(void)
{
	if (port_log_settle)
		port_log_settle();
}

/* ---- the runtime's list of the memory written code runs in
   (port/runtime/memory.c; host_memory.h): a weak name too, null in an
   image without the runtime ---- */

const char *__cdecl port_host_code_memory_name(const void *address, unsigned int *offset) __attribute__((weak));

/* ---- the graphics backend's end (port/graphics/graphics_vulkan.c): a weak
   name too, null in an image without the backend ---- */

void __cdecl port_vulkan_end(void) __attribute__((weak));

/* ---- the program's fixed places held, by a new start of the program
   where that is what it takes (port/runtime/places_windows.c): a weak name
   too, null in an image without the runtime ---- */

void __cdecl port_windows_places(void) __attribute__((weak));
/* settings.c's, weak for the same reason */
void __cdecl port_settings_load(void) __attribute__((weak));
void __cdecl port_settings_say(void) __attribute__((weak));

/* the image's own first byte, its PE header behind it (the linker's) */
extern char __ImageBase[];

/* ---- the C library DLL's own start: start_msvcrt.c or start_ucrtbase.c ---- */

/* has the DLL make the program's arguments and environment; 0, or -1 when
   it could not */
int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

/* ---- main ---- */

/* the C function main; a main under the plain symbol "main" stands in for
   it when the image defines no _main */
int __cdecl main(int argc, char **argv, char **environment);
#pragma comment(linker, "/alternatename:_main=main")

/* ---- the C++ initializers: the two markers ---- */

typedef void (__cdecl *port_initializer)(void);
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
__declspec(allocate(".CRT$XCA")) __attribute__((used))
static const port_initializer port_first_initializer = 0;
__declspec(allocate(".CRT$XCZ")) __attribute__((used))
static const port_initializer port_last_initializer = 0;

/* ---- thread-local variables (above): what the static part of
   Microsoft's C library defines for them. The compiler puts the
   variables' initial values in .tls$; the linker sorts the .tls sections
   by the text after the $, so the two bytes below stand before and after
   them ---- */

/* the index the system gives the image's thread-local block; the
   compiler's code reads it at every access */
unsigned long _tls_index = 0;

#pragma section(".tls", read, write)
#pragma section(".tls$ZZZ", read, write)
__declspec(allocate(".tls")) char _tls_start = 0;
__declspec(allocate(".tls$ZZZ")) char _tls_end = 0;

/* the thread-local callbacks: none of the start-up's own, between two
   null markers (the list the directory gives starts after the first and
   ends at the second) */
typedef void (__stdcall *port_tls_callback)(void *image, unsigned long reason, void *reserved);
#pragma section(".CRT$XLA", read)
#pragma section(".CRT$XLZ", read)
__declspec(allocate(".CRT$XLA")) __attribute__((used))
const port_tls_callback __xl_a = 0;
__declspec(allocate(".CRT$XLZ")) __attribute__((used))
const port_tls_callback __xl_z = 0;

/* the image's thread-local directory (IMAGE_TLS_DIRECTORY32), which the
   linker finds by this name: the initial values' first and last
   addresses, the index's, the callbacks', the zero fill's size (none: the
   values' section holds every byte) and the alignment (the linker's to
   fill in) */
#pragma section(".rdata$T", read)
__declspec(allocate(".rdata$T")) __attribute__((used))
const struct
{
	const char *start, *end;
	unsigned long *index;
	const port_tls_callback *callbacks;
	unsigned long zero_fill, characteristics;
} _tls_used = { &_tls_start, &_tls_end, &_tls_index, &__xl_a + 1, 0, 0 };

/* where a thread's information block holds its array of thread-local
   blocks: a number, not a variable (the compiler's code reads %fs at it) */
__asm__(".globl __tls_array\n.set __tls_array, 0x2c\n");

/* ---- the program's manifest (above): a resource of type 24 with the
   name 1, which is a program's own. The resource tree has three levels
   (type, name, language 1033), each a directory of 16 bytes and one entry
   of 8 (a number, and the next level's place from the tree's start with
   the top bit set, or the data's); then the data's own entry: its address
   from the image's base, its bytes, its code page and a zero. The linker
   puts .rsrc$01 before .rsrc$02 and gives the image's header the tree's
   place. A build with a name (port/link.py) has its details before it, a
   resource of type 16, from the file PORT_VERSION_FILE
   (port/link/version_resource.py): the linker takes the resources of one
   object only, so they are here too ---- */

#ifdef PORT_VERSION_FILE
__asm__(
	".section .rsrc$01,\"dr\"\n"
	".p2align 2\n"
	".long 0, 0, 0\n.short 0, 2\n.long 16, 0x80000020, 24, 0x80000060\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1, 0x80000038\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1033, 0x50\n"
	".rva port_version_details\n"
	".long port_version_end - port_version_details, 0, 0\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1, 0x80000078\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1033, 0x90\n"
	".rva port_manifest_text\n"
	".long port_manifest_end - port_manifest_text, 0, 0\n"
	".section .rsrc$02,\"dr\"\n"
	".p2align 2\n"
	"port_version_details:\n"
	".incbin \"" PORT_VERSION_FILE "\"\n"
	"port_version_end:\n"
	".p2align 2\n"
	".text\n");
#else
__asm__(
	".section .rsrc$01,\"dr\"\n"
	".p2align 2\n"
	".long 0, 0, 0\n.short 0, 1\n.long 24, 0x80000018\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1, 0x80000030\n"
	".long 0, 0, 0\n.short 0, 1\n.long 1033, 0x48\n"
	".rva port_manifest_text\n"
	".long port_manifest_end - port_manifest_text, 0, 0\n"
	".text\n");
#endif
__asm__(
	".section .rsrc$02,\"dr\"\n"
	".p2align 2\n"
	"port_manifest_text:\n"
	".ascii \"<?xml version='1.0' encoding='UTF-8' standalone='yes'?>\\n\"\n"
	".ascii \"<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'>\\n\"\n"
	".ascii \"<trustInfo xmlns='urn:schemas-microsoft-com:asm.v3'><security><requestedPrivileges>\"\n"
	".ascii \"<requestedExecutionLevel level='asInvoker' uiAccess='false'/>\"\n"
	".ascii \"</requestedPrivileges></security></trustInfo>\\n\"\n"
	".ascii \"<application xmlns='urn:schemas-microsoft-com:asm.v3'><windowsSettings>\"\n"
	".ascii \"<activeCodePage xmlns='http://schemas.microsoft.com/SMI/2019/WindowsSettings'>UTF-8</activeCodePage>\"\n"
	".ascii \"<longPathAware xmlns='http://schemas.microsoft.com/SMI/2016/WindowsSettings'>true</longPathAware>\"\n"
	".ascii \"</windowsSettings></application>\\n</assembly>\\n\"\n"
	"port_manifest_end:\n"
	".p2align 2\n"
	".text\n");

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

/* "0x" and eight hex digits at text */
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

/* ---- the callers on a stack ---- */

/* the callers a report names at most (the Linux run's report names
   twelve: port/link) */
#define PORT_REPORT_CALLERS 12

/* the image's code: the span of its executable sections, from the section
   table behind the PE header */
static void port_code_span(unsigned long *start, unsigned long *end)
{
	unsigned char *pe = (unsigned char *)__ImageBase + *(unsigned long *)(__ImageBase + 0x3c);
	unsigned int sections = *(unsigned short *)(pe + 6), i;
	unsigned char *section = pe + 24 + *(unsigned short *)(pe + 20);
	*start = *end = 0;
	for (i = 0; i < sections; i++, section += 40)
	{
		/* IMAGE_SCN_MEM_EXECUTE; the section's place and size in memory */
		unsigned long first = (unsigned long)__ImageBase + *(unsigned long *)(section + 12);
		unsigned long last = first + *(unsigned long *)(section + 8);
		if (!(*(unsigned long *)(section + 36) & 0x20000000ul))
			continue;
		if (!*start || first < *start)
			*start = first;
		if (last > *end)
			*end = last;
	}
}

/* 1 when an address in the image's code follows a call instruction (a
   return address): e8 and a 32-bit offset, or ff /2 with any register or
   memory operand (a register; a base register with no, an 8-bit or a
   32-bit displacement; an index byte; a 32-bit address). The 7 bytes
   before it are in the code span */
static int port_follows_call(unsigned long word, unsigned long code_start, unsigned long code_end)
{
	const unsigned char *at = (const unsigned char *)word;
	if (word < code_start + 7 || word > code_end)
		return 0;
	if (at[-5] == 0xe8)
		return 1; /* call rel32 */
	if (at[-2] == 0xff && ((at[-1] & 0xf8) == 0xd0 || ((at[-1] & 0xf8) == 0x10 && (at[-1] & 7) != 4 &&
		(at[-1] & 7) != 5)))
		return 1; /* call reg, call [reg] */
	if (at[-3] == 0xff && (((at[-2] & 0xf8) == 0x50 && (at[-2] & 7) != 4) || at[-2] == 0x14))
		return 1; /* call [reg+disp8], call [index] */
	if (at[-4] == 0xff && at[-3] == 0x54)
		return 1; /* call [index+disp8] */
	if (at[-6] == 0xff && (at[-5] == 0x15 || ((at[-5] & 0xf8) == 0x90 && (at[-5] & 7) != 4)))
		return 1; /* call [disp32], call [reg+disp32] */
	if (at[-7] == 0xff && at[-6] == 0x94)
		return 1; /* call [index+disp32] */
	return 0;
}

/* "; stack: " and the callers found on a stack from its pointer to its top
   (the words between are read only when the pointer is inside the bounds
   given), most recent first; nothing when none is found */
static char *port_callers(char *at, const unsigned long *stack, unsigned long stack_low, unsigned long stack_high)
{
	unsigned long code_start, code_end;
	int found = 0;
	port_code_span(&code_start, &code_end);
	if ((unsigned long)stack < stack_low || (unsigned long)stack >= stack_high)
		return at;
	for (; found < PORT_REPORT_CALLERS && (unsigned long)(stack + 1) <= stack_high; stack++)
	{
		if (!port_follows_call(*stack, code_start, code_end))
			continue;
		at = port_text(at, found ? " " : "; stack: ");
		at = port_hex(at, *stack);
		found++;
	}
	return at;
}

/* ---- the threads' places (written further down, with the timed run):
   what the crash filter needs of them ---- */

/* the thread that crashed, for its line in the list: its id, its
   instruction and stack pointers as the exception left them, and its
   stack's committed part */
struct port_crashed_thread
{
	unsigned long id, eip, esp, stack_low, stack_top;
};

/* every thread's place: at the time limit (crashed null, request 0), at
   a crash, or at a request (its number, from 1) */
static void port_threads_places(const struct port_crashed_thread *crashed, unsigned long request);

/* one list at a time: 1 while one is being written. A list waits for the
   one before it, at most wait_ms milliseconds (a list takes a few
   milliseconds a thread); 1 when the list is the caller's to write */
static volatile long port_places_busy;

static int port_places_take(int wait_ms)
{
	long none = 0;
	int waited = 0;
	while (!__atomic_compare_exchange_n(&port_places_busy, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		if (waited++ >= wait_ms)
			return 0;
		none = 0;
		SleepEx(1, 0);
	}
	return 1;
}

/* who writes the one list of a run: 0 nobody yet, 1 the time limit, 2 a
   crash's report */
static volatile long port_places_owner;

/* how long the threads' places may take before the process ends without
   them (a few milliseconds a thread is the usual) */
#define PORT_PLACES_SECONDS 10

static char *port_decimal(char *text, unsigned long value);

/* ---- 1. the crash filter ---- */

/* the crash report's line, for the exception given and the faulting
   thread's stack: its lowest committed address and its top. The scan
   stays inside them, so a crash near the top of a stack, or with the
   stack pointer itself bad, does not fault again in here. A function of
   its own, so the filter's own frame stays small: after a stack overflow
   a fresh thread writes the line (above) */
static __attribute__((noinline)) void port_crash_line(void *information, unsigned long stack_limit,
	unsigned long stack_upper)
{
	/* EXCEPTION_POINTERS: the record (its code at offset 0, its address
	   at 12, its word count at 16 and, for an access violation, what it
	   did at 20 (0 read, 1 wrote, 8 ran) and the address at 24) and the
	   context (x86: the stack pointer at 0xc4) */
	unsigned long *record = ((unsigned long **)information)[0];
	unsigned char *context = ((unsigned char **)information)[1];
	unsigned long *stack = *(unsigned long **)(context + 0xc4);
	unsigned long base = (unsigned long)__ImageBase;
	char text[600], *at = text;
	at = port_text(at, "port windows: crash: exception ");
	at = port_hex(at, record[0]);
	at = port_text(at, " at ");
	at = port_hex(at, record[3]);
	at = port_text(at, " (image base ");
	at = port_hex(at, base);
	at = port_text(at, ")");
	if (record[0] == 0xc0000005ul && record[4] >= 2)
	{
		/* 8: an address run as code that the system lets no one run */
		at = port_text(at, record[5] == 8 ? "; running " : record[5] ? "; writing " : "; reading ");
		at = port_hex(at, record[6]);
	}
	/* the callers (above), most recent first */
	at = port_callers(at, stack, stack_limit, stack_upper);
	*at = 0;
	port_say(text);
	port_say("\n");
	/* an address in code the port's host code wrote while the program ran
	   is in no image, so a line of its own says whose code it is */
	if (port_host_code_memory_name)
	{
		unsigned int offset = 0;
		const char *name = port_host_code_memory_name((const void *)record[3], &offset);
		if (name)
		{
			at = port_text(text, "port windows: the crash is in written code: ");
			at = port_hex(at, record[3]);
			at = port_text(at, " is byte ");
			at = port_hex(at, offset);
			at = port_text(at, " of the block \"");
			at = port_text(at, name);
			at = port_text(at, "\"\n");
			*at = 0;
			port_say(text);
		}
	}
}

/* a stack overflow (above): the exception's code, and how long the
   report's thread may take over the line before the places */
#define PORT_STACK_OVERFLOW 0xc00000fdul
#define PORT_OVERFLOW_SECONDS 5
/* the stack of the report's own thread: the line and the list of threads
   are written on it */
#define PORT_REPORT_STACK 0x40000ul

/* what the report's own thread is given: the exception and the faulting
   thread (its id and its stack), whether the line is the thread's to
   write (after a stack overflow) and whether the places are, and its own
   words that the line is written and that the places are */
struct port_crash_report
{
	void *information;
	unsigned long thread, stack_limit, stack_upper;
	int overflow, places;
	volatile long said, listed;
};

/* the threads' places at a crash: the thread that crashed first, from
   the exception's context (x86: the instruction pointer at 0xb8, the
   stack pointer at 0xc4) */
static void port_crash_places(const struct port_crash_report *report)
{
	const unsigned char *context = ((unsigned char **)report->information)[1];
	struct port_crashed_thread crashed;
	crashed.id = report->thread;
	crashed.eip = *(const unsigned long *)(context + 0xb8);
	crashed.esp = *(const unsigned long *)(context + 0xc4);
	crashed.stack_low = report->stack_limit;
	crashed.stack_top = report->stack_upper;
	/* a request's list being written is let finish (two seconds at most) */
	port_places_take(2000);
	port_threads_places(&crashed, 0);
}

/* what an exception means, for the report's last line */
static const struct { unsigned long code; const char *words; } port_crash_words[] = {
	{0xc0000006ul, "a file it reads could not be read (its disk, or its folder on a network, has gone)"},
	{PORT_STACK_OVERFLOW, "a thread's stack was full"},
	{0xc000001dul, "it met an instruction this processor does not have"},
	{0xc0000096ul, "it met an instruction no program may run"},
	{0xc0000094ul, "it divided a number by zero"},
	{0xc0000374ul, "its memory was damaged"},
	{0xe06d7363ul, "a library gave up with an error nobody took"},
	{0x80000003ul, "a library stopped it at a check of its own"},
};

/* the file an address lies in: the program's own, a library's (its name
   without its folder; a letter outside ASCII is a "?") or none. The
   system's query takes no lock: the crash may have come under any */
static char *port_text_whose(char *at, unsigned long address)
{
	/* a UNICODE_STRING with its text behind it */
	static struct { unsigned short length, most; unsigned short *text; unsigned short room[600]; } file;
	const unsigned char *pe = (const unsigned char *)__ImageBase + *(const unsigned long *)(__ImageBase + 0x3c);
	unsigned long i, first = 0, letters, size = *(const unsigned long *)(pe + 0x50);
	if (address - (unsigned long)__ImageBase < size)
		return port_text(at, "in the program itself");
	if (NtQueryVirtualMemory((void *)-1, (const void *)address, 2, &file, sizeof(file), 0) < 0 || !file.text)
		return port_text(at, "in no library");
	letters = file.length / 2u;
	for (i = 0; i < letters; i++)
		if (file.text[i] == '\\')
			first = i + 1;
	at = port_text(at, "in ");
	for (i = first; i < letters && i < first + 60; i++)
		*at++ = file.text[i] >= 0x20 && file.text[i] < 0x7f ? (char)file.text[i] : '?';
	return at;
}

/* what makes the one file a player sends to somebody who helps
   (port/runtime/pc_check.py puts it into the player's folder) */
#define PORT_REPORT_FILE "make-report.cmd"
/* whether that file is beside the program: looked for at the start, since
   the report of a crash asks the system for as little as it can */
static int port_report_there;

/* The report's last line: what the crash was, in words, once. The threads'
   places come after the crash's own line and are thousands of words, and
   whoever opens the log is told to look at its end; the start file shows
   this line to the player (play.cmd looks for its first words). It ends with
   the file to send, where the program's folder has what makes it */
static void port_crash_in_words(void *information)
{
	static volatile long said;
	static char text[500];
	const unsigned long *record = ((unsigned long **)information)[0];
	char *at = text;
	const char *words = "a fault";
	size_t i;
	if (__atomic_exchange_n(&said, 1, __ATOMIC_SEQ_CST) != 0)
		return;
	for (i = 0; i < sizeof(port_crash_words) / sizeof(port_crash_words[0]); i++)
		if (port_crash_words[i].code == record[0])
			words = port_crash_words[i].words;
	at = port_text(at, "port windows: the program crashed: ");
	if (record[0] == 0xc0000005ul && record[4] >= 2)
	{
		at = port_text(at, record[5] == 8 ? "it ran memory that holds no code, at " : record[5] ?
			"it wrote to memory it does not have, at " : "it read memory it does not have, at ");
		at = port_hex(at, record[6]);
	}
	else
		at = port_text(at, words);
	at = port_text(at, "; ");
	at = port_text_whose(at, record[3]);
	at = port_text(at, ", exception ");
	at = port_hex(at, record[0]);
	at = port_text(at, " at ");
	at = port_hex(at, record[3]);
	at = port_text(at, " (the line \"port windows: crash:\" further up has its callers)");
	if (port_report_there)
		at = port_text(at, ". For help send report.txt, which " PORT_REPORT_FILE " beside the program makes");
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* The process's end, once everything that must run has: the streams are
   the caller's to write, then the system's call that runs no DLL's code.
   The usual end (ExitProcess) stops every other thread where it stands and
   then calls each DLL once more; a graphics or sound driver's part that
   waits there for a lock a stopped thread held waits for ever, with no
   thread left that could notice. Nothing of the port's needs those last
   calls */
static __declspec(noreturn) void port_end_process(int status)
{
	TerminateProcess(GetCurrentProcess(), (unsigned int)status);
	for (;;)
		SleepEx(0xfffffffful, 0);
}

/* the report's own thread: after a stack overflow the line and the
   motors, which the faulting thread has no room for; then the threads'
   places, the motors once more (a thread of the game's may have set them
   going since) and the end, as the filter ends the program after a crash
   with no list */
static long __stdcall port_crash_report_thread(void *argument)
{
	struct port_crash_report *report = (struct port_crash_report *)argument;
	if (report->overflow)
	{
		port_log_ready();
		port_crash_line(report->information, report->stack_limit, report->stack_upper);
		__atomic_store_n(&report->said, 1, __ATOMIC_SEQ_CST);
		port_motors_off();
	}
	if (report->places)
	{
		port_crash_places(report);
		__atomic_store_n(&report->listed, 1, __ATOMIC_SEQ_CST);
		port_motors_off();
	}
	port_crash_in_words(report->information);
	/* should a stream's lock be held, the thread that crashed ends the
	   process after its wait */
	_flushall();
	port_end_process(3);
}

/* the thread whose crash is being reported; 0 while none is */
static volatile unsigned long port_crash_thread;

static unsigned long port_thread_id(void);

static long __stdcall port_crashed(void *information)
{
	/* the faulting thread's stack (the filter runs on that thread): its
	   top and its lowest committed address, from the thread information
	   block (NT_TIB: StackBase at 4, StackLimit at 8) */
	unsigned long stack_upper, stack_limit, me = port_thread_id(), first = 0;
	int overflow = **(unsigned long **)information == PORT_STACK_OVERFLOW;
	struct port_crash_report report;
	void *thread = 0;
	/* from now, in units of 100 ns */
	long long wait;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(stack_upper));
	__asm__ volatile("movl %%fs:8, %0" : "=r"(stack_limit));
	if (!__atomic_compare_exchange_n(&port_crash_thread, &first, me, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		if (first == me)
		{
			/* a fault in the report itself, on the thread that crashed
			   first: no more of it */
			port_say("port windows: crash: a second fault on the thread that crashed, while its report was "
				"written; the process ends at once\n");
			port_motors_off();
			port_end_process(3);
		}
		/* another thread crashed while the first one's report is being
		   written: its line (a stack overflow's has no room here), and
		   the first report ends the program */
		if (!overflow)
		{
			port_log_ready();
			port_crash_line(information, stack_limit, stack_upper);
		}
		for (;;)
			SleepEx(0xfffffffful, 0);
	}
	if (!overflow)
	{
		port_log_ready();
		port_crash_line(information, stack_limit, stack_upper);
		port_motors_off();
	}
	/* the run's one list of threads: this report's, unless the time
	   limit's has begun */
	first = 0;
	report.places = __atomic_compare_exchange_n(&port_places_owner, (long *)&first, 2, 0, __ATOMIC_SEQ_CST,
		__ATOMIC_SEQ_CST);
	if (!overflow && !report.places)
	{
		port_crash_in_words(information);
		port_end_process(3);
	}
	report.information = information;
	report.thread = me;
	report.stack_limit = stack_limit;
	report.stack_upper = stack_upper;
	report.overflow = overflow;
	report.said = 0;
	report.listed = 0;
	wait = -10000000ll * ((overflow ? PORT_OVERFLOW_SECONDS : 0) + (report.places ? PORT_PLACES_SECONDS : 0));
	/* (void *)-1: this process */
	if (RtlCreateUserThread((void *)-1, 0, 0, 0, PORT_REPORT_STACK, 0, port_crash_report_thread, &report,
		&thread, 0) >= 0 && thread)
	{
		char text[160], *at = text;
		NtWaitForSingleObject(thread, 0, &wait);
		if (overflow)
			port_say("port windows: crash: the stack overflow's own thread did not end the program in time; the "
				"thread that overflowed ends it\n");
		else if (__atomic_load_n(&report.listed, __ATOMIC_SEQ_CST))
			/* the list is whole; the end after it (the streams' last
			   words) did not come */
			port_say("port windows: crash: the report's own thread did not end the program in time; the thread "
				"that crashed ends it\n");
		else
		{
			at = port_text(at, "port windows: the threads' places were not done in ");
			at = port_decimal(at, PORT_PLACES_SECONDS);
			at = port_text(at, " s; the process ends at once\n");
			*at = 0;
			port_say(text);
		}
	}
	else if (overflow)
		port_say("port windows: crash: no thread could be started for the stack overflow's report; the "
			"thread that overflowed writes it\n");
	else
		port_say("port windows: the threads' places: no thread could be started to write them\n");
	if (overflow && !__atomic_load_n(&report.said, __ATOMIC_SEQ_CST))
		port_crash_line(information, stack_limit, stack_upper);
	port_motors_off();
	port_crash_in_words(information);
	port_end_process(3);
}

/* ---- room for a stack overflow's report (above) ---- */

/* the room kept at a stack's bottom, and the smallest stack that keeps
   it: about five times what Wine's exception frames and the filter's
   thread start took (3,348 bytes) */
#define PORT_STACK_ROOM 0x4000ul
#define PORT_STACK_ROOM_LEAST 0x40000ul

/* a place in memory, as ntdll.dll's query (information 0) gives it */
struct port_memory_place
{
	char *base;
	char *reservation;
	unsigned long first_protection;
	unsigned long size;
	unsigned long state;
	unsigned long protection;
	unsigned long kind;
};

/* committed memory; no access; a guard page */
#define PORT_MEMORY_COMMITTED 0x1000ul
#define PORT_PAGE_NO_ACCESS 0x01ul
#define PORT_PAGE_GUARD 0x100ul

/* the calling thread's room: the stack guarantee, and the guard page
   where the room's place is committed already */
void __cdecl port_windows_stack_room(void)
{
	struct port_memory_place place;
	unsigned long room = PORT_STACK_ROOM, top, old;
	char *bottom;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(top));
	/* the stack's bottom: the start of the reservation this frame is in */
	if (NtQueryVirtualMemory((void *)-1, &place, 0, &place, sizeof(place), 0) < 0)
		return;
	bottom = place.reservation;
	if (top - (unsigned long)bottom < PORT_STACK_ROOM_LEAST || !SetThreadStackGuarantee(&room))
		return;
	if (NtQueryVirtualMemory((void *)-1, bottom + PORT_STACK_ROOM, 0, &place, sizeof(place), 0) < 0 ||
		place.state != PORT_MEMORY_COMMITTED || (place.protection & (PORT_PAGE_NO_ACCESS | PORT_PAGE_GUARD)))
		return;
	VirtualProtectEx(GetCurrentProcess(), bottom + PORT_STACK_ROOM, 0x1000, place.protection | PORT_PAGE_GUARD, &old);
}

/* ---- exit and on_exit ---- */

static volatile int port_exit_status;

/* the calling thread's id, from its thread information block (the
   system's call for it is a name the game uses) */
static unsigned long port_thread_id(void)
{
	unsigned long id;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
	return id;
}

/* the thread that is ending the program; 0 while none is */
static volatile unsigned long port_exit_thread;

/* The exit-time functions' time limit, on every way out (a timed run's
   own, port_time_fallback, is shorter and ends it first). They stop the
   sound, the graphics card's driver and the threads that serve them, and
   any of those may wait for ever. The window is closed by then, so the
   player sees nothing, but the program, left running, keeps its folders:
   the next start would say that another copy of the game runs. */
#define PORT_EXIT_SECONDS 15

static volatile int port_exit_limit_begun, port_exit_limit_running;

static void __cdecl port_exit_limit(void *unused)
{
	char text[160], *at = text;
	(void)unused;
	__atomic_store_n(&port_exit_limit_running, 1, __ATOMIC_SEQ_CST);
	SleepEx(PORT_EXIT_SECONDS * 1000u, 0);
	port_log_ready();
	at = port_text(at, "port windows: the exit-time functions did not finish in ");
	at = port_decimal(at, PORT_EXIT_SECONDS);
	at = port_text(at, " s; the process ends at once\n");
	*at = 0;
	port_say(text);
	port_motors_off();
	port_end_process(port_exit_status);
}

void __cdecl exit(int status)
{
	unsigned long me = port_thread_id(), first = 0;
	/* one thread ends the program. Another that calls exit meanwhile (the
	   main thread returning from main while a console event's thread runs
	   the exit-time functions, or the other way round) waits here for the
	   process to end: the C library would hand it an empty list at once,
	   and it would end the process under the first one's exit-time
	   functions. An exit-time function that calls exit itself goes on */
	if (!__atomic_compare_exchange_n(&port_exit_thread, &first, me, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) && first != me)
		for (;;)
			SleepEx(0xfffffffful, 0);
	port_exit_status = status;
	/* the limit's thread first, and nothing more before it runs (two
	   seconds at most): see port_watchdog. One thread serves the whole end:
	   an exit within an exit once began a second one and, as the first had
	   set the word it waits for, did not wait for it, so the process could
	   end while that thread was still starting (under Wine signal 11 in
	   place of the status, in 2 of 300 runs of the start-up test's
	   "exit-in-exit" mode) */
	if (!__atomic_exchange_n(&port_exit_limit_begun, 1, __ATOMIC_SEQ_CST) &&
		_beginthread(port_exit_limit, 0, 0) != (unsigned long)-1)
	{
		int waited;
		for (waited = 0; waited < 2000 && !__atomic_load_n(&port_exit_limit_running, __ATOMIC_SEQ_CST); waited++)
			SleepEx(1, 0);
	}
	/* the graphics backend before any exit-time function, as on Linux
	   (port/link/time_limit.c): it registers none of its own, since a
	   driver, a layer or an overlay may register one later than it could,
	   which would run first (port/graphics/graphics_vulkan.c) */
	if (port_vulkan_end)
		port_vulkan_end();
	_cexit();
	_flushall();
	port_end_process(status);
}

/* the C library's own quick end, which port/link/start.cpp's last
   exit-time function calls: this definition comes before the DLL's */
void __cdecl _exit(int status)
{
	_flushall();
	port_end_process(status);
}

typedef void (__cdecl *port_on_exit_function)(int status, void *data);

#define PORT_ON_EXIT_PLACES 4

static struct
{
	port_on_exit_function function;
	void *data;
} port_on_exit_places[PORT_ON_EXIT_PLACES];
static int port_on_exit_used;

static void port_on_exit_call(int place)
{
	port_on_exit_places[place].function(port_exit_status, port_on_exit_places[place].data);
}

static void __cdecl port_on_exit_0(void) { port_on_exit_call(0); }
static void __cdecl port_on_exit_1(void) { port_on_exit_call(1); }
static void __cdecl port_on_exit_2(void) { port_on_exit_call(2); }
static void __cdecl port_on_exit_3(void) { port_on_exit_call(3); }

static void (__cdecl *const port_on_exit_runners[PORT_ON_EXIT_PLACES])(void) = {
	port_on_exit_0, port_on_exit_1, port_on_exit_2, port_on_exit_3
};

/* 0, or -1 when the function is null or every place is taken */
int __cdecl on_exit(port_on_exit_function function, void *data)
{
	int place;
	if (!function)
		return -1;
	place = __atomic_fetch_add(&port_on_exit_used, 1, __ATOMIC_SEQ_CST);
	if (place >= PORT_ON_EXIT_PLACES)
		return -1;
	port_on_exit_places[place].function = function;
	port_on_exit_places[place].data = data;
	return atexit(port_on_exit_runners[place]) == 0 ? 0 : -1;
}

/* ---- 4. Ctrl+C and the console's other events ---- */

/* the status the system's default handler ends a program with */
#define PORT_STATUS_CONSOLE_EVENT 0xc000013aul

static volatile int port_console_events;

/* the thread that ends the program after Ctrl+C or Ctrl+Break. It first
   waits, a second at most, until the event's thread is gone (the handler
   has returned by then). Under Wine a process that exits while one of its
   threads is in its last steps can end with status 0 in place of its own:
   without the wait 30 of 900 such runs did, with sixteen running at once,
   and none of 900 with it */
static void __cdecl port_console_end(void *event_thread)
{
	if (event_thread)
	{
		long long second = -10000000; /* from now, in units of 100 ns */
		NtWaitForSingleObject(event_thread, 0, &second);
		NtClose(event_thread);
	}
	exit((int)PORT_STATUS_CONSOLE_EVENT);
}

/* The program's own interrupt (host_faults.h): as Ctrl+C, with no event
   thread to wait for */
void __cdecl port_host_interrupt(void)
{
	if (__atomic_fetch_add(&port_console_events, 1, __ATOMIC_SEQ_CST) != 0)
		/* the program is already ending through an event or an interrupt */
		return;
	port_log_ready();
	port_say("port windows: an interrupt from the program (port_host_interrupt); the program ends through exit, "
		"as at Ctrl+C\n");
	if (_beginthread(port_console_end, 0, 0) == (unsigned long)-1)
		exit((int)PORT_STATUS_CONSOLE_EVENT);
}

/* The system calls this on a thread it makes for the event, with the list
   of handlers locked: until it returns, the next event's thread waits.
   Events: 0 Ctrl+C, 1 Ctrl+Break, 2 the console window closed, 5 the user
   logs off, 6 the system shuts down. */
static int __stdcall port_console_event(unsigned long event)
{
	char text[80], *at = text;
	if (__atomic_fetch_add(&port_console_events, 1, __ATOMIC_SEQ_CST) != 0)
	{
		/* a second event while the first is still ending the program: the
		   system's own handler, which ends the process there and then,
		   with no exit-time function, so the motors are stopped here */
		port_motors_off();
		return 0;
	}
	at = port_text(at, "port windows: ");
	at = port_text(at, event == 0 ? "Ctrl+C" : event == 1 ? "Ctrl+Break" : event == 2 ? "the console closed" :
		"the session ends");
	at = port_text(at, "; the program ends through exit\n");
	*at = 0;
	port_log_ready();
	port_say(text);
	if (event <= 1)
	{
		/* Ctrl+C, Ctrl+Break: a thread of the program's own ends it, and
		   this one returns "handled", so a second press reaches the lines
		   above. The new thread gets a handle to this one (0x100000: the
		   right to wait for it) */
		void *self = OpenThread(0x00100000ul, 0, port_thread_id());
		if (_beginthread(port_console_end, 0, self) != (unsigned long)-1)
			return 1;
		if (self)
			NtClose(self);
	}
	/* the other events: the system ends the process when the handler
	   returns (and after a few seconds whatever it does), so the
	   exit-time functions run here, on the event's own thread, once the
	   motors are stopped: those functions may not be done in time */
	port_motors_off();
	exit((int)PORT_STATUS_CONSOLE_EVENT);
}

/* ---- a timed run ---- */

/* the status a timed run ends with, and how long its exit-time functions
   may take before the process ends at once */
#define PORT_TIME_STATUS 5
#define PORT_TIME_FALLBACK_SECONDS 5
/* the main thread (a handle that may suspend it and read its registers,
   or null) and its stack's top, kept by the entry point for the time
   limit's report */
static void *port_main_thread;
static unsigned long port_main_stack_high, port_main_thread_id;
/* the stack words each thread's line gives (HALO2_PORT_WINDOWS_STACK_WORDS),
   and the most it may ask for; the threads listed at most */
#define PORT_PLACE_WORDS 256
#define PORT_PLACE_WORDS_MOST 4096
#define PORT_PLACE_THREADS 512
static unsigned long port_place_words = PORT_PLACE_WORDS;
/* set by the time limit's thread once it runs, and by its fallback's */
static volatile int port_watchdog_running, port_fallback_running;
/* the fallback's thread (left out of the places, as the time limit's own
   is), and whether the places are done */
static volatile unsigned long port_fallback_thread_id;
static volatile int port_places_done;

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

/* where the main thread is: held still for the moment its registers and
   its callers are read (memory reads only: it may hold any lock), then
   let go before the line is written */
static void port_main_thread_place(void)
{
	/* CONTEXT for x86: ContextFlags at 0, Ebp at 0xb4, Eip at 0xb8, Esp
	   at 0xc4; 0x2cc bytes in all. CONTEXT_i386 | CONTEXT_CONTROL */
	static unsigned char context[0x2cc] __attribute__((aligned(16)));
	char text[600], *at = text;
	if (!port_main_thread)
		return;
	if (SuspendThread(port_main_thread) == 0xfffffffful)
		return;
	*(unsigned long *)context = 0x00010001ul;
	at = port_text(at, "port windows: the main thread at ");
	if (GetThreadContext(port_main_thread, context))
	{
		unsigned long eip = *(unsigned long *)(context + 0xb8);
		unsigned long *stack = *(unsigned long **)(context + 0xc4);
		at = port_hex(at, eip);
		at = port_text(at, " (image base ");
		at = port_hex(at, (unsigned long)__ImageBase);
		at = port_text(at, ")");
		/* the stack's committed part is from the thread's stack pointer up
		   to its top */
		at = port_callers(at, stack, (unsigned long)stack, port_main_stack_high);
	}
	else
		at = port_text(at, "an unknown place (its registers could not be read)");
	ResumeThread(port_main_thread);
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* one thread's place: a line in the crash
   report's form, "port windows: thread ID at EIP (image base ...); stack
   pointer ESP, top TOP; stack words: W ...", the words from the stack
   pointer up, as many as asked or to the stack's top. The thread is held
   still while its registers and words are read (memory reads only: it may
   hold any lock, the heap's or the standard error's among them) and let
   go before the line is made and written. Its stack's bounds come from its
   thread information block (StackBase at 4, StackLimit at 8: the stack's
   committed part), read before it is held; no word is read unless the
   stack pointer is inside them. A thread that has ended since the list
   was made, or whose registers cannot be read, gets a line that says so.
   The thread that crashed (crashed not null: the list at a crash) is not
   held: it waits in the crash filter, and its line gives the registers
   and the stack's bounds the exception left, with the words from that
   stack pointer up */
static void port_thread_place(unsigned long id, const struct port_crashed_thread *crashed)
{
	/* CONTEXT for x86, as port_main_thread_place reads it */
	static unsigned char context[0x2cc] __attribute__((aligned(16)));
	static unsigned long words[PORT_PLACE_WORDS_MOST];
	static char text[PORT_PLACE_WORDS_MOST * 11 + 400];
	/* THREAD_BASIC_INFORMATION: its exit status, then its information
	   block's address; 28 bytes in all */
	unsigned long basic[7], stack_top = 0, stack_low = 0, eip = 0, esp = 0, got = 0, i, a;
	char *at = text;
	int read = 0;
	void *thread;
	at = port_text(at, "port windows: thread ");
	at = port_hex(at, id);
	if (id == port_main_thread_id)
		at = port_text(at, " (the main thread)");
	if (crashed)
	{
		read = 1;
		eip = crashed->eip;
		esp = crashed->esp;
		stack_top = crashed->stack_top;
		stack_low = crashed->stack_low;
		if (esp >= stack_low && esp < stack_top && !(esp & 3))
			for (a = esp; got < port_place_words && a + 4 <= stack_top; a += 4)
				words[got++] = *(const unsigned long *)a;
	}
	else
	{
		thread = OpenThread(0x0000004aul, 0, id);
		if (!thread)
		{
			at = port_text(at, " could not be opened (it may have ended)\n");
			*at = 0;
			port_say(text);
			return;
		}
		if (NtQueryInformationThread(thread, 0, basic, sizeof(basic), 0) == 0 && basic[1])
		{
			stack_top = ((const unsigned long *)basic[1])[1];
			stack_low = ((const unsigned long *)basic[1])[2];
		}
		if (SuspendThread(thread) != 0xfffffffful)
		{
			*(unsigned long *)context = 0x00010001ul;
			if (GetThreadContext(thread, context))
			{
				read = 1;
				eip = *(unsigned long *)(context + 0xb8);
				esp = *(unsigned long *)(context + 0xc4);
				if (esp >= stack_low && esp < stack_top && !(esp & 3))
					for (a = esp; got < port_place_words && a + 4 <= stack_top; a += 4)
						words[got++] = *(const unsigned long *)a;
			}
			ResumeThread(thread);
			if (!read)
				at = port_text(at, " at an unknown place (its registers could not be read)");
		}
		else
			at = port_text(at, " at an unknown place (it could not be held still)");
		NtClose(thread);
	}
	if (read)
	{
		at = port_text(at, " at ");
		at = port_hex(at, eip);
		at = port_text(at, " (image base ");
		at = port_hex(at, (unsigned long)__ImageBase);
		at = port_text(at, "); stack pointer ");
		at = port_hex(at, esp);
		at = port_text(at, ", top ");
		at = stack_top ? port_hex(at, stack_top) : port_text(at, "unknown");
		if (port_place_words)
		{
			at = port_text(at, "; stack words:");
			if (!got)
				at = port_text(at, " none (the stack pointer is outside the thread's stack)");
			for (i = 0; i < got; i++)
			{
				*at++ = ' ';
				at = port_hex(at, words[i]);
			}
		}
	}
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* every thread of the process, from a snapshot of the system's thread
   list, which is made before any thread is held (making it takes the
   heap's lock); a line before them gives their number, one after them
   how many lines were written.
   At the time limit (crashed null): every thread but the time limit's
   two (this one, whose place is known: here, and the fallback's, waiting
   in its sleep).
   At a crash: the thread that crashed first, as the exception left it,
   then every other thread but this one, the report's own.
   At a request: every thread but this one, the requests' own */
static void port_threads_places(const struct port_crashed_thread *crashed, unsigned long request)
{
	static unsigned long ids[PORT_PLACE_THREADS];
	/* THREADENTRY32: its size, a count, the thread's id, its process's
	   id, two priorities and flags */
	unsigned long entry[7], process, me = port_thread_id(), count = 0, i;
	unsigned long fallback = __atomic_load_n(&port_fallback_thread_id, __ATOMIC_SEQ_CST);
	char text[360], *at = text;
	void *snapshot;
	__asm__ volatile("movl %%fs:0x20, %0" : "=r"(process));
	snapshot = CreateToolhelp32Snapshot(0x4ul, 0);
	if (snapshot == (void *)-1)
	{
		port_say("port windows: the threads' places: the system's list of threads could not be read\n");
		return;
	}
	entry[0] = sizeof(entry);
	if (Thread32First(snapshot, entry))
		do
		{
			if (entry[3] == process && entry[2] != me && (crashed ? entry[2] != crashed->id : entry[2] != fallback) &&
				count < PORT_PLACE_THREADS)
				ids[count++] = entry[2];
			entry[0] = sizeof(entry);
		} while (Thread32Next(snapshot, entry));
	NtClose(snapshot);
	if (request)
	{
		at = port_text(at, "port windows: the threads at request ");
		at = port_decimal(at, request);
		at = port_text(at, ": ");
	}
	else
		at = port_text(at, crashed ? "port windows: the threads at the crash: " :
			"port windows: the threads at the time limit: ");
	at = port_decimal(at, count + (crashed ? 1 : 0));
	at = port_text(at, crashed ? " (the thread that crashed first, as the exception left it; the report's own thread "
		"left out), each other held still in turn; up to " : request ? " (the requests' own thread left out), each "
		"held still in turn; up to " : " (the time limit's own two left out), each held still in turn; up to ");
	at = port_decimal(at, port_place_words);
	at = port_text(at, " stack words each, from the stack pointer up\n");
	*at = 0;
	port_say(text);
	if (crashed)
		port_thread_place(crashed->id, crashed);
	for (i = 0; i < count; i++)
		port_thread_place(ids[i], 0);
	at = text;
	at = port_text(at, "port windows: the threads' places end (lines written: ");
	at = port_decimal(at, count + (crashed ? 1 : 0));
	at = port_text(at, ")\n");
	*at = 0;
	port_say(text);
}

/* ---- the threads as they start (above) ---- */

/* the threads kept (each later one still gets its line) */
#define PORT_SEEN_THREADS 1024
struct port_seen_thread
{
	unsigned long id, low, top, main;
	/* 1 once its numbers are in; 1 once its line is written (by the
	   thread itself, or by the start-up for a thread seen before the
	   setting was read) */
	volatile long ready, written;
};
static struct port_seen_thread port_seen[PORT_SEEN_THREADS];
static volatile long port_seen_count;
/* the setting: -1 until the start-up has read it, then 0 or 1 */
static volatile long port_seen_lines = -1;

/* a thread's line, once */
static void port_seen_say(struct port_seen_thread *seen)
{
	char text[120], *at = text;
	if (__atomic_exchange_n(&seen->written, 1, __ATOMIC_SEQ_CST) != 0)
		return;
	at = port_text(at, "port windows: new thread ");
	at = port_hex(at, seen->id);
	if (seen->main)
		at = port_text(at, " (the main thread)");
	at = port_text(at, "; stack ");
	at = port_hex(at, seen->low);
	at = port_text(at, " to ");
	at = port_hex(at, seen->top);
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* the thread-local callback: reason 1 the image's load (on the main
   thread), 2 a thread's start, 3 a thread's end. A thread's information
   block holds its id at 0x24, its stack's top at 4 and the lowest address
   reserved for its stack at 0xe0c */
static void __stdcall port_thread_seen(void *image, unsigned long reason, void *reserved)
{
	struct port_seen_thread own, *seen = &own;
	long place;
	(void)image;
	(void)reserved;
	if (reason < 1 || reason > 3)
		return;
	if (reason == 3)
	{
		unsigned long id;
		char text[60], *at = text;
		if (__atomic_load_n(&port_seen_lines, __ATOMIC_SEQ_CST) != 1)
			return;
		__asm__ volatile("movl %%fs:0x24, %0" : "=r"(id));
		at = port_text(at, "port windows: ended thread ");
		at = port_hex(at, id);
		at = port_text(at, "\n");
		*at = 0;
		port_say(text);
		return;
	}
	place = __atomic_fetch_add(&port_seen_count, 1, __ATOMIC_SEQ_CST);
	if (place < PORT_SEEN_THREADS)
		seen = &port_seen[place];
	seen->written = 0;
	__asm__ volatile("movl %%fs:0x24, %0" : "=r"(seen->id));
	__asm__ volatile("movl %%fs:4, %0" : "=r"(seen->top));
	__asm__ volatile("movl %%fs:0xe0c, %0" : "=r"(seen->low));
	seen->main = reason == 1;
	__atomic_store_n(&seen->ready, 1, __ATOMIC_SEQ_CST);
	/* the setting read: the line now. Otherwise the start-up writes it
	   when it reads the setting (one of the two sees the other's mark) */
	if (__atomic_load_n(&port_seen_lines, __ATOMIC_SEQ_CST) == 1)
		port_seen_say(seen);
}

#pragma section(".CRT$XLB", read)
__declspec(allocate(".CRT$XLB")) __attribute__((used))
const port_tls_callback port_thread_seen_callback = port_thread_seen;

/* the setting, read once by the entry point (the C library's environment
   is there by then): on, the lines of every thread seen so far */
static void port_seen_threads_start(void)
{
	const char *setting = port_setting("HALO2_PORT_WINDOWS_NEW_THREADS");
	long count, i;
	int on = setting && setting[0] == '1' && !setting[1];
	__atomic_store_n(&port_seen_lines, on, __ATOMIC_SEQ_CST);
	if (!on)
		return;
	count = __atomic_load_n(&port_seen_count, __ATOMIC_SEQ_CST);
	for (i = 0; i < count && i < PORT_SEEN_THREADS; i++)
		if (__atomic_load_n(&port_seen[i].ready, __ATOMIC_SEQ_CST))
			port_seen_say(&port_seen[i]);
}

/* the fallback, started before the places are read: should the places
   not be done in PORT_PLACES_SECONDS (a thread held still that never
   gives its registers), or the exit-time functions after them not in
   PORT_TIME_FALLBACK_SECONDS, the process ends at once with the time
   limit's status, saying which */
static void __cdecl port_time_fallback(void *unused)
{
	char text[160], *at = text;
	int waited;
	(void)unused;
	__atomic_store_n(&port_fallback_thread_id, port_thread_id(), __ATOMIC_SEQ_CST);
	__atomic_store_n(&port_fallback_running, 1, __ATOMIC_SEQ_CST);
	for (waited = 0; waited < PORT_PLACES_SECONDS * 100 && !__atomic_load_n(&port_places_done, __ATOMIC_SEQ_CST);
		waited++)
		SleepEx(10, 0);
	if (!__atomic_load_n(&port_places_done, __ATOMIC_SEQ_CST))
	{
		at = port_text(at, "port windows: the threads' places were not done in ");
		at = port_decimal(at, PORT_PLACES_SECONDS);
		at = port_text(at, " s; the process ends at once\n");
		*at = 0;
		port_say(text);
		port_motors_off();
		port_end_process(PORT_TIME_STATUS);
	}
	SleepEx(PORT_TIME_FALLBACK_SECONDS * 1000u, 0);
	at = port_text(at, "port windows: the exit-time functions did not finish in ");
	at = port_decimal(at, PORT_TIME_FALLBACK_SECONDS);
	at = port_text(at, " s; the process ends at once\n");
	*at = 0;
	port_say(text);
	port_motors_off();
	port_end_process(PORT_TIME_STATUS);
}

static void __cdecl port_watchdog(void *seconds)
{
	char text[160], *at = text;
	long none = 0;
	int waited;
	__atomic_store_n(&port_watchdog_running, 1, __ATOMIC_SEQ_CST);
	SleepEx((unsigned long)(size_t)seconds * 1000u, 0);
	/* a crash's report is being written: it ends the program, with its
	   own list of the threads and its own time limits. Otherwise the
	   run's one list of threads is the time limit's from here (a crash
	   from now on writes its line alone) */
	if (__atomic_load_n(&port_crash_thread, __ATOMIC_SEQ_CST) ||
		!__atomic_compare_exchange_n(&port_places_owner, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
		for (;;)
			SleepEx(0xfffffffful, 0);
	at = port_text(at, "port windows: still running after ");
	at = port_decimal(at, (unsigned long)(size_t)seconds);
	at = port_text(at, " s; the program ends itself through exit\n");
	*at = 0;
	port_log_ready();
	port_say(text);
	/* the fallback's thread first, then the places, then the motors at
	   once (no lock: a thread of the game's may hold one) and exit. Should
	   the thread not start, the places are read with no guard, and the
	   process ends at once after them */
	if (_beginthread(port_time_fallback, 0, 0) == (unsigned long)-1)
	{
		port_places_take(2000);
		port_main_thread_place();
		port_threads_places(0, 0);
		port_motors_off();
		_flushall();
		port_end_process(PORT_TIME_STATUS);
	}
	/* nothing more before the fallback's thread runs (two seconds at
	   most): under Wine a process that ends while one of its threads is
	   still starting can end with signal 11 in place of its status, as the
	   entry point's wait for this thread found before main. The start-up
	   test's "timed" mode, on a busy host: 4 of 120 runs without the wait
	   before exit, 0 of 160 with it */
	for (waited = 0; waited < 2000 && !__atomic_load_n(&port_fallback_running, __ATOMIC_SEQ_CST); waited++)
		SleepEx(1, 0);
	/* a request's list being written is let finish (two seconds at most) */
	port_places_take(2000);
	port_main_thread_place();
	port_threads_places(0, 0);
	__atomic_store_n(&port_places_done, 1, __ATOMIC_SEQ_CST);
	port_motors_off();
	exit(PORT_TIME_STATUS);
}

/* ---- the threads on request (above) ---- */

/* how often the request file is looked for */
#define PORT_REQUEST_MS 50

/* set by the requests' thread once it runs */
static volatile int port_requests_running;

static void __cdecl port_requests(void *path)
{
	unsigned long request = 0;
	__atomic_store_n(&port_requests_running, 1, __ATOMIC_SEQ_CST);
	for (;;)
	{
		SleepEx(PORT_REQUEST_MS, 0);
		/* the time limit's list or a crash's report has begun: the run's
		   end is theirs */
		if (__atomic_load_n(&port_places_owner, __ATOMIC_SEQ_CST) || __atomic_load_n(&port_crash_thread, __ATOMIC_SEQ_CST))
			break;
		if (_access((const char *)path, 0) != 0 || !port_places_take(0))
			continue;
		if (!__atomic_load_n(&port_places_owner, __ATOMIC_SEQ_CST) && !__atomic_load_n(&port_crash_thread, __ATOMIC_SEQ_CST))
			port_threads_places(0, ++request);
		__atomic_store_n(&port_places_busy, 0, __ATOMIC_SEQ_CST);
		if (_unlink((const char *)path) != 0 && _access((const char *)path, 0) == 0)
		{
			port_say("port windows: the threads on request: the request's file could not be removed; no more "
				"requests are answered\n");
			break;
		}
	}
	for (;;)
		SleepEx(0xfffffffful, 0);
}

/* ---- the system's rules for the program (step 2, above) ---- */

static void port_system_rules(void)
{
	/* the timer's period is kept while the window is hidden: the rule 4
	   (ignore the timer's requests) set by the program, and off */
	unsigned long throttling[3] = {1, 4, 0};
	void *library;
	port_process_information_call set;
	timeBeginPeriod(1);
	library = LoadLibraryA("kernel32.dll");
	set = library ? (port_process_information_call)GetProcAddress(library, "SetProcessInformation") : 0;
	if (set)
		set(GetCurrentProcess(), 4, throttling, sizeof(throttling));
	/* no window for a drive that is not ready (SEM_FAILCRITICALERRORS) */
	SetErrorMode(GetErrorMode() | 1);
}

/* ---- the entry point ---- */

/* ---- the game's program started by itself (above) ---- */

/* the file name's two beginnings, and the file that starts it */
static const char *const port_game_names[] = {"halo2-port", "image-"};
#define PORT_START_FILE "play.cmd"

/* whether a file is beside the program; PROGRAM is the program's own path */
static int port_is_beside(const char *program, const char *file)
{
	char path[1024];
	const char *at, *name = program;
	size_t i, folder, length = 0;
	for (at = program; *at; at++)
		if (*at == '\\' || *at == '/' || *at == ':')
			name = at + 1;
	while (file[length])
		length++;
	folder = (size_t)(name - program);
	if (folder + length >= sizeof(path))
		return 0;
	for (i = 0; i < folder; i++)
		path[i] = program[i];
	*port_text(path + folder, file) = 0;
	return _access(path, 0) == 0;
}

static void port_started_by_itself(const char *program)
{
	static const char *const settings[] = {"HALO2_PORT_DRIVE_D", "HALO2_PORT_ROOT", "HALO2_PORT_WINDOW"};
	const char *name = program, *at;
	unsigned long list[2];
	char key;
	size_t i, n;
	int beside, alone, ours = 0;

	for (at = program; *at; at++)
		if (*at == '\\' || *at == '/' || *at == ':')
			name = at + 1;
	for (n = 0; n < sizeof(port_game_names) / sizeof(port_game_names[0]); n++)
	{
		const char *ends = port_game_names[n];
		/* a capital letter counts as its small one */
		for (i = 0; *ends && (name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]) == *ends; i++)
			ends++;
		ours |= !*ends;
	}
	if (!ours)
		return;
	for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
	{
		if (port_setting(settings[i]))
			return;
	}
	beside = port_is_beside(program, PORT_START_FILE);
	alone = GetConsoleProcessList(list, 2) == 1;
	if (!beside && !alone)
		return;
	port_say(beside ?
		"This is the game's program, and " PORT_START_FILE " starts it: drag the folder that holds the\n"
		"game's own maps folder (your copy of the game's files) onto " PORT_START_FILE ", which is\n"
		"beside this file.\n" :
		"This is the game's program, and " PORT_START_FILE " starts it, which is not beside it here.\n"
		"If you opened this file inside a ZIP file, unpack the whole ZIP file into a folder\n"
		"first. Then drag the folder that holds the game's own maps folder (your copy of the\n"
		"game's files) onto " PORT_START_FILE ".\n");
	if (alone)
	{
		port_say("\nPress Enter to close this window.");
		_read(0, &key, 1);
	}
	ExitProcess(2);
}

void __cdecl port_windows_start(void)
{
	const port_initializer *p;
	const char *limit, *words, *request;
	long seconds = 0;
	int argc = 0, status;
	char **argv = 0, **environment = 0;

	/* the main thread's id, for its mark in the threads' places */
	port_main_thread_id = port_thread_id();
	SetUnhandledExceptionFilter(port_crashed);
	port_windows_stack_room();
	port_system_rules();
	if (port_windows_c_library_start(&argc, &argv, &environment) != 0)
	{
		port_say("port windows: the C library could not make the program's arguments\n");
		ExitProcess(255);
	}
	SetConsoleCtrlHandler(port_console_event, 1);
	if (argc > 0 && argv && argv[0])
	{
		port_started_by_itself(argv[0]);
		port_report_there = port_is_beside(argv[0], PORT_REPORT_FILE);
	}
	/* the player's settings file, before anything else asks for a setting:
	   whatever it says, a double click on the program is one */
	if (port_settings_load)
		port_settings_load();
	if (port_settings_say)
		port_settings_say();
	/* the places in memory the program cannot do without, before anything
	   of its own runs or takes memory; it may go on in a new process,
	   whose status this one then ends with */
	if (port_windows_places)
		port_windows_places();
	/* the threads' lines (HALO2_PORT_WINDOWS_NEW_THREADS), before the
	   start-up's own threads begin */
	port_seen_threads_start();
	limit = port_setting("HALO2_PORT_WINDOWS_SECONDS");
	if (limit)
		seconds = strtol(limit, 0, 10);
	/* the stack words each thread's line gives, at the limit and at a
	   crash */
	words = port_setting("HALO2_PORT_WINDOWS_STACK_WORDS");
	if (words)
	{
		long asked = strtol(words, 0, 10);
		port_place_words = asked < 0 ? 0 : asked > PORT_PLACE_WORDS_MOST ? PORT_PLACE_WORDS_MOST
			: (unsigned long)asked;
	}
	/* the threads on request: the file looked for; main is not called
	   before the thread runs (two seconds at most), as with the time
	   limit's below */
	request = port_setting("HALO2_PORT_WINDOWS_PLACES_FILE");
	if (request && _beginthread(port_requests, 0, (void *)request) != (unsigned long)-1)
	{
		int waited;
		for (waited = 0; waited < 2000 && !__atomic_load_n(&port_requests_running, __ATOMIC_SEQ_CST); waited++)
			SleepEx(1, 0);
	}
	if (seconds > 0)
	{
		int waited;
		/* the main thread, for the report at the limit: 0x2 suspend and
		   resume, 0x8 read the registers, 0x40 query */
		port_main_thread = OpenThread(0x0000004aul, 0, port_main_thread_id);
		__asm__ volatile("movl %%fs:4, %0" : "=r"(port_main_stack_high));
		/* main is not called before the thread runs (two seconds at most) */
		if (_beginthread(port_watchdog, 0, (void *)(size_t)seconds) != (unsigned long)-1)
			for (waited = 0; waited < 2000 && !__atomic_load_n(&port_watchdog_running, __ATOMIC_SEQ_CST); waited++)
				SleepEx(1, 0);
	}
	for (p = &port_first_initializer + 1; p < &port_last_initializer; p++)
		if (*p)
			(*p)();
	if (seconds > 0)
		port_say("port windows: start-up done; calling main\n");
	status = main(argc, argv, environment);
	_flushall();
	exit(status);
}

#endif
