/* port/checks/races_linux.h: what races.c has of Linux: memory, the log, a value for each thread, and the C library's calls
   where threads meet. What each function that races.c asks for has to do is said in races.c, under "what the system's own file
   has for this one".

   Begin with races_thread_create, by which the program's threads start, and with RACES_OVER, which makes the other calls
   where threads meet. The calls that hand out memory, take it back or read a file are caught in another way, by the
   linker: see RACES_HOST.

   A library that a program loads, such as a test's stand-in for one of the host's, may have the race detector in it as well.
   It uses the program's: run.py has the linker offer these functions to libraries, and the system takes the first of a
   name. */

#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <malloc.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>

#define RACES_KEPT_AS "kept as "

static __thread struct races_thread *races_thread_self;
static __thread const uint32_t *races_parent_clock;
static __thread void (*races_once_function)(void);
static __thread pthread_once_t *races_once_at;
static int races_log = 2;
static char races_kept_line[512] = RACES_KEPT_AS;	/* followed by the name that the program gets beside its log */
static char *const races_kept = races_kept_line + sizeof(RACES_KEPT_AS) - 1;
static size_t races_kept_size;	/* of the line, with its end; 0 without a log */

extern char etext[] __attribute__((weak));	/* the end of the program's code (a library does not ask for it) */

RACES_INLINE struct races_thread *races_self(void)
{
	return races_thread_self;
}

static RACES_OWN void races_set_self(struct races_thread *self)
{
	races_thread_self = self;
}

static RACES_OWN const uint32_t *races_parent(void)
{
	return races_parent_clock;
}

RACES_INLINE int races_is_program(uintptr_t place)
{
	return place >= (uintptr_t)races_first_byte && place < (uintptr_t)etext;
}

static RACES_OWN void *races_get_memory(size_t size)
{
	void *memory = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return memory == MAP_FAILED ? NULL : memory;
}

static RACES_OWN void races_free_memory(void *memory, size_t size)
{
	munmap(memory, size);
}

static RACES_OWN void races_yield(void)
{
	sched_yield();
}

static RACES_OWN size_t races_stack(uintptr_t *low)
{
	pthread_attr_t attributes;
	void *start = NULL;
	size_t size = 0;
	if (pthread_getattr_np(pthread_self(), &attributes))
		return 0;
	if (pthread_attr_getstack(&attributes, &start, &size))
		size = 0;
	pthread_attr_destroy(&attributes);
	*low = (uintptr_t)start;
	return size;
}

static RACES_OWN void races_end_program(void)
{
	_exit(3);
}

static RACES_OWN void races_write(const char *line, size_t size)
{
	write(races_log, line, size);
}

static RACES_OWN void races_open_log(void)
{
	const char *log = getenv("RACES_LOG");
	char path[512], program[512];
	int size;
	if (log && *log)
	{
		const size_t room = sizeof(races_kept_line) - (races_kept - races_kept_line);
		snprintf(path, sizeof(path), "%s.%ld", log, (long)getpid());
		size = snprintf(races_kept, room, "%s-program.%ld", log, (long)getpid());
		if (size < (int)room)
			races_kept_size = races_kept - races_kept_line + size + 1;
		races_log = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
	}
	size = readlink("/proc/self/exe", path, sizeof(path) - 1);
	size = snprintf(program, sizeof(program), "races of %.*s\n", size > 0 ? size : 0, path);
	races_write(program, size);
}

/* Gives the program a second name beside its log, for the names of the places: a test may build its next program under the
   first one before anybody reads the reports. */
static RACES_OWN __attribute__((noinline)) void races_keep_program(void)
{
	static int kept;
	if (!races_kept_size || __atomic_exchange_n(&kept, 1, __ATOMIC_RELAXED))
		return;
	unlink(races_kept);
	if (!linkat(AT_FDCWD, "/proc/self/exe", AT_FDCWD, races_kept, AT_SYMLINK_FOLLOW))
	{
		races_kept_line[races_kept_size - 1] = '\n';
		races_write(races_kept_line, races_kept_size);
	}
}

/* ---- the C library's calls where threads meet ---- */

/* pthread_create and the functions that RACES_OVER makes have the library's own names, and the system finds the program's
   before the library's. So a thread is followed too in a library that the program loads, and behind a function of a test's
   own that the linker puts in front of such a call. In the game even driver threads get a number at port_link_thread_begin.
   Mesa's software driver starts two per processor. */

/* Begins the function that the linker puts in front of the host's call "name" (its option --wrap). The function is
   __wrap_NAME, and the host's own is __real_NAME. run.py reads the names from the lines that begin with this macro. */
#define RACES_HOST(result, name, parameters) result __real_##name parameters; RACES_OWN result __wrap_##name parameters

typedef int (*races_create)(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
struct races_start { void *(*routine)(void *); void *argument; uint32_t clock[RACES_THREADS]; };

/* The calling thread is over: who waits for its end hears of all that it did, and its number is free. */
static RACES_OWN void races_thread_over(void)
{
	if (races_self())
	{
		RACES_GIVE(pthread_self());
		races_leave();
	}
}

static pthread_key_t races_rounds_key;

/* The C library calls this as a thread ends, once in each round.

   After a thread's own function the library calls one for each value that the thread has kept (pthread_setspecific), and the
   port's runtime has such a function. Until those are through the thread keeps its number: another that began meanwhile would
   get the same one, and what the two know would be mixed up. The library makes several rounds as long as there are values,
   so this function puts its own back, counted down, and frees the number in the last round. */
static RACES_OWN void races_round(void *left)
{
	if ((uintptr_t)left <= 1 || pthread_setspecific(races_rounds_key, (void *)((uintptr_t)left - 1)))
		races_thread_over();
}

/* Has races_round called at the calling thread's end. Returns 0 where the system does not do that. */
static RACES_OWN int races_counts_rounds(void)
{
	static int state;	/* 1: the key is there, -1: the system gave none */
	races_lock();
	if (!state)
		state = pthread_key_create(&races_rounds_key, races_round) ? -1 : 1;
	races_unlock();
	return state > 0 && !pthread_setspecific(races_rounds_key, (void *)PTHREAD_DESTRUCTOR_ITERATIONS);
}

static RACES_OWN void *races_thread_begin(void *data)
{
	struct races_start start = *(struct races_start *)data;
	const int counts_rounds = races_counts_rounds();
	void *result;
	free(data);
	races_parent_clock = start.clock;
	result = start.routine(start.argument);
	if (!counts_rounds)
		races_thread_over();
	return result;
}

/* The port starts its threads by a pthread_create of its own (port/link/thread_start.c), which asks the system for the C
   library's: it gets races_thread_create. A program without that file has the weak one below. (A test may have a function in
   the place of dlsym itself.) */
#pragma weak __wrap_dlsym
static int races_thread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
RACES_HOST(void *, dlsym, (void *handle, const char *name))
{
	return strcmp(name, "pthread_create") ? __real_dlsym(handle, name) : (void *)races_thread_create;
}

RACES_OWN __attribute__((weak)) int pthread_create(pthread_t *thread, const pthread_attr_t *attributes,
	void *(*routine)(void *), void *argument)
{
	return races_thread_create(thread, attributes, routine, argument);
}

static RACES_OWN int races_thread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	races_create real = (races_create)__real_dlsym(RTLD_NEXT, "pthread_create");
	struct races_thread *self = races_me();
	struct races_start *start = malloc(sizeof(*start));
	int result;
	start->routine = routine;
	start->argument = argument;
	races_give_start(self, start->clock);
	result = real(thread, attributes, races_thread_begin, start);
	if (result)
		free(start);
	return result;
}

/* Makes the function that stands in front of one of the library's other calls, under the same name. followed: what it
   does for
   a thread that is followed, where "call" is the library's own. A thread that has no number yet and calls from
   outside the
   program's code goes straight to the library's. */
#define RACES_OVER(name, parameters, arguments, followed) \
	typedef int (*races_##name) parameters; \
	RACES_OWN int name parameters \
	{ \
		static races_##name volatile found; \
		races_##name call = found; \
		if (!call) \
			found = call = (races_##name)__real_dlsym(RTLD_NEXT, #name); \
		if (!races_self() && !races_is_program(RACES_PC)) \
			return call arguments; \
		followed \
	}
#define RACES_TAKEN(arguments, at) { int result = call arguments; if (!result) RACES_TAKE(at); return result; }
#define RACES_WAITED(arguments, at) { int result; RACES_GIVE(at); result = call arguments; RACES_TAKE(at); return result; }

RACES_OVER(pthread_join, (pthread_t thread, void **answer), (thread, answer),
	RACES_TAKEN((thread, answer), thread))
RACES_OVER(pthread_mutex_lock, (pthread_mutex_t *mutex), (mutex),
	RACES_TAKEN((mutex), mutex))
RACES_OVER(pthread_mutex_trylock, (pthread_mutex_t *mutex), (mutex),
	RACES_TAKEN((mutex), mutex))
RACES_OVER(pthread_mutex_unlock, (pthread_mutex_t *mutex), (mutex),
	{ RACES_GIVE(mutex); return call(mutex); })
RACES_OVER(pthread_cond_wait, (pthread_cond_t *condition, pthread_mutex_t *mutex), (condition, mutex),
	RACES_WAITED((condition, mutex), mutex))
RACES_OVER(pthread_barrier_wait, (pthread_barrier_t *barrier), (barrier),
	RACES_WAITED((barrier), barrier))

/* A wait with an end has two names in the C library: the one that ends in 64 is for a program with times of 64 bits, as the
   port is, and the other for one with times of 32, as some of its tests are. (races.c takes _TIME_BITS out, which would make one name
   of the two.) */
#define RACES_OVER_BOTH(name, parameters, arguments, followed) \
	RACES_OVER(name, parameters, arguments, followed) \
	RACES_OVER(__##name##64, parameters, arguments, followed)
RACES_OVER_BOTH(pthread_mutex_timedlock, (pthread_mutex_t *mutex, const struct timespec *until), (mutex, until),
	RACES_TAKEN((mutex, until), mutex))
RACES_OVER_BOTH(pthread_mutex_clocklock, (pthread_mutex_t *mutex, clockid_t clock, const struct timespec *until),
	(mutex, clock, until), RACES_TAKEN((mutex, clock, until), mutex))
RACES_OVER_BOTH(pthread_cond_timedwait, (pthread_cond_t *condition, pthread_mutex_t *mutex, const struct timespec *until),
	(condition, mutex, until), RACES_WAITED((condition, mutex, until), mutex))
RACES_OVER_BOTH(pthread_cond_clockwait, (pthread_cond_t *condition, pthread_mutex_t *mutex, clockid_t clock,
	const struct timespec *until), (condition, mutex, clock, until), RACES_WAITED((condition, mutex, clock, until), mutex))

/* Stands in for the function that the program gives to pthread_once: calls it, and then gives what the thread knows to
   those that find it done. pthread_once hands nothing on to its function, so this one finds the program's function and the
   place of the pthread_once_t in two variables of the thread, races_once_function and races_once_at. */
static RACES_OWN void races_once(void)
{
	pthread_once_t *at = races_once_at;
	races_once_function();
	RACES_GIVE(at);
}
RACES_OVER(pthread_once, (pthread_once_t *once, void (*function)(void)), (once, function),
	{
		int result;
		void (*outer)(void) = races_once_function;
		pthread_once_t *outer_at = races_once_at;
		races_once_function = function;
		races_once_at = once;
		result = call(once, races_once);
		races_once_function = outer;
		races_once_at = outer_at;
		RACES_TAKE(once);
		return result;
	})

/* ---- memory (the linker puts these in front of the host's calls: run.py reads their names from the lines of this file that
   begin with RACES_HOST) ---- */

/* Returns the memory that the host's call hands out, with the marks on it cleared (races_forget). RACES_OVER_AND_DONE
   clears
   those on a block that is about to go back: a library that the program loads, whose own calls do not come here, may
   get it
   next and hand it to the program. */
#define RACES_FRESH(call, size) \
	{ \
		void *result = call; \
		if (result && result != MAP_FAILED) \
			races_forget((uintptr_t)result, size); \
		return result; \
	}
#define RACES_OVER_AND_DONE(block) races_forget((uintptr_t)(block), malloc_usable_size(block))
/* what is read from a file is written by the thread that asks */
#define RACES_READ(call, to) \
	{ \
		ssize_t result = call; \
		if (result > 0) \
			RACES_LOOK(to, result, RACES_WRITES); \
		return result; \
	}
RACES_HOST(void *, malloc, (size_t size))
	RACES_FRESH(__real_malloc(size), size)
RACES_HOST(void *, calloc, (size_t count, size_t size))
	RACES_FRESH(__real_calloc(count, size), count * size)
RACES_HOST(void *, realloc, (void *block, size_t size))
{
	RACES_OVER_AND_DONE(block);
	RACES_FRESH(__real_realloc(block, size), size)
}
RACES_HOST(void, free, (void *block))
{
	RACES_OVER_AND_DONE(block);
	__real_free(block);
}
RACES_HOST(void *, mmap, (void *at, size_t size, int protection, int flags, int file, off_t offset))
	RACES_FRESH(__real_mmap(at, size, protection, flags, file, offset), size)
RACES_HOST(void *, mmap64, (void *at, size_t size, int protection, int flags, int file, off64_t offset))
	RACES_FRESH(__real_mmap64(at, size, protection, flags, file, offset), size)
RACES_HOST(ssize_t, read, (int file, void *to, size_t size))
	RACES_READ(__real_read(file, to, size), to)
RACES_HOST(ssize_t, pread64, (int file, void *to, size_t size, off64_t offset))
	RACES_READ(__real_pread64(file, to, size, offset), to)
