/* Start Linux threads for the port and for libraries such as the graphics
   driver and the sound server's client. When the caller supplies no thread
   attributes, request a 2 MB stack.

   Start at port_link_thread_create. __wrap_pthread_create gives it the port's
   calls and pthread_create gives it the libraries' calls.
   port_link_threads_signal sends a signal to the program's own threads, for
   standstill.c.

   Each thread that runs port_link_thread_begin unblocks its fault signals.
   The runtime tries to give it a separate signal stack so it can report a
   stack overflow. We count these threads and record the first ones in a
   table that port/link.py reads for its reports.

   If we cannot allocate the startup record, the thread runs the caller's
   routine directly. It skips the signal setup, the count and the table.

   On Windows the file is empty: the start-up there does what is needed
   (port/runtime/windows/start.c). */

#ifdef __linux__

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "../runtime/host_faults.h"

/* weak: some of link_test.py's small programs have no runtime, and their threads
   get no stack for signals */
#pragma weak port_host_fault_stack

/* weak too: the small programs draw nothing */
#include "../graphics/graphics_cores.h"
#pragma weak port_cores_before_create
#pragma weak port_cores_after_create

/* What a thread gets with no attributes supplied. The C library would give it the limit of
   the terminal the game was started from, 8 MB on most systems, out of the 4 GB of
   addresses a 32-bit program has; and the software graphics driver starts a thread
   for each processor. Measurements across six game runs show 21 to 24 such
   threads per run, each using at most 64 KB of stack. */
#define PORT_LINK_THREAD_STACK (2u << 20)

typedef int (*port_link_create)(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument);

struct port_link_thread_start
{
	void *(*routine)(void *);
	void *argument;
	int library; /* started by a library, not by the program's own code */
};

/* the threads started here, and how many of them the runtime gave a stack for
   signals: first the program's own, then the libraries' (port/link.py reads them) */
volatile unsigned long port_link_threads_started, port_link_threads_given;
volatile unsigned long port_link_library_threads_started, port_link_library_threads_given;

/* The threads' table: a row for each of the first PORT_LINK_THREAD_ROWS threads,
   written once as the thread begins, its kernel id last, so that a row with an id is
   whole. port/link.py reads it while the program runs (port/linker/run_threads.py,
   THREAD_TABLE). The main thread gets its row from port_link_thread_main.
   A thread has no row if the table was full. Other threads also have no row
   if they start without port_link_thread_begin, or if the C library starts them inside itself, for a
   timer for example, by a name that nothing here can take the place of.
   The C library's timer and asynchronous I/O helpers block every signal, so
   sending them one, for its handler to install an alternate stack, fails too. */
#define PORT_LINK_THREAD_ROWS 4096
enum
{
	PORT_LINK_THREAD_PORT = 1,    /* started by the program's own code */
	PORT_LINK_THREAD_LIBRARY = 2, /* started by a library inside itself */
	PORT_LINK_THREAD_MAIN = 4,    /* the main thread (start.cpp's main) */
	PORT_LINK_THREAD_GIVEN = 8,   /* has an alternate signal stack */
	PORT_LINK_THREAD_OPENED = 16, /* a fault signal was blocked, and let in */
	PORT_LINK_THREAD_BLOCKED = 32 /* and 32 << i: started with fault signal i of
	                                 port_link_thread_faults blocked */
};
struct port_link_thread_row
{
	volatile int thread;
	volatile unsigned int flags;
};
struct port_link_thread_row port_link_thread_rows[PORT_LINK_THREAD_ROWS];
/* Count every attempt to record a thread, even after the table fills. */
volatile unsigned long port_link_thread_rows_taken;

static void port_link_thread_write(unsigned int flags)
{
	unsigned long row = __sync_fetch_and_add(&port_link_thread_rows_taken, 1);
	if (row < PORT_LINK_THREAD_ROWS)
	{
		port_link_thread_rows[row].flags = flags;
		__sync_synchronize();
		port_link_thread_rows[row].thread = (int)syscall(SYS_gettid);
	}
}

/* the fault signals: a bad address, a bus error, an illegal instruction,
   an arithmetic fault */
static const int port_link_thread_faults[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
#define PORT_LINK_THREAD_FAULTS (sizeof(port_link_thread_faults) / sizeof(port_link_thread_faults[0]))

/* Lets the fault signals in on the calling thread. Where a thread blocks the signal
   of its own fault the system ends the program with no handler run, so nothing would
   be reported. On the Vulkan device tested, threads start with SIGBUS, SIGILL
   and SIGFPE blocked and SIGSEGV unblocked.
   Returns the row's bits for those that were: PORT_LINK_THREAD_OPENED and a
   PORT_LINK_THREAD_BLOCKED bit each, or 0. */
static unsigned int port_link_thread_open_faults(void)
{
	sigset_t wanted, before;
	unsigned int i, blocked = 0;
	sigemptyset(&wanted);
	for (i = 0; i < PORT_LINK_THREAD_FAULTS; i++)
		sigaddset(&wanted, port_link_thread_faults[i]);
	if (pthread_sigmask(SIG_UNBLOCK, &wanted, &before) != 0)
		return 0;
	for (i = 0; i < PORT_LINK_THREAD_FAULTS; i++)
		if (sigismember(&before, port_link_thread_faults[i]) == 1)
			blocked |= PORT_LINK_THREAD_BLOCKED << i;
	return blocked ? blocked | PORT_LINK_THREAD_OPENED : 0;
}

/* Record the main thread and whether it has an alternate signal stack.
   The main function in start.cpp calls this after the runtime's constructor
   runs. The runtime can keep a stack that is already in place.
   Leave the thread's blocked signals unchanged. */
void port_link_thread_main(void)
{
	stack_t now;
	int given = sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE);
	port_link_thread_write(PORT_LINK_THREAD_MAIN | (given ? PORT_LINK_THREAD_GIVEN : 0));
}

/* Sends a signal to the main thread and the program's own threads recorded in the table.
   Skips the caller and any thread without a row.
   Leaves library threads alone because they may take an interrupted system call for a failure. */
void port_link_threads_signal(int signal_number);
void port_link_threads_signal(int signal_number)
{
	const int process = (int)getpid(), self = (int)syscall(SYS_gettid);
	unsigned long row;
	for (row = 0; row < PORT_LINK_THREAD_ROWS && row < port_link_thread_rows_taken; row++)
	{
		const int thread = port_link_thread_rows[row].thread;
		/* (one that has ended is not there to take it) */
		if (thread && thread != self && !(port_link_thread_rows[row].flags & PORT_LINK_THREAD_LIBRARY))
			syscall(SYS_tgkill, process, thread, signal_number);
	}
}

/* The C library's own pthread_create: the next one after the program's, or NULL. The
   linker's name for it, __real_pthread_create, would be the one at the end of this
   file. */
static port_link_create port_link_real_create(void)
{
	static port_link_create volatile found;
	port_link_create real = found;
	if (!real)
	{
		real = (port_link_create)dlsym(RTLD_NEXT, "pthread_create");
		found = real;
	}
	return real;
}

#ifdef PORT_LOW_LINK
/* On 64-bit ARM, port_low_thread in port/compat/not_x86/low_memory.c
   gives the thread a stack below 4 GB. It then calls port_link_real_thread
   to start the thread through the C library's pthread_create. */
int port_low_thread(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

int port_link_real_thread(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	port_link_create real = port_link_real_create();
	return real ? real(thread, attributes, routine, argument) : EAGAIN;
}
#endif

/* what a thread started here runs first; frees data, then calls the routine it was
   started for, whose result is the thread's */
static void *port_link_thread_begin(void *data)
{
	struct port_link_thread_start start = *(struct port_link_thread_start *)data;
	unsigned int opened;
	int given = 0;
	free(data);
	opened = port_link_thread_open_faults();
	__sync_add_and_fetch(start.library ? &port_link_library_threads_started : &port_link_threads_started, 1);
	if (port_host_fault_stack && port_host_fault_stack())
	{
		given = 1;
		__sync_add_and_fetch(start.library ? &port_link_library_threads_given : &port_link_threads_given, 1);
	}
	port_link_thread_write((start.library ? PORT_LINK_THREAD_LIBRARY : PORT_LINK_THREAD_PORT) |
		(given ? PORT_LINK_THREAD_GIVEN : 0) | opened);
	return start.routine(start.argument);
}

/* Start a thread and return pthread_create's error code or zero on success.
   A nonzero library means a host library requests the thread.
   The thread runs port_link_thread_begin first unless the startup record
   cannot be allocated. In that case it runs the caller's routine directly. */
static int port_link_thread_create(int library, pthread_t *thread, const pthread_attr_t *attributes,
	void *(*routine)(void *), void *argument)
{
#ifdef PORT_LOW_LINK
	port_link_create real = port_low_thread;
#else
	port_link_create real = port_link_real_create();
#endif
	struct port_link_thread_start *start;
	pthread_attr_t kept;
	int result;
	if (!real)
		return EAGAIN;
	/* no attributes supplied: the same once more, with attributes that name a size */
	if (!attributes && pthread_attr_init(&kept) == 0)
	{
		pthread_attr_setstacksize(&kept, PORT_LINK_THREAD_STACK);
		result = port_link_thread_create(library, thread, &kept, routine, argument);
		pthread_attr_destroy(&kept);
		return result;
	}
	start = malloc(sizeof(*start));
	/* (without memory for a record the thread starts as it was asked for) */
	if (start)
	{
		start->routine = routine;
		start->argument = argument;
		start->library = library;
		routine = port_link_thread_begin;
		argument = start;
	}
	/* A new thread gets the cores of the one that starts it, and only two threads of the game may be held to the fast ones. */
	int const restore = port_cores_before_create && port_cores_before_create();
	result = real(thread, attributes, routine, argument);
	if (restore)
		port_cores_after_create(restore);
	if (result != 0)
		free(start);
	return result;
}

/* Starts a thread for the port's own code. port/link.py uses the linker's --wrap
   to send the port's calls of pthread_create here. */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	return port_link_thread_create(0, thread, attributes, routine, argument);
}

/* the start of the executable and the address past its code, as the linker names them
   (weak: null with a linker that does not) */
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

/* Starts threads for host libraries. port/link.py exports this name so the dynamic
   loader finds it in the program first. Without --wrap the program's own calls come
   here too, and the return address tells them apart. */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	char *caller = (char *)__builtin_return_address(0);
	int own = __executable_start && etext && caller >= __executable_start && caller < etext;
	return port_link_thread_create(!own, thread, attributes, routine, argument);
}

#endif
