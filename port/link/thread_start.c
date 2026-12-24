/* port/link/thread_start.c: an alternate signal stack for every thread
   started in port/link.py's Linux images: the port's own code's threads,
   and the threads a host library starts inside itself.

   The kernel puts a signal's frame on the stack of the thread that
   faulted; when that stack is used up it cannot, and the process ends by
   SIGSEGV with no handler run and nothing written. The port runtime's
   port_host_fault_stack (port/runtime/host_faults.h) gives the calling
   thread an alternate stack of the runtime's, so a stack overflow there is
   reported in one line before the fault goes on to the run image's own
   report. The runtime calls it for the main thread and for each thread it
   starts itself; the port's other folders start threads of their own with
   pthread_create (the graphics device's, the sound output's, the online
   folder's), and the host code is asked to call it first in each.

   The port's own threads. This file does that for all of them
   at once, in the link: port/link.py links its Linux images with the
   linker's wrap of pthread_create when this file's object is in the link,
   so every call of it in the port's objects (and the game's, should one
   call it) comes to __wrap_pthread_create here. The thread is started
   through port_link_thread_begin, which asks for the runtime's alternate
   stack and then runs the routine it was given with its argument; its
   result is the thread's. A second call of port_host_fault_stack (a
   thread that asks for one itself) changes nothing, and
   HALO2_PORT_FAULT_STACK=0 still gives none.

   A host library's threads. A library the image loads (the
   graphics driver, the sound server's client) starts threads inside
   itself, and its calls are not the link's to wrap. They are the dynamic
   loader's to place, though: this file also defines pthread_create
   itself, and an image's own definition of a name comes before every
   library's when the loader looks a library's reference up (port/link.py
   asks the linker to keep the name among the image's exported ones). So a
   library's thread start comes here too and goes through the same
   beginning, counted apart. A thread of a host library runs the port's
   code where the library calls back into it, and the library's own code
   otherwise; either way a stack overflow or fault there is reported
   as on any other thread.

   Both entries start the thread with the C library's own pthread_create,
   found once as the next definition of the name after the image's
   (dlsym's RTLD_NEXT): with the image's own definition in the link, the
   linker's name for "the real one" (__real_pthread_create) would be this
   file's entry again. Should the C library's not be found, no thread is
   started and the call returns EAGAIN.

   When the small record that carries the routine cannot be had, the
   thread is started as asked, with no alternate stack. port_host_fault_stack
   is a weak name here, so an image without the runtime (link_test.py's
   own small links) starts its threads without one.

   The fault signals. A handler runs on a thread only when
   the thread lets the fault's signal in: the kernel ends the process by
   a fault signal the faulting thread blocks, with the default action and
   no handler, alternate stack or not. The host
   Vulkan device starts its threads with a bus error's, an illegal
   instruction's and an arithmetic fault's signals blocked (the bad
   address's is left in), so such a fault there would end the run with
   nothing written.
   The beginning lets the four fault signals in (a bad address, a bus
   error, an illegal instruction, an arithmetic fault) before it runs the
   routine, on every thread it starts; the rest of the mask stays the
   starter's. Letting them in changes nothing else: a fault on a thread
   that blocks its signal never goes on either.

   The threads' table. Each thread the beginning starts is
   written into a table (port_link_thread_rows: its kernel id, whose it
   is, whether the runtime gave it the alternate stack, whether its fault
   signals were let in), and port/link/start.cpp's main writes the main
   thread's row (port_link_thread_main: whether the runtime's constructor
   gave it one). port/link.py reads the table at the time limit beside
   each thread's own state, so a run says, thread by thread, whose each
   one is, which have the stack and which block a fault signal; a thread
   with no row was started past the image's thread start: the C
   library's own threads (its timers', its asynchronous input and
   output's), which come from inside the C library by its inner name.
   Those cannot be given a stack from here without a stand-in for the
   calls that start them: the only way into another thread is a signal,
   and the C library starts its lasting threads with every signal blocked
   (measured: its timer's and its input and output's helpers), so no
   handler could run on them either. The table holds the first
   PORT_LINK_THREAD_ROWS threads; port_link_thread_rows_taken counts
   every one.

   The stacks' size. A thread started with no attributes gets 2 MB of
   stack here. The C library would give it the limit of the terminal the game was started
   from, 8 MB on most systems, all of it taken from the 4 GB of addresses
   a 32-bit program has, and the software graphics driver starts a thread
   for each processor. Measured in six running games: 21 to 24 such
   threads, none of which had used more than 64 KB. A thread whose
   attributes are given keeps what they say.

   Only for a Linux host: the port's Windows start-up keeps room for its
   crash report on each thread the host layer starts
   (port/runtime/windows/start.c), so on Windows this file is empty and
   link.py adds no wrap there. */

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

#pragma weak port_host_fault_stack

typedef int (*port_link_create)(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument);

struct port_link_thread_start
{
	void *(*routine)(void *);
	void *argument;
	int library; /* started by a host library, not by the image's code */
};

/* the threads started here, and how many of them the runtime gave an
   alternate stack: those the image's code started, and those a host
   library started inside itself (read by port/link.py's runs and
   link_test.py's check) */
volatile unsigned long port_link_threads_started, port_link_threads_given;
volatile unsigned long port_link_library_threads_started, port_link_library_threads_given;

/* the threads' table: a row a thread, written once at its beginning (its
   kernel id last, so a reader takes a row with an id as whole); read by
   port/link.py (THREAD_TABLE), which takes the row count from the
   table's size */
#define PORT_LINK_THREAD_ROWS 4096
enum
{
	PORT_LINK_THREAD_PORT = 1,    /* started by the image's code */
	PORT_LINK_THREAD_LIBRARY = 2, /* started by a host library inside itself */
	PORT_LINK_THREAD_MAIN = 4,    /* the main thread (start.cpp's main) */
	PORT_LINK_THREAD_GIVEN = 8,   /* has the runtime's alternate stack */
	PORT_LINK_THREAD_OPENED = 16, /* a fault signal was blocked, and let in */
	PORT_LINK_THREAD_BLOCKED = 32 /* then 32 << i for each fault signal i of
	                                 port_link_thread_faults it was started with blocked */
};
struct port_link_thread_row
{
	volatile int thread;
	volatile unsigned int what;
};
struct port_link_thread_row port_link_thread_rows[PORT_LINK_THREAD_ROWS];
volatile unsigned long port_link_thread_rows_taken;

static void port_link_thread_write(unsigned int what)
{
	unsigned long row = __sync_fetch_and_add(&port_link_thread_rows_taken, 1);
	if (row < PORT_LINK_THREAD_ROWS)
	{
		port_link_thread_rows[row].what = what;
		__sync_synchronize();
		port_link_thread_rows[row].thread = (int)syscall(SYS_gettid);
	}
}

/* the fault signals: a bad address, a bus error, an illegal instruction,
   an arithmetic fault */
static const int port_link_thread_faults[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };

/* the fault signals let in on the calling thread: the row's bits for
   those of them that were blocked (PORT_LINK_THREAD_OPENED and a
   PORT_LINK_THREAD_BLOCKED bit each), 0 when none was */
static unsigned int port_link_thread_open_faults(void)
{
	sigset_t wanted, before;
	unsigned int i, blocked = 0;
	sigemptyset(&wanted);
	for (i = 0; i < 4; i++)
		sigaddset(&wanted, port_link_thread_faults[i]);
	if (pthread_sigmask(SIG_UNBLOCK, &wanted, &before) != 0)
		return 0;
	for (i = 0; i < 4; i++)
		if (sigismember(&before, port_link_thread_faults[i]) == 1)
			blocked |= PORT_LINK_THREAD_BLOCKED << i;
	return blocked ? blocked | PORT_LINK_THREAD_OPENED : 0;
}

/* the main thread's row, from port/link/start.cpp's main (after the static
   constructors, the runtime's among them, have run): whether it has an
   alternate stack. Its mask is left as the process started with it. */
void port_link_thread_main(void)
{
	stack_t now;
	int given = sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE);
	port_link_thread_write(PORT_LINK_THREAD_MAIN | (given ? PORT_LINK_THREAD_GIVEN : 0));
}

/* the C library's own pthread_create: the next definition after the image's */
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
int port_low_thread(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);

int port_link_real_thread(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	port_link_create real = port_link_real_create();
	return real ? real(thread, attributes, routine, argument) : EAGAIN;
}
#endif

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
	/* 2 MB for a thread that names no size (above); one more round through
	   here, now with attributes */
	if (!attributes && pthread_attr_init(&kept) == 0)
	{
		pthread_attr_setstacksize(&kept, 2u << 20);
		result = port_link_thread_create(library, thread, &kept, routine, argument);
		pthread_attr_destroy(&kept);
		return result;
	}
	start = malloc(sizeof(*start));
	if (!start)
		return real(thread, attributes, routine, argument);
	start->routine = routine;
	start->argument = argument;
	start->library = library;
	result = real(thread, attributes, port_link_thread_begin, start);
	if (result != 0)
		free(start);
	return result;
}

/* the port's own code's calls, by the linker's wrap */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *),
	void *argument)
{
	return port_link_thread_create(0, thread, attributes, routine, argument);
}

/* the first and last addresses of the image's code, as the linker names
   them (weak: a linker that gives neither leaves both null) */
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

/* a host library's calls, by the dynamic loader's lookup. A call from the
   image's own code (a link without the wrap) is told by where it returns
   to, and counted with the port's own. */
int pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*routine)(void *), void *argument)
{
	char *caller = (char *)__builtin_return_address(0);
	int own = __executable_start && etext && caller >= __executable_start && caller < etext;
	return port_link_thread_create(!own, thread, attributes, routine, argument);
}

#endif
