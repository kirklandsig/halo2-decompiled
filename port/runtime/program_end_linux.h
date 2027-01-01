/* port/runtime/program_end_linux.h: part of sse_fixup.c and of arm_faults.c: the
   program ends itself as at Ctrl+C (port_host_interrupt), and an end that does
   not finish is cut short (port_host_end_limit). host_faults.h has the rules for
   callers. On Windows windows/start_exit.h does both.

   The file before it has the signals of a crash (port_fault_signals). */
#ifndef PORT_PROGRAM_END_LINUX_H
#define PORT_PROGRAM_END_LINUX_H

/* files.c's; a weak name, null in a program without it */
void port_files_finish(void) __attribute__((weak));

/* The seconds an end that runs the exit-time functions may take, as in the
   Windows start-up (PORT_EXIT_SECONDS there). It lets the sound, the
   graphics card's driver and the threads that serve them go, and any of
   those may wait for ever. The player closed the window, or chose an entry
   that ends the game, and sees nothing of the program any more, but left
   running it keeps its folders: the next start would say that another copy
   of the game runs. An exit function waits up to three seconds for writes
   (files.c). If graphics shutdown stalls, the limit can expire before
   that function runs. */
#define PORT_END_SECONDS 15
#define PORT_END_QUOTE(value) #value
#define PORT_END_TEXT(value) PORT_END_QUOTE(value)

/* the status the end was to have; PORT_END_BY_INTERRUPT: none, the
   interrupt signal ends the process, so whoever started the program sees
   the end it asked for */
#define PORT_END_BY_INTERRUPT (-1)
static int port_end_status = PORT_END_BY_INTERRUPT;

/* Let the calling thread take the interrupt, so that no other thread can keep it
   from arriving. */
static void port_end_take_interrupt(void)
{
	sigset_t interrupt;
	sigemptyset(&interrupt);
	sigaddset(&interrupt, SIGINT);
	pthread_sigmask(SIG_UNBLOCK, &interrupt, NULL);
}

/* The thread of the limit: wait, say that the end did not finish, and end the process. */
static void *port_end_limit(void *unused)
{
	static const char line[] = "port runtime: the program's end did not finish in "
		PORT_END_TEXT(PORT_END_SECONDS) " s; the process ends at once\n";
	struct timespec rest = {PORT_END_SECONDS, 0};
	struct sigaction plain;
	(void)unused;
	port_host_fault_stack();
	while (nanosleep(&rest, &rest) != 0 && errno == EINTR)
		;
	if (write(2, line, sizeof(line) - 1) < 0)
		;
	if (port_end_status != PORT_END_BY_INTERRUPT)
		_exit(port_end_status);
	memset(&plain, 0, sizeof(plain));
	plain.sa_handler = SIG_DFL;
	sigemptyset(&plain.sa_mask);
	sigaction(SIGINT, &plain, NULL);
	port_end_take_interrupt();
	raise(SIGINT);
	_exit(128 + SIGINT);
}

/* Start a thread that limits shutdown to PORT_END_SECONDS. Only the
   first call sets the status and tries to start the thread. The thread
   starts with blockable signals other than the fault signals masked.
   It unblocks SIGINT before raising it on an interrupt timeout. */
void PORT_HOST_CALL port_host_end_limit(int status)
{
	static int begun;
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t all, before;
	int i;
	if (__atomic_exchange_n(&begun, 1, __ATOMIC_ACQ_REL))
		return;
	port_end_status = status;
	sigfillset(&all);
	for (i = 0; i < PORT_FAULT_SIGNALS; i++)
		sigdelset(&all, port_fault_signals[i].number);
	pthread_sigmask(SIG_SETMASK, &all, &before);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 65536);
	pthread_create(&thread, &attributes, port_end_limit, NULL);
	pthread_attr_destroy(&attributes);
	pthread_sigmask(SIG_SETMASK, &before, NULL);
}

/* Send this process the same interrupt signal as Ctrl+C at a terminal.
   Restore the default action first if the program ignores the signal. A
   shell without job control can start a background program that way.

   The default action ends the process without running exit functions.
   If linked, port_files_finish waits up to three seconds for writes
   before the signal. If the process still runs two seconds after kill,
   exit with 130, the shell's status for this signal.

   If the program has its own handler, as in port/link/time_limit.c,
   start the PORT_END_SECONDS limit before sending the signal.
   In that case this call can return. */
void PORT_HOST_CALL port_host_interrupt(void)
{
	static const char line[] = "port runtime: an interrupt from the program (port_host_interrupt); the program "
		"ends as at Ctrl+C (the interrupt signal)\n";
	struct sigaction now;
	struct timespec rest = {2, 0};
	int handled = 0;
	if (sigaction(SIGINT, NULL, &now) == 0)
	{
		if (!(now.sa_flags & SA_SIGINFO) && now.sa_handler == SIG_IGN)
		{
			now.sa_handler = SIG_DFL;
			sigaction(SIGINT, &now, NULL);
		}
		handled = (now.sa_flags & SA_SIGINFO) ? now.sa_sigaction != NULL : now.sa_handler != SIG_DFL;
	}
	/* the line is a courtesy: a failed write changes nothing */
	if (write(2, line, sizeof(line) - 1) < 0)
		;
	/* the signal's default action runs no exit-time function, so a saved
	   file being written is waited for here (files.c) */
	if (!handled && port_files_finish)
		port_files_finish();
	if (handled)
		port_host_end_limit(PORT_END_BY_INTERRUPT);
	port_end_take_interrupt();
	kill(getpid(), SIGINT); /* never the process group */
	if (handled)
		return;
	while (nanosleep(&rest, &rest) != 0 && errno == EINTR)
		;
	_exit(128 + SIGINT);
}

#endif
