/* port/link/time_limit.c: the end of a run at port/link.py's time limit,
   and at a signal from outside (Ctrl+C, a termination request, a hang-up).

   At its time limit link.py reads the run's threads and then sends it a
   signal (link.py's TIME_SIGNAL). The stand-ins' handler (link.py's
   generated stand-ins.s) writes where the main thread was, as it does for
   a fault, and then calls port_link_time_end below. If that returns
   nonzero the handler returns and the run goes on until a thread of this
   file's has ended it through exit, the way the port's start-up already
   ends a run: the C library runs the exit-time functions registered after
   main started, the port's own (the sound device's output, which drains
   and closes; the runtime's stop of the gamepad's motors; the push buffer
   recorder), and then port/link/start.cpp's end of a run, which writes
   out the C library's streams and ends the process with the status
   before the game's static destructors, registered earlier, can run. The
   status is PORT_LINK_TIME_STATUS, the one the port's Windows start-up
   gives its own time limit.

   exit is not a call a signal handler may make: the signal stops the main
   thread wherever it is, maybe inside the C library's allocator or
   holding a lock an exit-time function takes. So port/link/start.cpp's
   main starts a thread here (port_link_time_ready, after it has
   registered its end of a run) that waits on a pipe; the handler writes
   one byte to the pipe (a write is safe in a handler) and returns, the
   main thread goes on where it was, and the thread calls exit. The game's
   threads keep running while the exit-time functions run, as they do when
   a thread of the game's calls exit (the dashboard launch).

   The handler ends the process at once, with no exit-time function, when port_link_time_end returns 0: before main has
   started the thread (a time limit during the static constructors), when
   the thread could not be started, or for a second time signal. link.py
   kills a run that has not ended a few seconds after its signal (an
   exit-time function that does not finish) and says so.

   The signals that end a run from outside: the terminal's interrupt (Ctrl+C), a termination request and the
   terminal's hang-up end a process by the system's default action, at
   once, with no exit-time function, which would skip the sound device's
   close, the frame writer's last frame, the Vulkan backend's stop and the
   recorder's file. Once main has started the thread,
   port_link_time_ready gives each of the three whose action is still the
   default this file's handler, which ends the run the same way: it
   writes the signal's number to the pipe, and the thread calls exit. The
   handler first sets the action of each of them back to the default, so
   a second signal ends the process at once (as a second Ctrl+C does in
   the port's Windows start-up), and so does a signal after the time
   limit has asked the run's end, or one the thread cannot be told of.
   Once the exit-time functions have run, port/link/start.cpp's end of a
   run calls port_link_signal_end, which ends the process by the same
   signal, its action the default, so whoever started the run sees what
   a program without this file shows (a shell's 130 after Ctrl+C). A signal whose action is
   not the default when main starts is left as it is: one a handler
   already takes (in the run image the stand-ins' handler takes the
   termination request, which is link.py's TIME_SIGNAL), and one ignored
   (port/link.py starts its runs with the interrupt ignored and ends them
   itself at Ctrl+C; a run started in the background without job
   control, or under nohup, ignores the interrupt or the hang-up). The
   port's own interrupt (port_host_interrupt, port/runtime/sse_fixup.c,
   which the window's close calls) sends the interrupt signal to its own
   process and runs a handler the program has set, so with this file the
   close ends the run through exit too.

   One thread ends the run. The threads that can call exit are
   this file's, the game's (the dashboard launch) and the main thread (a
   return from the game's main), and more than one may at once: a time
   limit or a Ctrl+C while the run already ends by itself, or the game's
   dashboard launch while this file's thread ends it. The C library hands
   each such caller the next exit-time function of the one list: the second
   caller would get start.cpp's end of a run while the first is still inside
   the sound device's close, and end the process under it, with the second
   one's status. So this file defines exit for the image: the first thread
   that calls it goes on to the C library's own, and any other waits there
   for the process to end, as the port's Windows start-up has it
   (port/runtime/windows/start.c). A signal from outside that comes while
   the run ends by itself is kept: the run ends by it once the exit-time
   functions have run. An exit-time function that never finishes ends with
   the process after 15 seconds (port_host_end_limit, port/runtime). port/link/start.cpp's
   main calls exit instead of returning, so a return from the game's main
   comes here too.

   Only for a Linux host: the port's Windows start-up has its own time
   limit and its own Ctrl+C (port/runtime/windows/start.c), so on Windows
   this file is empty. */

#ifdef __linux__

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "../runtime/host_faults.h"

/* weak: an image without the port runtime (port/link/link_test.py's small
   links) starts the thread without one */
#pragma weak port_host_fault_stack
#pragma weak port_host_end_limit

/* the graphics backend's end (port/graphics), where there is one */
void port_vulkan_end(void);
#pragma weak port_vulkan_end

/* the exit status of a run the time limit ended (link.py's TIME_STATUS) */
#define PORT_LINK_TIME_STATUS 5

/* the byte the time limit writes to the pipe; a signal from outside
   writes its own number */
#define PORT_LINK_TIME_BYTE 't'

static int port_link_time_pipe[2] = { -1, -1 };
/* 1 once the run's end is asked, by the time limit or a signal (set by
   one atomic exchange: the two handlers can run at once on two threads) */
static volatile sig_atomic_t port_link_time_asked;
/* the signal from outside that asked the run's end, 0 for none */
static volatile sig_atomic_t port_link_signal_asked;

/* the signals from outside this file takes, and which of them it took */
static const int port_link_end_signals[] = { SIGINT, SIGTERM, SIGHUP };
#define PORT_LINK_END_SIGNALS ((int)(sizeof(port_link_end_signals) / sizeof(port_link_end_signals[0])))
static volatile sig_atomic_t port_link_signal_taken[PORT_LINK_END_SIGNALS];

/* the signals of a fault, which the thread lets in: the
   exit-time functions run on it, and the kernel ends the process with no
   handler at all (no line of the runtime's, no report of the run image's)
   for a fault whose signal the faulting thread blocks */
static const int port_link_fault_signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
#define PORT_LINK_FAULT_SIGNALS ((int)(sizeof(port_link_fault_signals) / sizeof(port_link_fault_signals[0])))

/* each signal's words in the thread's line */
static const char *port_link_signal_words(int signal_number)
{
	switch (signal_number)
	{
	case SIGINT:
		return "the interrupt, Ctrl+C";
	case SIGTERM:
		return "a termination request";
	case SIGHUP:
		return "the terminal's hang-up";
	default:
		return "a signal";
	}
}

/* the thread that ends the run: its kernel id, 0 while none does */
static volatile int port_link_exit_thread;

/* the image's exit (the head of this file). The C library's own is the
   next definition of the name after the image's; should it not be found,
   the streams are written out and the process ends without the exit-time
   functions. */
__attribute__((noreturn)) void exit(int status)
{
	void (*real)(int);
	int self = (int)syscall(SYS_gettid);
	int first = __sync_val_compare_and_swap(&port_link_exit_thread, 0, self);
	/* an exit-time function that calls exit itself goes on */
	if (first != 0 && first != self)
		for (;;)
			pause();
	/* a library whose exit-time function never returns would keep the
	   program, unseen, and with it its folders: an end has 15 seconds */
	if (port_host_end_limit && first == 0)
		port_host_end_limit(status);
	/* the graphics backend first, before any exit-time function: a driver
	   may have registered its own later than the backend did (its compiler
	   does at the first shader of a kind), and what is registered later
	   runs earlier. The driver's parts would be gone while the backend
	   still has work for them: a crash there, or no end at all */
	if (port_vulkan_end)
		port_vulkan_end();
	real = (void (*)(int))dlsym(RTLD_NEXT, "exit");
	if (real)
		real(status);
	fflush(NULL);
	_exit(status);
}

static void *port_link_time_thread(void *data)
{
	char byte;
	(void)data;
	/* the runtime's alternate signal stack (the exit-time functions run
	   here), so a stack overflow on this thread is reported too */
	if (port_host_fault_stack)
		port_host_fault_stack();
	for (;;)
	{
		ssize_t n = read(port_link_time_pipe[0], &byte, 1);
		if (n == 1)
			break;
		if (n < 0 && errno == EINTR)
			continue;
		return 0;
	}
	if (byte == PORT_LINK_TIME_BYTE)
	{
		fprintf(stderr, "port link: time limit: the run ends through exit, status %d\n", PORT_LINK_TIME_STATUS);
		exit(PORT_LINK_TIME_STATUS);
	}
	fprintf(stderr, "port link: signal %d (%s): the run ends through exit, then by the same signal\n",
		(int)(unsigned char)byte, port_link_signal_words((unsigned char)byte));
	exit(128 + (unsigned char)byte);
	return 0;
}

/* the handler of the signals from outside (port_link_end_signals): only
   calls that are safe in a signal handler */
static void port_link_signal_handler(int signal_number)
{
	int saved = errno, i;
	unsigned char byte = (unsigned char)signal_number;
	struct sigaction plain;
	/* any later signal of these ends the process at once */
	memset(&plain, 0, sizeof(plain));
	plain.sa_handler = SIG_DFL;
	sigemptyset(&plain.sa_mask);
	for (i = 0; i < PORT_LINK_END_SIGNALS; i++)
		if (port_link_signal_taken[i])
			sigaction(port_link_end_signals[i], &plain, 0);
	if (__sync_lock_test_and_set(&port_link_time_asked, 1))
	{
		/* the end was asked already: this signal ends the process now, by
		   its default action, as the handler returns (it is held until
		   then) */
		raise(signal_number);
		errno = saved;
		return;
	}
	port_link_signal_asked = signal_number;
	if (write(port_link_time_pipe[1], &byte, 1) != 1)
		raise(signal_number);
	errno = saved;
}

/* called by port/link/start.cpp's main once its end of a run is
   registered: the pipe and the thread that waits on it. The thread takes
   no signal sent to the process (each is blocked), so the time limit's
   signal and any other goes to the game's threads as before; only the
   signals of its own faults are let in (port_link_fault_signals), so a
   fault in an exit-time function is reported as any other. Then the
   handler for each signal from outside whose action is still the
   default. */
void port_link_time_ready(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t all, before;
	int started, i;
	if (port_link_time_pipe[1] >= 0 || pipe2(port_link_time_pipe, O_CLOEXEC) != 0)
		return;
	sigfillset(&all);
	for (i = 0; i < PORT_LINK_FAULT_SIGNALS; i++)
		sigdelset(&all, port_link_fault_signals[i]);
	pthread_sigmask(SIG_SETMASK, &all, &before);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 65536);
	started = pthread_create(&thread, &attributes, port_link_time_thread, 0) == 0;
	pthread_attr_destroy(&attributes);
	pthread_sigmask(SIG_SETMASK, &before, 0);
	if (started)
	{
		struct sigaction now, handler;
		pthread_setname_np(thread, "port-link-time");
		memset(&handler, 0, sizeof(handler));
		handler.sa_handler = port_link_signal_handler;
		handler.sa_flags = SA_RESTART;
		sigemptyset(&handler.sa_mask);
		for (i = 0; i < PORT_LINK_END_SIGNALS; i++)
			sigaddset(&handler.sa_mask, port_link_end_signals[i]);
		for (i = 0; i < PORT_LINK_END_SIGNALS; i++)
		{
			if (sigaction(port_link_end_signals[i], 0, &now) != 0 || (now.sa_flags & SA_SIGINFO) ||
				now.sa_handler != SIG_DFL)
				continue;
			port_link_signal_taken[i] = 1;
			if (sigaction(port_link_end_signals[i], &handler, 0) != 0)
				port_link_signal_taken[i] = 0;
		}
		return;
	}
	close(port_link_time_pipe[0]);
	close(port_link_time_pipe[1]);
	port_link_time_pipe[0] = port_link_time_pipe[1] = -1;
}

/* called by the stand-ins' handler on the main thread, after its report
   of the time limit's signal: 1 when the thread will end the run through
   exit (the handler then returns), 0 when the handler should end it at
   once. Only calls that are safe in a signal handler. */
int port_link_time_end(void)
{
	int pipe_end = port_link_time_pipe[1];
	char byte = PORT_LINK_TIME_BYTE;
	if (pipe_end < 0 || __sync_lock_test_and_set(&port_link_time_asked, 1))
		return 0;
	return write(pipe_end, &byte, 1) == 1;
}

/* called by port/link/start.cpp's end of a run, after the exit-time
   functions and the C library's streams: when a signal from outside asked
   the run's end, the process ends by that signal, its action the default
   (on the thread that called exit, where every signal is blocked: the
   signal is let in here). Returns only when no signal asked the end. */
void port_link_signal_end(void)
{
	int signal_number = port_link_signal_asked;
	struct sigaction plain;
	sigset_t one;
	if (!signal_number)
		return;
	memset(&plain, 0, sizeof(plain));
	plain.sa_handler = SIG_DFL;
	sigemptyset(&plain.sa_mask);
	sigaction(signal_number, &plain, 0);
	sigemptyset(&one);
	sigaddset(&one, signal_number);
	raise(signal_number);
	pthread_sigmask(SIG_UNBLOCK, &one, 0);
	/* the signal has ended the process; should it not have, the status a
	   shell gives a program that signal ended */
	_exit(128 + signal_number);
}

#endif
