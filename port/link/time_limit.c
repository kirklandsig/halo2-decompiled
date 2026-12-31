/* port/link/time_limit.c: how a run of the Linux program is ended from outside, by
   port/link.py's time limit or by a signal (Ctrl+C, a termination request, the
   terminal's hang-up), and the program's own exit.

   Start at port_link_time_ready. It starts a thread that waits on a pipe
   and installs port_link_signal_handler for signals it can take over.
   At the time limit, the fault handler in port/linker/missing_code.s
   calls port_link_time_end after writing its report.

   Both paths ask the waiting thread to call exit. This lets the port finish
   a save in progress, play the last sound samples and stop the gamepad motors.
   A signal handler cannot safely call exit. It may interrupt a thread that
   holds a lock needed during shutdown. Writing one byte to the pipe lets
   the handler return and the interrupted thread continue.

   A second signal can end the process immediately. The runtime gives exit
   15 seconds (port_host_end_limit).

   On Windows the file is empty: the start-up there has all this itself
   (port/runtime/windows/start.c). */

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

/* weak: some of link_test.py's small programs have no runtime */
#pragma weak port_host_fault_stack
#pragma weak port_host_end_limit

/* the graphics backend's end (port/graphics), where the program has one */
void port_vulkan_end(void);
#pragma weak port_vulkan_end
int port_window_others_told(void); /* port/window/window.h */
#pragma weak port_window_others_told

/* the exit status of a run that the time limit ended, as on Windows (TIME_STATUS in
   port/linker/run_endings.py) */
#define PORT_LINK_TIME_STATUS 5
/* and of one that a signal ended, as a shell gives it: this and the signal's number */
#define PORT_LINK_SIGNAL_STATUS 128

/* the stack of the thread that ends the run, in bytes */
#define PORT_LINK_END_STACK 65536

/* the byte that the time limit writes into the pipe; a signal from outside writes its
   own number */
#define PORT_LINK_TIME_BYTE 't'

/* the end that the thread reads and the end that the handlers write; -1: no thread
   waits */
static int port_link_time_pipe[2] = { -1, -1 };
/* 1 once somebody asked for the end, the time limit or a signal. Set by an atomic
   exchange, since two handlers can run at once on two threads */
static volatile sig_atomic_t port_link_time_asked;
/* the signal from outside that asked for it, 0: none did */
static volatile sig_atomic_t port_link_signal_asked;

/* The signals from outside, and which of them this file has taken. It takes one only
   where its action is still the default when main starts. The termination request is
   port/link.py's time limit, and the handler for faults has it wherever that is in the
   program. link.py starts its runs with the interrupt ignored, and so does a shell
   without job control for a program in the background. */
static const int port_link_end_signals[] = { SIGINT, SIGTERM, SIGHUP };
#define PORT_LINK_END_SIGNALS ((int)(sizeof(port_link_end_signals) / sizeof(port_link_end_signals[0])))
static volatile sig_atomic_t port_link_signal_taken[PORT_LINK_END_SIGNALS];

/* The signals of a fault. The thread that ends the run lets them in and blocks all
   others: where a thread blocks the signal of its own fault, the system ends the
   program with no handler run and nothing reported. */
static const int port_link_fault_signals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
#define PORT_LINK_FAULT_SIGNALS ((int)(sizeof(port_link_fault_signals) / sizeof(port_link_fault_signals[0])))

/* a signal in words, for the log */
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

/* Ends the program through the C library's exit, on one thread alone: the first thread
   that comes goes on, and any other waits here for the process to end. The first starts
   the runtime's limit on the end and ends the graphics backend before it calls the C
   library's exit.
   Several threads can come here: the one below, a thread of the game's (it launches the
   dashboard so), and the main thread when the game's main returns. The C library would
   hand each of them the next function of its one list: the second would get start.cpp's
   end of the run while the first is still closing the sound, and end the program under
   it with its own status. */
__attribute__((noreturn)) void exit(int status)
{
	void (*real)(int);
	int self = (int)syscall(SYS_gettid);
	int first = __sync_val_compare_and_swap(&port_link_exit_thread, 0, self);
	/* (the first may come again: a function it runs for the end may call exit) */
	if (first != 0 && first != self)
		for (;;)
			pause();
	/* a library that never comes back from its end would keep the program, unseen,
	   and with it the lock on its folders */
	if (port_host_end_limit && first == 0)
		port_host_end_limit(status);
	/* The graphics backend ends before all that was registered. A driver registers
	   the end of its parts as it first uses them, and what is registered later ends
	   earlier: the parts would be gone while the backend still needs them. */
	if (port_vulkan_end)
		port_vulkan_end();
	real = (void (*)(int))dlsym(RTLD_NEXT, "exit");
	if (real)
		real(status);
	/* not found: nothing that was registered runs, but what was written is kept */
	fflush(NULL);
	_exit(status);
}

/* Waits while the game leaves a session with other machines, as at the window's close.
   A game that shows no frames holds up the end for five seconds at the most. */
static void port_link_tell_others(void)
{
	int looks = 250;
	while (port_window_others_told && !port_window_others_told() && looks--)
		usleep(20000);
}

/* the thread that waits for the byte and ends the run */
static void *port_link_time_thread(void *data)
{
	char byte;
	(void)data;
	/* the exit handlers may run here, so a stack overflow is reported here too */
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
	port_link_tell_others();
	if (byte == PORT_LINK_TIME_BYTE)
	{
		fprintf(stderr, "port link: time limit: the run ends through exit, status %d\n", PORT_LINK_TIME_STATUS);
		exit(PORT_LINK_TIME_STATUS);
	}
	fprintf(stderr, "port link: signal %d (%s): the run ends through exit, then by the same signal\n",
		(int)(unsigned char)byte, port_link_signal_words((unsigned char)byte));
	exit(PORT_LINK_SIGNAL_STATUS + (unsigned char)byte);
	return 0;
}

/* Asks the waiting thread to end the run on a signal from outside. Restores the
   default actions so a second signal ends the process at once, but for a hang-up:
   as a terminal's window is closed the shell sends one to its programs, and the
   system sends them another as the shell ends. Neither may cut a save off.
   Makes only calls that are safe in a signal handler. */
static void port_link_signal_handler(int signal_number)
{
	int saved = errno, i;
	unsigned char byte = (unsigned char)signal_number;
	struct sigaction plain;
	/* from here on another one of these signals ends the process at once, but a hang-up does nothing */
	memset(&plain, 0, sizeof(plain));
	sigemptyset(&plain.sa_mask);
	for (i = 0; i < PORT_LINK_END_SIGNALS; i++)
	{
		plain.sa_handler = port_link_end_signals[i] == SIGHUP ? SIG_IGN : SIG_DFL;
		if (port_link_signal_taken[i])
			sigaction(port_link_end_signals[i], &plain, 0);
	}
	if (__sync_lock_test_and_set(&port_link_time_asked, 1))
	{
		if (signal_number == SIGHUP)
		{
			errno = saved;
			return;
		}
		/* somebody asked for the end before: this signal ends the process now. It is
		   held back until the handler returns, and has its default action then */
		raise(signal_number);
		errno = saved;
		return;
	}
	port_link_signal_asked = signal_number;
	if (write(port_link_time_pipe[1], &byte, 1) != 1)
		raise(signal_number);
	errno = saved;
}

/* Starts the thread that ends the run at the time limit or on a signal from outside.
   The caller registers port_link_end first so it is ready when the waiting
   thread calls exit. Until a signal's handler is installed, its previous action still applies.
   The thread blocks all but fault signals so the game's threads still receive the others.
   Installs handlers only if the thread starts and only for signals with their default action. */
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
	pthread_attr_setstacksize(&attributes, PORT_LINK_END_STACK);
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

/* Asks the waiting thread to end the run through exit when the time limit expires.
   Returns 1 if the handler in port/linker/missing_code.s can return after its report,
   or 0 if it must end the program at once. Returns 1 after a hang-up too, since the run
   ends through exit already: a desktop's session that ends sends a hang-up and a
   termination request, and that request is the time limit's signal.
   Makes only calls that are safe in a signal handler. */
int port_link_time_end(void)
{
	int pipe_end = port_link_time_pipe[1];
	char byte = PORT_LINK_TIME_BYTE;
	if (pipe_end < 0 || __sync_lock_test_and_set(&port_link_time_asked, 1))
		return port_link_signal_asked == SIGHUP;
	return write(pipe_end, &byte, 1) == 1;
}

/* Ends the process by the signal that asked for the run to end, even if the run was
   already ending, so the caller sees the usual signal status. start.cpp calls this
   after flushing the streams. Returns only if no signal asked for the end. */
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
	/* the thread that ends the run blocks the signal: it comes now */
	pthread_sigmask(SIG_UNBLOCK, &one, 0);
	_exit(PORT_LINK_SIGNAL_STATUS + signal_number);
}

#endif
