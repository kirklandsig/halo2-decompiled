/* port/runtime/host_windows_threads.c: the host layer's clocks, sleeps and
   threads, on Windows: mutexes and conditions on slim locks and condition
   variables, a thread's processor time, and per-thread values. Built only
   for Windows. */

#ifdef _WIN32

#include "host_windows_calls.h"
#include "host_faults.h" /* port_host_fault_stack */

/* ---- the system's calls ---- */

#define PORT_INFINITE 0xFFFFFFFFu

PORT_IMPORT int __stdcall SleepConditionVariableSRW(void **variable, void **lock, unsigned long milliseconds,
	unsigned long flags);
PORT_IMPORT void __stdcall WakeConditionVariable(void **variable);
PORT_IMPORT void __stdcall WakeAllConditionVariable(void **variable);
PORT_IMPORT int __stdcall InitOnceExecuteOnce(void **once, int(__stdcall *routine)(void **, void *, void **),
	void *parameter, void **context);
PORT_IMPORT void *__stdcall GetCurrentThread(void);
PORT_IMPORT unsigned long __stdcall GetThreadId(void *thread);
PORT_IMPORT unsigned long __stdcall TlsAlloc(void);
PORT_IMPORT void *__stdcall TlsGetValue(unsigned long slot);
PORT_IMPORT int __stdcall TlsSetValue(unsigned long slot, void *value);
/* a thread's times (its creation, its end, its time in kernel mode and in
   user mode, the last two in units of 100 ns), for the processor-time
   clocks */
PORT_IMPORT int __stdcall GetThreadTimes(void *thread, uint64_t *creation, uint64_t *end, uint64_t *kernel,
	uint64_t *user);
PORT_IMPORT long __stdcall NtQueryPerformanceCounter(int64_t *counter, int64_t *frequency);
/* a wait on a thread's handle (WaitForSingleObject is one of the runtime's
   own names) */
PORT_IMPORT long __stdcall NtWaitForSingleObject(void *handle, unsigned char alertable, const int64_t *timeout);

/* ---- the C library's ---- */

int64_t __cdecl _time64(int64_t *now);
uintptr_t __cdecl _beginthreadex(void *security, unsigned int stack_size, unsigned int(__stdcall *routine)(void *),
	void *argument, unsigned int flags, unsigned int *id);
int __cdecl _localtime64_s(struct tm *parts, const int64_t *when);
int __cdecl _gmtime64_s(struct tm *parts, const int64_t *when);
int64_t __cdecl _mkgmtime64(struct tm *parts);

/* ---- time ---- */

static int port_thread_clock_time(void *thread, struct timespec *now);
static int port_thread_clock_of(clockid_t clock, struct timespec *now);

/* the wall clock's call, looked up by name once: the exact one, or on a
   Windows before 8, which has none, the usual one (its name is one the
   game uses, so it is looked up too). A program that imports a call the
   system lacks is refused before its first line */
typedef void (__stdcall *port_wall_clock_call)(uint64_t *time);

static port_wall_clock_call port_wall_clock(void)
{
	static port_wall_clock_call found;
	port_wall_clock_call call = __atomic_load_n(&found, __ATOMIC_ACQUIRE);
	if (!call)
	{
		void *library = LoadLibraryA("kernel32.dll");
		if (library)
		{
			call = (port_wall_clock_call)GetProcAddress(library, "GetSystemTimePreciseAsFileTime");
			if (!call)
				call = (port_wall_clock_call)GetProcAddress(library, "GetSystemTimeAsFileTime");
		}
		__atomic_store_n(&found, call, __ATOMIC_RELEASE);
	}
	return call;
}

int port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	if (clock == CLOCK_THREAD_CPUTIME_ID)
		return port_thread_clock_time(GetCurrentThread(), now);
	if ((clock & 3) == 2)
		return port_thread_clock_of(clock, now);
	if (clock == CLOCK_MONOTONIC)
	{
		int64_t counter = 0, frequency = 1;
		NtQueryPerformanceCounter(&counter, &frequency);
		if (frequency <= 0)
			frequency = 1;
		now->tv_sec = counter / frequency;
		now->tv_nsec = (long)((counter % frequency) * 1000000000LL / frequency);
	}
	else
	{
		uint64_t units;
		port_wall_clock()(&units);
		port_time_from_units(now, units);
	}
	return 0;
}

int port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
	/* to its end on the steady clock: Windows counts a sleep in its timer's
	   ticks too, and may end it up to one early (port_condition_wait) */
	struct timespec until;
	port_host_clock_gettime(CLOCK_MONOTONIC, &until);
	until.tv_sec += wait->tv_sec;
	until.tv_nsec += wait->tv_nsec;
	if (until.tv_nsec >= 1000000000L)
	{
		until.tv_sec++;
		until.tv_nsec -= 1000000000L;
	}
	port_host_clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
	if (left)
	{
		left->tv_sec = 0;
		left->tv_nsec = 0;
	}
	return 0;
}

time_t port_host_time(time_t *now)
{
	return _time64(now);
}

/* Round the remaining fraction up. Division already rounds a negative
   fraction toward zero when the deadline crosses a second. */
static int64_t port_time_left_ms(const struct timespec *until, const struct timespec *now)
{
	long part = until->tv_nsec - now->tv_nsec;
	return (until->tv_sec - now->tv_sec) * 1000 + (part > 0 ? part + 999999 : part) / 1000000;
}

/* sleeps until a time on the clock; a time already past returns at once */
int port_host_clock_nanosleep(int clock, int flags, const struct timespec *until, struct timespec *left)
{
	(void)left;
	if (flags != TIMER_ABSTIME)
		return EINVAL;
	for (;;)
	{
		struct timespec now;
		int64_t milliseconds;
		port_host_clock_gettime(clock, &now);
		milliseconds = port_time_left_ms(until, &now);
		if (milliseconds <= 0)
			return 0;
		SleepEx(milliseconds > 0x7FFFFFFF ? 0x7FFFFFFFu : (unsigned long)milliseconds, 0);
	}
}

struct tm *port_host_localtime_r(const time_t *when, struct tm *parts)
{
	int64_t value = *when;
	return _localtime64_s(parts, &value) == 0 ? parts : NULL;
}

struct tm *port_host_gmtime_r(const time_t *when, struct tm *parts)
{
	int64_t value = *when;
	return _gmtime64_s(parts, &value) == 0 ? parts : NULL;
}

long port_host_local_offset(int64_t seconds)
{
	struct tm parts;
	if (_localtime64_s(&parts, &seconds) != 0)
		return 0;
	/* the local time's fields read as UTC, less the time itself */
	return (long)(_mkgmtime64(&parts) - seconds);
}

/* ---- threads ---- */

/* the calling thread's id, asked for at every mutex lock, unlock and
   condition wait. The system's own current-thread-id call reads it from
   the thread's information block, with no request to the system; the id
   of the current thread's handle (GetThreadId) is the same id but asks
   the system for it, which under Wine is a request to the Wine server
   (some 30 to 50 microseconds, one at a time for every Wine process), and
   made a Windows build run at a third of the Linux build's pace. The
   system's call has a name the game uses, which the runtime defines (see
   host_windows.h), so it may not be imported: it is looked up once by
   name in kernel32.dll. Threads that ask before the look-up is done make
   it too (the same address); should it fail, the handle's id */
typedef unsigned long (__stdcall *port_thread_id_call)(void);
static port_thread_id_call port_thread_id_system;
static int port_thread_id_looked_up;

unsigned long port_host_thread_id(void)
{
	port_thread_id_call call = __atomic_load_n(&port_thread_id_system, __ATOMIC_ACQUIRE);
	if (!call && !__atomic_load_n(&port_thread_id_looked_up, __ATOMIC_ACQUIRE))
	{
		void *library = LoadLibraryA("kernel32.dll");
		call = library ? (port_thread_id_call)GetProcAddress(library, "GetCurrentThreadId") : NULL;
		__atomic_store_n(&port_thread_id_system, call, __ATOMIC_RELEASE);
		__atomic_store_n(&port_thread_id_looked_up, 1, __ATOMIC_RELEASE);
	}
	return call ? call() : GetThreadId(GetCurrentThread());
}

/* where the calling thread's id comes from: 1 for the system's
   current-thread-id call, 0 for the thread handle's id (for the test) */
int port_host_thread_id_source(void)
{
	port_host_thread_id();
	return __atomic_load_n(&port_thread_id_system, __ATOMIC_ACQUIRE) != NULL;
}

/* milliseconds to a deadline on a clock (0 when it passed); PORT_INFINITE
   without one */
static unsigned long port_wait_milliseconds(int clock, const struct timespec *deadline)
{
	struct timespec now;
	int64_t left;
	if (!deadline)
		return PORT_INFINITE;
	port_host_clock_gettime(clock, &now);
	left = port_time_left_ms(deadline, &now);
	return left <= 0 ? 0 : left >= PORT_INFINITE ? PORT_INFINITE - 1 : (unsigned long)left;
}

int pthread_mutex_init(pthread_mutex_t *mutex, const pthread_mutexattr_t *attributes)
{
	(void)attributes; /* every mutex may be taken again by its owner */
	memset(mutex, 0, sizeof(*mutex));
	return 0;
}

int pthread_mutex_destroy(pthread_mutex_t *mutex)
{
	(void)mutex;
	return 0;
}

static int port_mutex_take(pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	while (mutex->owner && mutex->owner != self)
	{
		unsigned long wait = port_wait_milliseconds(clock, deadline);
		if (wait == 0)
		{
			result = ETIMEDOUT;
			break;
		}
		SleepConditionVariableSRW(&mutex->released, &mutex->lock, wait, 0);
	}
	if (result == 0)
	{
		mutex->owner = self;
		mutex->count++;
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutex_lock(pthread_mutex_t *mutex)
{
	return port_mutex_take(mutex, CLOCK_REALTIME, NULL);
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_mutex_take(mutex, CLOCK_REALTIME, deadline);
}

int pthread_mutex_clocklock(pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	return port_mutex_take(mutex, clock, deadline);
}

int pthread_mutex_trylock(pthread_mutex_t *mutex)
{
	unsigned long self = port_host_thread_id();
	int result = EBUSY;
	AcquireSRWLockExclusive(&mutex->lock);
	if (!mutex->owner || mutex->owner == self)
	{
		mutex->owner = self;
		mutex->count++;
		result = 0;
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutex_unlock(pthread_mutex_t *mutex)
{
	unsigned long self = port_host_thread_id();
	int result = EPERM;
	AcquireSRWLockExclusive(&mutex->lock);
	if (mutex->owner == self)
	{
		result = 0;
		if (--mutex->count == 0)
		{
			mutex->owner = 0;
			WakeConditionVariable(&mutex->released);
		}
	}
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_mutexattr_init(pthread_mutexattr_t *attributes)
{
	attributes->type = 0;
	return 0;
}

int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int type)
{
	attributes->type = type;
	return 0;
}

int pthread_mutexattr_destroy(pthread_mutexattr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_cond_init(pthread_cond_t *condition, const void *attributes)
{
	(void)attributes;
	condition->variable = NULL;
	return 0;
}

int pthread_cond_destroy(pthread_cond_t *condition)
{
	(void)condition;
	return 0;
}

/* gives the mutex up and sleeps on the condition in one step (the slim
   lock is held from the give-up until the sleep releases it, so a signal
   sent once the mutex is free cannot be missed), then takes the mutex
   back with its count */
static int port_condition_wait(pthread_cond_t *condition, pthread_mutex_t *mutex, int clock,
	const struct timespec *deadline)
{
	unsigned long self = port_host_thread_id();
	int count, result = 0;
	AcquireSRWLockExclusive(&mutex->lock);
	count = mutex->count;
	mutex->owner = 0;
	mutex->count = 0;
	WakeConditionVariable(&mutex->released);
	/* Windows counts a wait in its timer's ticks and may end it up to one
	   early. The deadline has then not come, and the wait is told to its
	   caller as a wake without a signal, which every caller must allow for
	   (POSIX's rule), not as the time being up */
	if (!SleepConditionVariableSRW(&condition->variable, &mutex->lock, port_wait_milliseconds(clock, deadline), 0) &&
		deadline && port_wait_milliseconds(clock, deadline) == 0)
		result = ETIMEDOUT;
	while (mutex->owner && mutex->owner != self)
		SleepConditionVariableSRW(&mutex->released, &mutex->lock, PORT_INFINITE, 0);
	mutex->owner = self;
	mutex->count = count;
	ReleaseSRWLockExclusive(&mutex->lock);
	return result;
}

int pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex)
{
	return port_condition_wait(condition, mutex, CLOCK_REALTIME, NULL);
}

int pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *deadline)
{
	return port_condition_wait(condition, mutex, CLOCK_REALTIME, deadline);
}

int pthread_cond_clockwait(pthread_cond_t *condition, pthread_mutex_t *mutex, int clock, const struct timespec *deadline)
{
	return port_condition_wait(condition, mutex, clock, deadline);
}

int pthread_cond_broadcast(pthread_cond_t *condition)
{
	WakeAllConditionVariable(&condition->variable);
	return 0;
}

int pthread_cond_signal(pthread_cond_t *condition)
{
	WakeConditionVariable(&condition->variable);
	return 0;
}

static int __stdcall port_once_routine(void **once, void *routine, void **context)
{
	(void)once;
	(void)context;
	((void (*)(void))routine)();
	return 1;
}

int pthread_once(pthread_once_t *once, void (*routine)(void))
{
	return InitOnceExecuteOnce(once, port_once_routine, (void *)routine, NULL) ? 0 : EINVAL;
}

int pthread_attr_init(pthread_attr_t *attributes)
{
	attributes->stack_size = 0;
	attributes->detached = 0;
	return 0;
}

int pthread_attr_destroy(pthread_attr_t *attributes)
{
	(void)attributes;
	return 0;
}

int pthread_attr_setstacksize(pthread_attr_t *attributes, size_t size)
{
	attributes->stack_size = size;
	return 0;
}

int pthread_attr_setdetachstate(pthread_attr_t *attributes, int state)
{
	attributes->detached = state;
	return 0;
}

/* a thread's record: freed by the thread itself when it is detached, by
   pthread_join otherwise. One lock and one condition for all records
   (threads start and end rarely), so a record can be freed as soon as its
   reader is done with it.

   A thread that may be joined keeps its handle (_beginthreadex gives it to
   the caller; a thread made detached has its closed at once), and
   pthread_join waits on it after the routine's result is in:
   the thread has then left this file's code and the C library's, as
   glibc's join waits for the thread's end. Without that wait, a library
   (a DLL) built with the host layer could not be unloaded safely after
   joining its threads: a thread joined a moment before could still be in
   port_thread_entry_joinable, which lives in the library. A thread detached while
   it runs keeps its handle until it ends (it closes the handle itself, as
   it frees its record), so its processor-time clock can be read until
   then; pthread_detach closes the handle of a thread that has ended. */
struct port_thread_record
{
	void *(*routine)(void *);
	void *argument;
	void *result;
	void *handle;
	int finished;
	int detached;
	struct port_thread_record *next; /* in the list of the records there are */
};

static void *port_threads_lock;    /* SRWLOCK */
static void *port_threads_changed; /* CONDITION_VARIABLE */
/* every record that is not freed, so that a clock made from a thread that
   has ended is known for what it is (port_host_clock_gettime) */
static struct port_thread_record *port_threads_first;

/* takes a record out of the list and frees it, under the lock */
static void port_thread_forget(struct port_thread_record *record)
{
	struct port_thread_record **at = &port_threads_first;
	while (*at && *at != record)
		at = &(*at)->next;
	if (*at)
		*at = record->next;
	free(record);
}

/* the start-up's room at the bottom of a thread's stack for a stack
   overflow's report (windows/start.c, "A stack overflow"), kept by each
   thread before its routine runs; a weak name, null in a library built
   with the host layer and no start-up, whose threads keep none */
void __cdecl port_windows_stack_room(void) __attribute__((weak));

/* host_faults.h's alternate signal stack for a stack overflow's report
   is Linux's (sse_fixup.c); on Windows the start-up keeps its room on the
   main thread before main and on each thread started here, so there is
   nothing to do: 1 when the program has the start-up, 0 without it */
int PORT_HOST_CALL port_host_fault_stack(void)
{
	return port_windows_stack_room != NULL;
}

static void port_thread_run(struct port_thread_record *record)
{
	void *result;
	if (port_windows_stack_room)
		port_windows_stack_room();
	result = record->routine(record->argument);
	AcquireSRWLockExclusive(&port_threads_lock);
	if (record->detached)
	{
		/* its handle, kept since pthread_detach (null for a thread made
		   detached, whose handle is the C library's), closed here; the
		   thread goes on to its end */
		void *handle = record->handle;
		port_thread_forget(record);
		ReleaseSRWLockExclusive(&port_threads_lock);
		if (handle)
			NtClose(handle);
		return;
	}
	record->result = result;
	record->finished = 1;
	WakeAllConditionVariable(&port_threads_changed);
	ReleaseSRWLockExclusive(&port_threads_lock);
}

#define PORT_THREAD_STACK_KEPT 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */

/* a thread: _beginthreadex's routine */
static unsigned int __stdcall port_thread_entry_joinable(void *start)
{
	port_thread_run((struct port_thread_record *)start);
	return 0;
}

/* _beginthreadex for both: a detached thread's handle is closed here (the
   thread runs on without it; CloseHandle is one of the runtime's own
   names, so NtClose), that of one that may be joined is the record's until
   pthread_join or pthread_detach closes it */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	struct port_thread_record *record = (struct port_thread_record *)calloc(1, sizeof(*record));
	int detached = attributes && attributes->detached;
	/* 1 MB for a thread that names no size: 0 would be the program's own
	   main stack's (the link's /STACK, 8 MB), of the 4 GB of addresses a
	   thread. The flag below makes the size the room kept; without it the
	   size is what is committed at once, in a room of 8 MB still */
	unsigned int stack_size = attributes && attributes->stack_size ? (unsigned int)attributes->stack_size : 1u << 20;
	uintptr_t handle;
	if (!record)
		return ENOMEM;
	record->routine = routine;
	record->argument = argument;
	record->detached = detached;
	AcquireSRWLockExclusive(&port_threads_lock);
	record->next = port_threads_first;
	port_threads_first = record;
	ReleaseSRWLockExclusive(&port_threads_lock);
	/* set before the thread can end: a detached thread frees its record */
	*thread = detached ? 0 : (pthread_t)(uintptr_t)record;
	if (detached)
	{
		/* (_beginthread, which closes it itself, takes no flag) */
		handle = _beginthreadex(NULL, stack_size, port_thread_entry_joinable, record, PORT_THREAD_STACK_KEPT, NULL);
		if (handle)
			NtClose((void *)handle);
	}
	else
	{
		/* the record holds the handle before anyone may join (the caller
		   has not had the thread's name yet) */
		handle = _beginthreadex(NULL, stack_size, port_thread_entry_joinable, record, PORT_THREAD_STACK_KEPT, NULL);
		record->handle = (void *)handle;
	}
	if (!handle)
	{
		AcquireSRWLockExclusive(&port_threads_lock);
		port_thread_forget(record);
		ReleaseSRWLockExclusive(&port_threads_lock);
		*thread = 0;
		return EAGAIN;
	}
	return 0;
}

int pthread_join(pthread_t thread, void **result)
{
	struct port_thread_record *record = (struct port_thread_record *)(uintptr_t)thread;
	void *value, *handle;
	if (!record)
		return EINVAL;
	AcquireSRWLockExclusive(&port_threads_lock);
	while (!record->finished)
		SleepConditionVariableSRW(&port_threads_changed, &port_threads_lock, PORT_INFINITE, 0);
	value = record->result;
	handle = record->handle;
	port_thread_forget(record);
	ReleaseSRWLockExclusive(&port_threads_lock);
	/* the thread itself to its end (above) */
	if (handle)
	{
		NtWaitForSingleObject(handle, 0, NULL);
		NtClose(handle);
	}
	if (result)
		*result = value;
	return 0;
}

int pthread_detach(pthread_t thread)
{
	struct port_thread_record *record = (struct port_thread_record *)(uintptr_t)thread;
	void *handle;
	if (!record)
		return 0; /* detached from its start */
	AcquireSRWLockExclusive(&port_threads_lock);
	/* a thread that has ended: its record and handle go now; one that
	   runs keeps both, and closes them at its end (port_thread_run) */
	handle = NULL;
	if (record->finished)
	{
		handle = record->handle;
		port_thread_forget(record);
	}
	else
		record->detached = 1;
	ReleaseSRWLockExclusive(&port_threads_lock);
	if (handle)
		NtClose(handle);
	return 0;
}

int sched_yield(void)
{
	SleepEx(0, 0);
	return 0;
}

/* a thread's processor-time clock: its record's address with 2 in its two
   low bits (a record, from calloc, is aligned to 8 at least), which no
   other clock's number has (0, 1 and 3 are the header's clocks); the
   record's handle is read when the clock is, until the record is freed.
   A clock kept past that fails (EINVAL), as Linux's does for a thread that
   is gone */
int pthread_getcpuclockid(pthread_t thread, clockid_t *clock)
{
	uintptr_t record = (uintptr_t)thread;
	if (!record || (record & 3))
		return ESRCH;
	*clock = (clockid_t)(record | 2);
	return 0;
}

static int port_thread_clock_of(clockid_t clock, struct timespec *now)
{
	const struct port_thread_record *wanted =
		(const struct port_thread_record *)((uintptr_t)(unsigned int)clock & ~(uintptr_t)3);
	const struct port_thread_record *record;
	int result;
	/* the lock is held for the question too: a record's thread closes its
	   handle only once it has the lock */
	AcquireSRWLockExclusive(&port_threads_lock);
	for (record = port_threads_first; record && record != wanted; record = record->next)
		;
	result = port_thread_clock_time(record ? record->handle : NULL, now);
	ReleaseSRWLockExclusive(&port_threads_lock);
	return result;
}

/* a thread's processor time: its time in kernel and in user mode (in the
   system's units of 100 ns, counted at its scheduler's ticks); -1 with
   errno EINVAL when the thread's handle is gone or its times cannot be
   read */
static int port_thread_clock_time(void *thread, struct timespec *now)
{
	uint64_t creation, end, kernel, user, units;
	if (!thread || !GetThreadTimes(thread, &creation, &end, &kernel, &user))
	{
		errno = EINVAL;
		return -1;
	}
	units = kernel + user;
	now->tv_sec = (int64_t)(units / 10000000u);
	now->tv_nsec = (long)(units % 10000000u) * 100;
	return 0;
}

long port_host_thread_slot(void)
{
	unsigned long slot = TlsAlloc();
	return slot == 0xFFFFFFFFu ? -1 : (long)slot;
}

void *port_host_thread_value(long slot)
{
	return TlsGetValue((unsigned long)slot);
}

void port_host_set_thread_value(long slot, void *value)
{
	TlsSetValue((unsigned long)slot, value);
}

#endif
