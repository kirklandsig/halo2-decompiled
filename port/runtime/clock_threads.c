/* port/runtime/clock_threads.c: the tick count, the performance counter,
   debug output, and threads, mutexes, semaphores and waits, on the host's
   clock and POSIX threads.

   What the callers rely on:
   - GetTickCount: milliseconds that only move forward and wrap at 32 bits;
     the game keeps differences (main_menu_music.cpp, online_session_search.cpp)
     and next-due times (animation_cache.cpp, unicode_strings.cpp), and seeds
     random numbers with it (transport_random.cpp).
   - QueryPerformanceCounter and QueryPerformanceFrequency (declared by the
     game in havok_processor_clock.cpp): havok_clock_get_ticks_per_second measures the time stamp
     counter's rate as clock ticks per counter tick times the frequency, so
     only the counter's rate has to be right.
   - the time stamp counter itself: timing_ticks_to_seconds takes it to count
     733,333,333 a second (port_time_stamp).
   - async.cpp: one worker thread (CreateThread with a 0x4000-byte stack,
     priority 1), two mutexes taken and released around list changes, and a
     semaphore counting queued tasks (at most 150), all waited on with
     INFINITE; no result of these calls is read.
   - SwitchToThread and Sleep(0) (dialog_callbacks.cpp) give up the processor
     while the game polls for a task to finish. The first counts the time
     (game_waits.c).
   - GetCurrentThreadId: saved_game_locations.cpp and saved_game_file_lock.cpp compare
     it with a thread recorded earlier. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#endif

#include "runtime.h"
#include "game_waits.h"
#include "monotonic.h"
#include "host_faults.h" /* port_host_fault_stack */

/* ---- the clock ---- */

static uint64_t port_tick_base;
static pthread_once_t port_tick_once = PTHREAD_ONCE_INIT;

static void port_tick_start(void)
{
	port_tick_base = port_monotonic_ns();
}

/* milliseconds since the runtime first read the clock (the port's choice:
   a console counts from its start, so the count wraps only after 49.7 days
   of running, as there) */
PORT_EXPORT(GetTickCount, "_GetTickCount@0");
DWORD WINAPI port_GetTickCount(void)
{
	pthread_once(&port_tick_once, port_tick_start);
	return (DWORD)((port_monotonic_ns() - port_tick_base) / 1000000u);
}

/* the counter: the host's monotonic clock in nanoseconds (the port's
   choice of rate, given by the frequency) */
#define PORT_COUNTER_FREQUENCY 1000000000LL

int __stdcall port_QueryPerformanceCounter(long long *count) PORT_SYMBOL(QueryPerformanceCounter, "_QueryPerformanceCounter@4");
int __stdcall port_QueryPerformanceCounter(long long *count)
{
	*count = (long long)port_monotonic_ns();
	return TRUE;
}

int __stdcall port_QueryPerformanceFrequency(long long *frequency) PORT_SYMBOL(QueryPerformanceFrequency, "_QueryPerformanceFrequency@4");
int __stdcall port_QueryPerformanceFrequency(long long *frequency)
{
	*frequency = PORT_COUNTER_FREQUENCY;
	return TRUE;
}

/* ---- the processor's time stamp counter ----

   The game reads it with the instruction itself (rdtsc) and takes it to run at
   the console's rate, 733,333,333 a second (timing_ticks_to_seconds): the waits
   for memory from the texture cache (include/texture_cache_allocation_retry.h)
   give up after a tenth of a second or a whole one of it. A PC's counter runs at
   a rate of its own, two to five billion a second, by which those waits would
   end several times too soon. On many PCs it also begins again at 0 after a
   sleep: a wait that was going on would then last for as long as the PC had
   been on before.

   So the steady clock gives the count: 11 for every 15 of its nanoseconds. That
   takes a little longer than the instruction, and the game reads the counter
   only a few times a minute. */
unsigned long long port_time_stamp(void)
{
	const uint64_t ns = port_monotonic_ns();
	return ns / 15 * 11 + ns % 15 * 11 / 15;
}

/* port_time_stamp_in_place: the count in EDX:EAX, where the instruction has
   just left the processor's (port/compat/msvc.h). It is called from inside an
   assembly block, so it changes no other register. That needs assembly: a C
   function does not keep ECX, and the clock may use the float and the vector
   registers. */
#if defined(__i386__)
#define PORT_TEXT_OF(x) #x
#define PORT_TEXT(x) PORT_TEXT_OF(x)
#define PORT_C_NAME(name) PORT_TEXT(__USER_LABEL_PREFIX__) name
__asm__(
	".text\n"
	".p2align 4\n"
	".globl " PORT_C_NAME("port_time_stamp_in_place") "\n"
#ifdef __ELF__
	".type port_time_stamp_in_place, @function\n"
#endif
	PORT_C_NAME("port_time_stamp_in_place") ":\n"
	"	pushfl\n"
	"	pushl %ecx\n"
	"	pushl %ebp\n"
	"	movl %esp, %ebp\n"
	/* an empty float stack and the alignment the C library expects */
	"	subl $512, %esp\n"
	"	andl $-16, %esp\n"
	"	fxsave (%esp)\n"
	"	fninit\n"
	"	cld\n"
	"	call " PORT_C_NAME("port_time_stamp") "\n"
	"	fxrstor (%esp)\n"
	"	movl %ebp, %esp\n"
	"	popl %ebp\n"
	"	popl %ecx\n"
	"	popfl\n"
	"	ret\n"
#ifdef __ELF__
	".size port_time_stamp_in_place, . - port_time_stamp_in_place\n"
#endif
);
#endif

/* debug output (havok_debug_writer.cpp passes whole lines): the host's
   standard error (the port's choice) */
void __stdcall port_OutputDebugStringA(char const *text) PORT_SYMBOL(OutputDebugStringA, "_OutputDebugStringA@4");
void __stdcall port_OutputDebugStringA(char const *text)
{
	if (text)
	{
#ifdef _WIN32
		port_host_error_text(text);
#else
		fputs(text, stderr);
		fflush(stderr);
#endif
	}
}

/* ---- giving up the processor ---- */

PORT_EXPORT(SwitchToThread, "_SwitchToThread@0");
void WINAPI port_SwitchToThread(void)
{
	port_wait_turn(__builtin_return_address(0));
}

PORT_EXPORT(Sleep, "_Sleep@4");
void WINAPI port_Sleep(DWORD milliseconds)
{
	struct timespec wait;
	if (milliseconds == 0)
	{
		sched_yield();
		return;
	}
	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	while (nanosleep(&wait, &wait) != 0 && errno == EINTR)
		;
}

/* the host's thread id: unique among running threads and never 0 */
PORT_EXPORT(GetCurrentThreadId, "_GetCurrentThreadId@0");
DWORD WINAPI port_GetCurrentThreadId(void)
{
#ifdef _WIN32
	return (DWORD)port_host_thread_id();
#else
	return (DWORD)syscall(SYS_gettid);
#endif
}

/* ---- waiting with a timeout ---- */

/* A thread or semaphore needs both before it can accept a wait. */
static int port_wait_init(pthread_mutex_t *lock, pthread_cond_t *changed)
{
	int error = pthread_mutex_init(lock, NULL);
	if (!error)
	{
		error = pthread_cond_init(changed, NULL);
		if (error)
			pthread_mutex_destroy(lock);
	}
	if (error)
		port_set_error(PORT_ERROR_HOST(error));
	return !error;
}

/* ---- threads ---- */

struct port_thread
{
	port_thread_routine routine;
	void *parameter;
	pthread_mutex_t lock;
	pthread_cond_t finished_changed;
	int finished;
	int references; /* the handle and the running thread */
};

static void port_thread_release(struct port_thread *thread)
{
	if (__atomic_sub_fetch(&thread->references, 1, __ATOMIC_ACQ_REL) == 0)
	{
		pthread_mutex_destroy(&thread->lock);
		pthread_cond_destroy(&thread->finished_changed);
		free(thread);
	}
}

static void *port_thread_start(void *argument)
{
	struct port_thread *thread = (struct port_thread *)argument;
	/* an alternate signal stack, so a stack overflow on the game's thread
	   is reported (host_faults.h; nothing to do on Windows, where the host
	   layer's thread start keeps the start-up's room) */
	port_host_fault_stack();
#ifdef PORT_APP
	PORT_APP_WORD(thread->parameter);
#endif
	thread->routine(thread->parameter);
	pthread_mutex_lock(&thread->lock);
	thread->finished = 1;
	pthread_cond_broadcast(&thread->finished_changed);
	pthread_mutex_unlock(&thread->lock);
	port_thread_release(thread);
	return NULL;
}

static void port_thread_close(void *object)
{
	port_thread_release((struct port_thread *)object);
}

/* the smallest stack the port gives a thread: the game asks for 0x4000
   bytes (async.cpp), sized for the console's library; the host's calls
   behind the runtime need more (the port's choice) */
#define PORT_THREAD_MINIMUM_STACK (1024 * 1024)

PORT_EXPORT(CreateThread, "_CreateThread@24");
HANDLE WINAPI port_CreateThread(void *security, DWORD stack_size, port_thread_routine routine,
	void *parameter, DWORD flags, DWORD *thread_id)
{
	pthread_attr_t attributes;
	pthread_t worker;
	int error;
	HANDLE handle;
	struct port_thread *thread = (struct port_thread *)calloc(1, sizeof(*thread));
	(void)security;
	(void)flags; /* the game passes 0: the thread starts at once */
	if (!thread)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	thread->routine = routine;
	thread->parameter = parameter;
	thread->references = 2;
	if (!port_wait_init(&thread->lock, &thread->finished_changed))
	{
		free(thread);
		return NULL;
	}
	handle = port_handle_new(PORT_HANDLE_THREAD, thread, port_thread_close);
	if (!handle)
	{
		thread->references = 1;
		port_thread_release(thread);
		return NULL;
	}
	error = pthread_attr_init(&attributes);
	if (!error)
	{
		error = pthread_attr_setstacksize(&attributes, stack_size > PORT_THREAD_MINIMUM_STACK ? stack_size : PORT_THREAD_MINIMUM_STACK);
		if (!error)
			error = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		if (!error)
			error = pthread_create(&worker, &attributes, port_thread_start, thread);
		pthread_attr_destroy(&attributes);
	}
	if (error)
	{
		port_thread_release(thread); /* no worker to release its reference */
		port_handle_close(handle);
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (thread_id)
		*thread_id = 0; /* the game passes NULL; the id is known only inside the thread */
	return handle;
}

/* Check the handle only. The port leaves scheduling to the host. */
PORT_EXPORT(SetThreadPriority, "_SetThreadPriority@8");
void WINAPI port_SetThreadPriority(HANDLE handle, int priority)
{
	(void)priority;
	if (port_handle_hold(handle, PORT_HANDLE_THREAD))
		port_handle_drop(handle);
}

/* ---- mutexes ---- */

/* a mutex its owner may take again (each take needs a release) */
static void port_mutex_close(void *object)
{
	pthread_mutex_destroy((pthread_mutex_t *)object);
	free(object);
}

PORT_EXPORT(CreateMutexA, "_CreateMutexA@12");
HANDLE WINAPI port_CreateMutexA(void *security, BOOL initial_owner, const char *name)
{
	pthread_mutexattr_t attributes;
	int error;
	HANDLE handle;
	pthread_mutex_t *mutex = (pthread_mutex_t *)malloc(sizeof(*mutex));
	(void)security;
	(void)name; /* the game passes NULL: no named mutexes */
	if (!mutex)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	error = pthread_mutexattr_init(&attributes);
	if (!error)
	{
		error = pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
		if (!error)
			error = pthread_mutex_init(mutex, &attributes);
		pthread_mutexattr_destroy(&attributes);
	}
	if (error)
	{
		free(mutex);
		port_set_error(PORT_ERROR_HOST(error));
		return NULL;
	}
	handle = port_handle_new(PORT_HANDLE_MUTEX, mutex, port_mutex_close);
	if (!handle)
	{
		port_mutex_close(mutex);
		return NULL;
	}
	if (initial_owner)
		pthread_mutex_lock(mutex);
	return handle;
}

PORT_EXPORT(ReleaseMutex, "_ReleaseMutex@4");
void WINAPI port_ReleaseMutex(HANDLE handle)
{
	pthread_mutex_t *mutex = (pthread_mutex_t *)port_handle_hold(handle, PORT_HANDLE_MUTEX);
	if (mutex)
	{
		int error = pthread_mutex_unlock(mutex);
		if (error)
			port_set_error(PORT_ERROR_HOST(error));
		port_handle_drop(handle);
	}
}

/* ---- semaphores ---- */

struct port_semaphore
{
	pthread_mutex_t lock;
	pthread_cond_t count_changed;
	LONG count;
	LONG maximum;
};

static void port_semaphore_close(void *object)
{
	struct port_semaphore *semaphore = (struct port_semaphore *)object;
	pthread_mutex_destroy(&semaphore->lock);
	pthread_cond_destroy(&semaphore->count_changed);
	free(semaphore);
}

PORT_EXPORT(CreateSemaphoreA, "_CreateSemaphoreA@16");
HANDLE WINAPI port_CreateSemaphoreA(void *security, LONG initial_count, LONG maximum_count, const char *name)
{
	HANDLE handle;
	struct port_semaphore *semaphore;
	(void)security;
	(void)name;
	if (maximum_count <= 0 || initial_count < 0 || initial_count > maximum_count)
	{
		port_set_error(PORT_ERROR_INVALID_PARAMETER);
		return NULL;
	}
	semaphore = (struct port_semaphore *)calloc(1, sizeof(*semaphore));
	if (!semaphore)
	{
		port_set_error(PORT_ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (!port_wait_init(&semaphore->lock, &semaphore->count_changed))
	{
		free(semaphore);
		return NULL;
	}
	semaphore->count = initial_count;
	semaphore->maximum = maximum_count;
	handle = port_handle_new(PORT_HANDLE_SEMAPHORE, semaphore, port_semaphore_close);
	if (!handle)
		port_semaphore_close(semaphore);
	return handle;
}

/* adds to the count; a release past the maximum changes nothing (the
   game's count never exceeds its 150 tasks) */
PORT_EXPORT(ReleaseSemaphore, "_ReleaseSemaphore@12");
void WINAPI port_ReleaseSemaphore(HANDLE handle, LONG release_count, LONG *previous_count)
{
	struct port_semaphore *semaphore = (struct port_semaphore *)port_handle_hold(handle, PORT_HANDLE_SEMAPHORE);
	if (!semaphore)
		return;
	pthread_mutex_lock(&semaphore->lock);
	if (previous_count)
		*previous_count = semaphore->count;
	if (release_count <= 0 || release_count > semaphore->maximum - semaphore->count)
	{
		port_set_error(release_count <= 0 ? PORT_ERROR_INVALID_PARAMETER : PORT_ERROR_TOO_MANY_POSTS);
	}
	else
	{
		semaphore->count += release_count;
		pthread_cond_broadcast(&semaphore->count_changed);
	}
	pthread_mutex_unlock(&semaphore->lock);
	port_handle_drop(handle);
}

/* ---- waits ---- */

/* one wait for CHANGED, until DEADLINE (NULL: as long as it takes); 1 when
   the time is up */
static int port_wait_late(pthread_cond_t *changed, pthread_mutex_t *lock, const struct timespec *deadline)
{
	if (deadline)
		return pthread_cond_clockwait(changed, lock, CLOCK_MONOTONIC, deadline) != 0;
	pthread_cond_wait(changed, lock);
	return 0;
}

/* One loading screen, one worker. Check the flag under the lock so that
   the end of a piece cannot pass between the check and the wait. */
static pthread_mutex_t port_copy_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_copy_changed = PTHREAD_COND_INITIALIZER;

void port_copy_wait(const volatile unsigned char *done, unsigned int milliseconds)
{
	struct timespec until = port_monotonic_deadline(milliseconds);
	pthread_mutex_lock(&port_copy_lock);
	if (!__atomic_load_n(done, __ATOMIC_ACQUIRE))
		port_wait_late(&port_copy_changed, &port_copy_lock, &until);
	pthread_mutex_unlock(&port_copy_lock);
}

void port_copy_finished(void)
{
	pthread_mutex_lock(&port_copy_lock);
	pthread_cond_signal(&port_copy_changed);
	pthread_mutex_unlock(&port_copy_lock);
}

/* takes one of the semaphore's count */
static void port_wait_semaphore(struct port_semaphore *semaphore, const struct timespec *deadline)
{
	int late = 0;
	pthread_mutex_lock(&semaphore->lock);
	while (semaphore->count == 0 && !late)
		late = port_wait_late(&semaphore->count_changed, &semaphore->lock, deadline);
	if (semaphore->count > 0)
		semaphore->count--;
	pthread_mutex_unlock(&semaphore->lock);
}

/* until the thread has ended */
static void port_wait_thread(struct port_thread *thread, const struct timespec *deadline)
{
	int late = 0;
	pthread_mutex_lock(&thread->lock);
	while (!thread->finished && !late)
		late = port_wait_late(&thread->finished_changed, &thread->lock, deadline);
	pthread_mutex_unlock(&thread->lock);
}

/* waits for a mutex (taking it), a semaphore (taking one count) or a
   thread (until it ends); the game always passes INFINITE and reads no
   result, but a finite wait gives up at its deadline. The object is held
   for the wait, so a close by another thread meanwhile leaves the wait as
   it is (the console's kernel keeps a waited-on object too) */
PORT_EXPORT(WaitForSingleObject, "_WaitForSingleObject@8");
void WINAPI port_WaitForSingleObject(HANDLE handle, DWORD milliseconds)
{
	struct timespec until;
	const struct timespec *deadline = NULL;
	enum port_handle_kind kind;
	void *object = port_handle_hold_any(handle, &kind);
	if (milliseconds != INFINITE)
	{
		until = port_monotonic_deadline(milliseconds);
		deadline = &until;
	}
	if (kind == PORT_HANDLE_MUTEX && deadline)
		pthread_mutex_clocklock((pthread_mutex_t *)object, CLOCK_MONOTONIC, deadline);
	else if (kind == PORT_HANDLE_MUTEX)
		pthread_mutex_lock((pthread_mutex_t *)object);
	else if (kind == PORT_HANDLE_SEMAPHORE)
		port_wait_semaphore((struct port_semaphore *)object, deadline);
	else if (kind == PORT_HANDLE_THREAD)
		port_wait_thread((struct port_thread *)object, deadline);
	else
		port_set_error(PORT_ERROR_INVALID_HANDLE);
	if (kind != PORT_HANDLE_FREE)
		port_handle_drop(handle);
}
