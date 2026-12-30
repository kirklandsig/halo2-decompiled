/* port/runtime/clock_threads.c provides the game's clocks, debug output,
   threads, mutexes, semaphores and waits using the host's clock and POSIX
   threads.

   Start with port_GetTickCount for the clock. Follow port_CreateThread
   into port_thread_start to see how a worker runs and signals completion.
   port_WaitForSingleObject selects the wait for each type of handle.
   port_copy_wait and port_copy_finished are the port's own calls. With them
   the loading screen waits for the thread that copies a map
   (include/maps/map_copy_signal.h).

   What the callers rely on:
   - GetTickCount: milliseconds that only move forward and wrap at 32 bits;
     the game keeps differences (main_menu_music.cpp, online_session_search.cpp)
     and next-due times (animation_cache.cpp, unicode_strings.cpp), and seeds
     random numbers with it (transport_random.cpp).
   - physlib_processor_clock.cpp uses QueryPerformanceCounter and
     QueryPerformanceFrequency to measure processor ticks per second.
     The performance counter's starting value cancels out.
   - timing_ticks_to_seconds assumes 733,333,333 processor ticks per second
     (port_time_stamp).
   - async.cpp requests one worker with a 0x4000-byte stack and priority 1.
     Two mutexes protect the task lists. A semaphore counts queued tasks
     (at most 150). The game passes INFINITE to WaitForSingleObject.
   - SwitchToThread yields while the game polls for a task to finish.
     game_waits.c measures these waits.
   - GetCurrentThreadId: saved_game_file_lock.cpp records the thread and
     saved_game_locations.cpp compares it with the current one. */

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
#include "lost_files.h"
#include "monotonic.h"
#include "host_faults.h" /* port_host_fault_stack */

/* null in a test's program without lost_files.c */
#pragma weak port_away_turn

/* ---- the clock ---- */

static uint64_t port_tick_base;
static pthread_once_t port_tick_once = PTHREAD_ONCE_INIT;

static void port_tick_start(void)
{
	port_tick_base = port_monotonic_ns();
}

/* Milliseconds since the first GetTickCount call. The 32-bit count wraps
   after 49.7 days. */
PORT_EXPORT(GetTickCount, "_GetTickCount@0");
DWORD WINAPI port_GetTickCount(void)
{
	pthread_once(&port_tick_once, port_tick_start);
	return (DWORD)((port_monotonic_ns() - port_tick_base) / 1000000u);
}

/* the counter: the host's monotonic clock in nanoseconds (the port's
   choice of rate, given by the frequency) */
#define PORT_COUNTER_FREQUENCY 1000000000LL

int __stdcall port_QueryPerformanceCounter(long long *count)
	PORT_SYMBOL(QueryPerformanceCounter, "_QueryPerformanceCounter@4");
int __stdcall port_QueryPerformanceCounter(long long *count)
{
	*count = (long long)port_monotonic_ns();
	return TRUE;
}

int __stdcall port_QueryPerformanceFrequency(long long *frequency)
	PORT_SYMBOL(QueryPerformanceFrequency, "_QueryPerformanceFrequency@4");
int __stdcall port_QueryPerformanceFrequency(long long *frequency)
{
	*frequency = PORT_COUNTER_FREQUENCY;
	return TRUE;
}

/* Gives the game a processor time stamp from the monotonic clock at 11 ticks per 15 nanoseconds.
   The game converts rdtsc ticks to seconds at the console's rate. A faster host counter shortens
   the texture cache's memory waits (include/rendering/texture_cache_allocation_retry.h). A reset after sleep
   can prolong a wait until the counter catches up with the starting count.

   Scaling whole groups of 15 nanoseconds and the remainder separately keeps the multiplication
   by 11 from overflowing. */
unsigned long long port_time_stamp(void)
{
	const uint64_t ns = port_monotonic_ns();
	return ns / 15 * 11 + ns % 15 * 11 / 15;
}

/* Replace the host count in EDX:EAX with the console count.
   port/compat/msvc.h calls port_time_stamp_in_place immediately after rdtsc.
   The surrounding assembly expects all other registers and flags to survive
   the C call, including ECX and the floating-point and vector registers. */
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
	/* room for the 512 bytes that fxsave writes, at a multiple of 16, which
	   fxsave needs and the C library expects; then an empty float stack */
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

/* the host's thread id: unique among running threads and never 0 */
PORT_EXPORT(GetCurrentThreadId, "_GetCurrentThreadId@0");
#ifdef _WIN32
static void port_debug_text(const char *text) { port_host_error_text(text); }
DWORD WINAPI port_GetCurrentThreadId(void) { return (DWORD)port_host_thread_id(); }
#else
static void port_debug_text(const char *text)
{
	fputs(text, stderr);
	fflush(stderr);
}
DWORD WINAPI port_GetCurrentThreadId(void) { return (DWORD)syscall(SYS_gettid); }
#endif

/* debug output (physlib_debug_writer.cpp passes zero-terminated text): the host's
   standard error (the port's choice) */
void __stdcall port_OutputDebugStringA(char const *text) PORT_SYMBOL(OutputDebugStringA, "_OutputDebugStringA@4");
void __stdcall port_OutputDebugStringA(char const *text)
{
	if (text)
		port_debug_text(text);
}

/* ---- giving up the processor ---- */

/* SwitchToThread: one turn of a loop in which the game waits. port_wait_turn
   yields the processor and measures the game thread's waits once counting
   starts (game_waits.h). While a disk is away, port_away_turn rests a little
   and lets the presenting thread answer window events when due (lost_files.h). */

PORT_EXPORT(SwitchToThread, "_SwitchToThread@0");
void WINAPI port_SwitchToThread(void)
{
	port_wait_turn(__builtin_return_address(0));
	if (port_away_turn)
		port_away_turn();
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

/* ---- what a thread or a semaphore needs to be waited for ---- */

/* Initializes the mutex and condition variable that let callers wait on a thread or semaphore.
   On failure, undoes partial initialization, sets the last error and returns 0. */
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

/* Run the game's routine on the new thread, then mark the thread finished and
   wake whoever waits for it. In the app (PORT_APP), PORT_APP_WORD ends the
   game with a message if the parameter's address does not fit in the game's
   four bytes. */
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
		error = pthread_attr_setstacksize(&attributes,
			stack_size > PORT_THREAD_MINIMUM_STACK ? stack_size : PORT_THREAD_MINIMUM_STACK);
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

/* Destroy the mutex and free its memory. */
static void port_mutex_close(void *object)
{
	pthread_mutex_destroy((pthread_mutex_t *)object);
	free(object);
}

/* Create a mutex and return its handle, or NULL with the last error set. The
   owner may take the mutex more than once. Each take needs a release. */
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

/* Add to the semaphore count and wake waiting threads. With a valid semaphore
   handle, report the previous count if requested, even on a rejected release.
   A nonpositive release or one past the maximum sets an error and leaves
   the count unchanged. */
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

/* Wait once on CHANGED. With a deadline, return 1 if the wait times out
   or reports an error. With a NULL deadline, wait without a time limit
   and return 0. */
static int port_wait_late(pthread_cond_t *changed, pthread_mutex_t *lock, const struct timespec *deadline)
{
	if (deadline)
		return pthread_cond_clockwait(changed, lock, CLOCK_MONOTONIC, deadline) != 0;
	pthread_cond_wait(changed, lock);
	return 0;
}

/* port_copy_wait lets the loading screen wait for a map copy task.
   It returns at once if *done is already set. Otherwise it waits for a
   wake or the next frame's deadline. Setting *done alone does not wake it.
   A wake alone does not mean the task is done, so the caller looks
   at *done itself. async.cpp calls port_copy_finished after each map copy
   task.
   Check the flag under the same lock the worker takes to signal completion,
   so the signal cannot slip between the check and the wait. */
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

/* Wait for a positive semaphore count and subtract one if available.
   A timed wait can end on a timeout or error with the count still zero. */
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

/* Wait for the thread to finish. A timed wait can also end on a timeout
   or error. */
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
