/* port/link/time_limit.c: the end of a run at port/link.py's time limit.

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

   The handler ends the process at once, with no exit-time function, as
   before this file, when port_link_time_end returns 0: before main has
   started the thread (a time limit during the static constructors), when
   the thread could not be started, or for a second time signal. link.py
   kills a run that has not ended a few seconds after its signal (an
   exit-time function that does not finish) and says so.

   Only for a Linux host: the port's Windows start-up has its own time
   limit (port/runtime/windows/start.c), so on Windows this file is
   empty. */

#ifdef __linux__

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* the exit status of a run the time limit ended (link.py's TIME_STATUS) */
#define PORT_LINK_TIME_STATUS 5

static int port_link_time_pipe[2] = { -1, -1 };
static volatile sig_atomic_t port_link_time_asked;

static void *port_link_time_thread(void *data)
{
	char byte;
	(void)data;
	for (;;)
	{
		ssize_t n = read(port_link_time_pipe[0], &byte, 1);
		if (n == 1)
			break;
		if (n < 0 && errno == EINTR)
			continue;
		return 0;
	}
	fprintf(stderr, "port link: time limit: the run ends through exit, status %d\n", PORT_LINK_TIME_STATUS);
	exit(PORT_LINK_TIME_STATUS);
	return 0;
}

/* called by port/link/start.cpp's main once its end of a run is
   registered: the pipe and the thread that waits on it. The thread takes
   no signal of its own (each is blocked), so the time limit's signal and
   any other goes to the game's threads as before. */
void port_link_time_ready(void)
{
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t all, before;
	int started;
	if (port_link_time_pipe[1] >= 0 || pipe2(port_link_time_pipe, O_CLOEXEC) != 0)
		return;
	sigfillset(&all);
	pthread_sigmask(SIG_SETMASK, &all, &before);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 65536);
	started = pthread_create(&thread, &attributes, port_link_time_thread, 0) == 0;
	pthread_attr_destroy(&attributes);
	pthread_sigmask(SIG_SETMASK, &before, 0);
	if (started)
	{
		pthread_setname_np(thread, "port-link-time");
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
	if (pipe_end < 0 || port_link_time_asked)
		return 0;
	port_link_time_asked = 1;
	return write(pipe_end, "t", 1) == 1;
}

#endif
