/* port/checks/races_windows.h: what races.c has of Windows: memory, the log, a value for each thread, the system's
   calls
   where threads meet, and the C library's calls that start a thread, hand out memory or read a file. What each
   function that races.c asks for has to do is said in races.c, under "what the system's own file
   has for this one".

   The port's threads, mutexes and waits are its own on Windows (port/runtime/host_windows_threads.c). They are made of the
   system's slim locks and condition variables, so those are followed here, and the port's own code around them is looked at
   like all other. Each of these functions stands in the place of the system's: the port's files reach a system call through
   a pointer that the linker takes from the system's list, __imp__NAME, unless the program has one of that name itself.

   Begin with RACES_SYSTEM, which puts a function in the place of the system's, and RACES_REAL, by which it calls the
   system's own. AcquireSRWLockExclusive is a short example of both. */

/* Begins the function that stands in the place of the system's call "name". bytes: the size of its parameters, which is the
   end of the pointer's name for the linker (__imp__NAME@BYTES). races_test.py reads which calls are followed from the
   lines
   of this file that begin with "RACES_SYSTEM(" or "RACES_OWN uintptr_t __cdecl", so keep that form. */
#define RACES_SYSTEM(result, name, bytes, parameters) \
	static RACES_OWN result __stdcall races_##name parameters; \
	result (__stdcall *races_pointer_##name) parameters __asm__("__imp__" #name "@" #bytes) = races_##name; \
	static RACES_OWN result __stdcall races_##name parameters
/* Declares "real", a pointer to the system's or the C library's own function "name", for the function that stands in
   its place
   here. where: RACES_KERNEL or RACES_C_LIBRARY. It is looked up once (races_find). */
#define RACES_REAL(where, result, convention, name, parameters) \
	static void *volatile real_place; \
	result (convention *real) parameters = (result (convention *) parameters)races_find(&real_place, where, #name)

__declspec(dllimport) void *__stdcall LoadLibraryA(const char *name);
__declspec(dllimport) void *__stdcall GetProcAddress(void *library, const char *name);
__declspec(dllimport) size_t __cdecl _msize(void *block);
__declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
__declspec(dllimport) void *__stdcall GetCurrentProcess(void);
__declspec(dllimport) int __stdcall TerminateProcess(void *process, unsigned int status);
__declspec(dllimport) unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);
__declspec(dllimport) unsigned long __stdcall TlsAlloc(void);
__declspec(dllimport) int __stdcall VirtualFreeEx(void *process, void *memory, size_t size, unsigned long type);
int __cdecl _open(const char *path, int flags, ...);
int __cdecl _write(int file, const void *line, unsigned int size);

enum
{
	RACES_KERNEL, RACES_C_LIBRARY,	/* where races_find looks */
	RACES_HOLDS_ADDRESS = 4 | 2,	/* GetModuleHandleExA's words: the library that an address lies in, no more held than before */
	RACES_RESERVE_AND_COMMIT = 0x3000, RACES_RELEASE = 0x8000, RACES_READ_WRITE = 4,
	RACES_NEW_AT_THE_END = 0x1 | 0x8 | 0x100 | 0x80,	/* _open's words: written only, at the end, made new, kept from children */
	RACES_SLOTS = 64	/* the values for each thread that lie in its own block (fs) */
};

/* Returns the address of the function "name" and keeps it in *place for the next call. where: RACES_KERNEL for the
   system's
   library, RACES_C_LIBRARY for the C library that the program is linked with. There are two C libraries, and memory
   goes back
   to the one it came from, so the right one is the one that has the program's _msize. */
static RACES_OWN __attribute__((noinline)) void *races_find(void *volatile *place, int where, const char *name)
{
	void *library;
	if (*place)
		return *place;
	library = LoadLibraryA("kernel32.dll");
	if (where == RACES_C_LIBRARY)
		((int (__stdcall *)(unsigned long, void *, void **))GetProcAddress(library, "GetModuleHandleExA"))(
			RACES_HOLDS_ADDRESS, (void *)_msize, &library);
	return *place = GetProcAddress(library, name);
}

/* ---- a value for each thread ---- */

static unsigned long races_slot = RACES_SLOTS;

RACES_INLINE struct races_thread *races_self(void)
{
	struct races_thread *self;
	if (races_slot >= RACES_SLOTS)
		return NULL;
	/* (0xe10: where the slots begin in the thread's own block; volatile: it is another value after races_set_self) */
	__asm__ __volatile__("movl %%fs:0xe10(,%1,4), %0" : "=r"(self) : "r"(races_slot));
	return self;
}

/* (the first call is the main thread's, before there is another one) */
static RACES_OWN void races_set_self(struct races_thread *self)
{
	if (races_slot >= RACES_SLOTS && (races_slot = TlsAlloc()) >= RACES_SLOTS)
		races_end_program();
	__asm__ __volatile__("movl %0, %%fs:0xe10(,%1,4)" : : "r"(self), "r"(races_slot));
}

/* Gives the newest step of every thread: the thread that asks is taken to know all that was done before its first
   call here.
   This is for a thread that the system starts, as the program asks it to for the report of a crash. One that the port
   starts
   gets what its starter knew in the place of this (races_take_start). The answer is valid until the next call. */
static RACES_OWN const uint32_t *races_parent(void)
{
	static uint32_t all[RACES_THREADS];
	int i;
	for (i = 0; i < RACES_THREADS; i++)
		all[i] = races_threads[i].clock[i];
	return all;
}

/* ---- memory, and the log ---- */

RACES_SYSTEM(void *, VirtualAllocEx, 20, (void *process, void *at, size_t size, unsigned long type, unsigned long protection))
{
	RACES_REAL(RACES_KERNEL, void *, __stdcall, VirtualAllocEx, (void *, void *, size_t, unsigned long, unsigned long));
	void *memory = real(process, at, size, type, protection);
	if (memory)
		races_forget((uintptr_t)memory, size);
	return memory;
}

static RACES_OWN void *races_get_memory(size_t size)
{
	RACES_REAL(RACES_KERNEL, void *, __stdcall, VirtualAllocEx, (void *, void *, size_t, unsigned long, unsigned long));
	return real(GetCurrentProcess(), NULL, size, RACES_RESERVE_AND_COMMIT, RACES_READ_WRITE);
}

static RACES_OWN void races_free_memory(void *memory, size_t size)
{
	VirtualFreeEx(GetCurrentProcess(), memory, 0, RACES_RELEASE);
}

static RACES_OWN void races_yield(void)
{
	SleepEx(0, 0);
}

/* Returns the size of the calling thread's stack and puts its lowest address into *low. The thread's own block has the
   stack's end and the place where its room begins. */
static RACES_OWN size_t races_stack(uintptr_t *low)
{
	uintptr_t end;
	__asm__("movl %%fs:4, %0" : "=r"(end));
	__asm__("movl %%fs:0xe0c, %0" : "=r"(*low));
	return end - *low;
}

static RACES_OWN void races_end_program(void)
{
	TerminateProcess(GetCurrentProcess(), 3);
	__builtin_unreachable();
}

static int races_log = 2;

static RACES_OWN void races_write(const char *line, size_t size)
{
	_write(races_log, line, size);
}

static RACES_OWN unsigned long races_program_path(char *path, unsigned long size)
{
	RACES_REAL(RACES_KERNEL, unsigned long, __stdcall, GetModuleFileNameA, (void *, char *, unsigned long));
	return real(NULL, path, size);
}

static RACES_OWN void races_open_log(void)
{
	RACES_REAL(RACES_KERNEL, unsigned long, __stdcall, GetEnvironmentVariableA, (const char *, char *, unsigned long));
	char path[512], program[512], number[12], *out;
	unsigned long size = real("RACES_LOG", path, sizeof(path) - sizeof(number)), left = GetCurrentProcessId();
	int digits = sizeof(number);
	if (size && size < sizeof(path) - sizeof(number))
	{
		number[--digits] = 0;
		do
			number[--digits] = '0' + left % 10;
		while (left /= 10);
		number[--digits] = '.';
		races_put(path + size, number + digits)[0] = 0;
		races_log = _open(path, RACES_NEW_AT_THE_END, 0600);
	}
	out = races_put(program, "races of ");
	out += races_program_path(out, sizeof(program) - (out - program) - 1);
	*out++ = '\n';
	races_write(program, out - program);
}

/* (the linker's map beside the program has the names) */
static RACES_OWN void races_keep_program(void)
{
}

/* ---- threads ---- */

struct races_start
{
	unsigned int (__stdcall *routine)(void *);	/* of a thread that _beginthreadex starts */
	void (__cdecl *plain)(void *);			/* of one that _beginthread starts */
	void *argument;
	uint32_t clock[RACES_THREADS];
};

void *__cdecl malloc(size_t size);
void __cdecl free(void *block);

/* What a new thread is handed: its argument, and what the calling thread knows now. NULL when there is no memory. The caller
   puts the routine in, and frees this when no thread starts. */
static RACES_OWN struct races_start *races_new_start(void *argument)
{
	struct races_start *start = malloc(sizeof(*start));
	if (start)
	{
		start->argument = argument;
		races_give_start(races_me(), start->clock);
	}
	return start;
}

/* Takes over, in the new thread, what races_new_start made: gives the thread what its starter knew, frees data and returns a
   copy of it. (The program's start-up is called for each thread before this. So the thread may have its number by now, and with
   it the clock that races_parent gives to a thread whose start it did not see.) */
static RACES_OWN struct races_start races_take_start(void *data)
{
	struct races_start start = *(struct races_start *)data;
	struct races_thread *self = races_me();
	uint32_t i;
	free(data);
	for (i = 0; i < RACES_THREADS; i++)
		if (i != self->number)
			self->clock[i] = start.clock[i];
	return start;
}

static RACES_OWN unsigned int __stdcall races_thread_begin(void *data)
{
	struct races_start start = races_take_start(data);
	unsigned int result = start.routine(start.argument);
	races_leave();
	return result;
}

static RACES_OWN void __cdecl races_plain_thread_begin(void *data)
{
	struct races_start start = races_take_start(data);
	start.plain(start.argument);
	races_leave();
}

RACES_OWN uintptr_t __cdecl _beginthreadex(void *security, unsigned int stack, unsigned int (__stdcall *routine)(void *),
	void *argument, unsigned int flags, unsigned int *id)
{
	RACES_REAL(RACES_C_LIBRARY, uintptr_t, __cdecl, _beginthreadex, (void *, unsigned int, unsigned int (__stdcall *)(void *),
		void *, unsigned int, unsigned int *));
	struct races_start *start = races_new_start(argument);
	uintptr_t thread;
	if (!start)
		return 0;
	start->routine = routine;
	thread = real(security, stack, races_thread_begin, start, flags, id);
	if (!thread)
		free(start);
	return thread;
}

RACES_OWN uintptr_t __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack, void *argument)
{
	RACES_REAL(RACES_C_LIBRARY, uintptr_t, __cdecl, _beginthread, (void (__cdecl *)(void *), unsigned int, void *));
	struct races_start *start = races_new_start(argument);
	uintptr_t thread;
	if (!start)
		return (uintptr_t)-1;
	start->plain = routine;
	thread = real(races_plain_thread_begin, stack, start);
	if (thread == (uintptr_t)-1)
		free(start);
	return thread;
}

/* ---- the system's calls where threads meet ---- */

RACES_SYSTEM(void, AcquireSRWLockExclusive, 4, (void **lock))
{
	RACES_REAL(RACES_KERNEL, void, __stdcall, AcquireSRWLockExclusive, (void **));
	real(lock);
	RACES_TAKE(lock);
}

RACES_SYSTEM(void, AcquireSRWLockShared, 4, (void **lock))
{
	RACES_REAL(RACES_KERNEL, void, __stdcall, AcquireSRWLockShared, (void **));
	real(lock);
	RACES_TAKE(lock);
}

RACES_SYSTEM(void, ReleaseSRWLockExclusive, 4, (void **lock))
{
	RACES_REAL(RACES_KERNEL, void, __stdcall, ReleaseSRWLockExclusive, (void **));
	RACES_GIVE(lock);
	real(lock);
}

RACES_SYSTEM(void, ReleaseSRWLockShared, 4, (void **lock))
{
	RACES_REAL(RACES_KERNEL, void, __stdcall, ReleaseSRWLockShared, (void **));
	RACES_GIVE(lock);
	real(lock);
}

RACES_SYSTEM(int, SleepConditionVariableSRW, 16, (void **condition, void **lock, unsigned long milliseconds,
	unsigned long flags))
{
	RACES_REAL(RACES_KERNEL, int, __stdcall, SleepConditionVariableSRW, (void **, void **, unsigned long, unsigned long));
	int result;
	RACES_GIVE(lock);
	result = real(condition, lock, milliseconds, flags);
	RACES_TAKE(lock);
	return result;
}

struct races_once { int (__stdcall *routine)(void **, void *, void **); void *argument; };

static RACES_OWN int __stdcall races_once_begin(void **once, void *data, void **context)
{
	const struct races_once *asked = data;
	int result = asked->routine(once, asked->argument, context);
	RACES_GIVE(once);
	return result;
}

RACES_SYSTEM(int, InitOnceExecuteOnce, 16, (void **once, int (__stdcall *routine)(void **, void *, void **), void *argument,
	void **context))
{
	RACES_REAL(RACES_KERNEL, int, __stdcall, InitOnceExecuteOnce, (void **, int (__stdcall *)(void **, void *, void **), void *,
		void **));
	struct races_once asked = {routine, argument};
	int result = real(once, races_once_begin, &asked, context);
	RACES_TAKE(once);
	return result;
}

/* ---- the C library's memory, and its reads of files ---- */

/* Clears the marks on a block that is about to go back to the C library (races_forget). A library that the program loads,
   such as the films' decoder, may get it next and hand it to the program. */
static RACES_OWN void races_over_and_done(void *block)
{
	if (block)
		races_forget((uintptr_t)block, _msize(block));
}

/* Makes the function that stands in the place of the C library's call "name". It returns the memory that the library hands
   out, with the marks on it cleared. size: how many bytes that is. */
#define RACES_FRESH(name, parameters, arguments, size) \
	RACES_OWN void *__cdecl name parameters \
	{ \
		RACES_REAL(RACES_C_LIBRARY, void *, __cdecl, name, parameters); \
		void *result = real arguments; \
		if (result) \
			races_forget((uintptr_t)result, size); \
		return result; \
	}
RACES_FRESH(malloc, (size_t size), (size), size)
RACES_FRESH(calloc, (size_t count, size_t size), (count, size), count * size)
RACES_OWN void *__cdecl realloc(void *block, size_t size)
{
	RACES_REAL(RACES_C_LIBRARY, void *, __cdecl, realloc, (void *, size_t));
	void *result;
	races_over_and_done(block);
	result = real(block, size);
	if (result)
		races_forget((uintptr_t)result, size);
	return result;
}
RACES_OWN void __cdecl free(void *block)
{
	RACES_REAL(RACES_C_LIBRARY, void, __cdecl, free, (void *));
	races_over_and_done(block);
	real(block);
}

/* what is read from a file is written by the thread that asks */
RACES_OWN int __cdecl _read(int file, void *to, unsigned int size)
{
	RACES_REAL(RACES_C_LIBRARY, int, __cdecl, _read, (int, void *, unsigned int));
	int got = real(file, to, size);
	if (got > 0)
		RACES_LOOK(to, got, RACES_WRITES);
	return got;
}
