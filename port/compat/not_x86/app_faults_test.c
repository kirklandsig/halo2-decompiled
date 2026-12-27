/* Tests how the port's fault handler handles external signals and a program's own abort.
   Signals sent with kill must reach the earlier handler. An abort report must omit
   the fault address because the kernel supplies none for that signal.
   Constructor priority 101 runs install before the default-priority
   constructor in arm_faults.c saves the previous handlers. */
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const int signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE};
static volatile sig_atomic_t caught;

static void receive(int number)
{
	caught = number;
}

__attribute__((constructor(101))) static void install(void)
{
	for (unsigned i = 0; i < sizeof(signals) / sizeof(*signals); i++)
		signal(signals[i], receive);
}

/* Check that the child dies from SIGABRT and that its report gives the
   instruction address immediately after the reason for the abort.
   There is no memory fault address to report. */
static void check_abort(void)
{
	static const char words[] = "port runtime: the game crashed: its own abort, at 0x";
	char report[4096];
	size_t length = 0;
	ssize_t count;
	int ends[2], status;
	assert(!pipe(ends));
	const pid_t child = fork();
	assert(child >= 0);
	if (!child)
	{
		dup2(ends[1], 2);
		abort();
	}
	close(ends[1]);
	while (length < sizeof(report) - 1 && (count = read(ends[0], report + length, sizeof(report) - 1 - length)) > 0)
		length += (size_t)count;
	report[length] = 0;
	close(ends[0]);
	assert(waitpid(child, &status, 0) == child && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
	assert(!strncmp(report, words, sizeof(words) - 1));
	puts("PASS an abort is reported without an address");
}

int main(void)
{
	for (unsigned i = 0; i < sizeof(signals) / sizeof(*signals); i++)
	{
		assert(!kill(getpid(), signals[i]));
		assert(caught == signals[i]);
	}
	puts("PASS external signals passed to the previous handler");
	check_abort();
	return 0;
}
