/* port/runtime/linux/program_end_test.c tests how a program ends itself as at
   Ctrl+C (port_host_interrupt), and the 15-second limit for an end that never
   finishes (port_host_end_limit). host_faults.h has the rules of both calls.
   The test is for a PC and for ARM. A program ends each time, so each case is
   a child of the test. All of them run at once, so the test waits for the
   limit only once. Host C, linked with the runtime's objects. */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../host_faults.h"
#include "../test_root.h"

enum { HEARD = 5, FIRST_STATUS = 7, SECOND_STATUS = 9, STILL_THERE = 4 };

/* The parent times the 15-second limit from before fork until wait returns.
   Allow a tenth of a second early and less than 30 seconds of scheduling delay. */
static const double earliest_end_seconds = 14.9;
static const double latest_end_seconds = 45;

static double seconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

/* waits for the end that a child asked for, a minute at most */
static void wait_for_the_end(void)
{
	const double start = seconds();
	while (seconds() - start < 60)
		usleep(10000);
}

/* a program's handler that ends it with a status of its own */
static void heard(int signal_number)
{
	_exit(signal_number == SIGINT ? HEARD : STILL_THERE);
}

/* the handler of a program whose end never finishes */
static void stays_running(int signal_number)
{
	(void)signal_number;
}

static void by_default(void)
{
	signal(SIGINT, SIG_DFL);
	port_host_interrupt();
}

static void ignored(void)
{
	signal(SIGINT, SIG_IGN);
	port_host_interrupt();
}

static void with_a_handler(void)
{
	signal(SIGINT, heard);
	port_host_interrupt();
	wait_for_the_end();
}

static void blocked(void)
{
	sigset_t interrupt;
	sigemptyset(&interrupt);
	sigaddset(&interrupt, SIGINT);
	signal(SIGINT, SIG_DFL);
	sigprocmask(SIG_BLOCK, &interrupt, NULL);
	port_host_interrupt();
}

static void never_finishes(void)
{
	signal(SIGINT, stays_running);
	port_host_interrupt();
	port_host_interrupt();
	wait_for_the_end();
}

static void exit_never_finishes(void)
{
	port_host_end_limit(FIRST_STATUS);
	port_host_end_limit(SECOND_STATUS);
	wait_for_the_end();
}

/* status: what the child exits with; 0: the interrupt signal ends it.
   limited: only the limit ends it, after 15 seconds */
static const struct { const char *call, *words; void (*run)(void); int status, limited; } cases[] = {
	{"port_host_interrupt", "with the default action the process ends by the interrupt signal", by_default, 0, 0},
	{"port_host_interrupt", "an ignored interrupt signal is set back to the default first", ignored, 0, 0},
	{"port_host_interrupt", "a handler the program set runs, as at Ctrl+C (it ends with its own status)", with_a_handler, HEARD, 0},
	{"port_host_interrupt", "the signal blocked on the calling thread still ends the process", blocked, 0, 0},
	{"port_host_interrupt", "an end that never finishes is ended by the interrupt signal after 15 s", never_finishes, 0, 1},
	{"port_host_end_limit", "an end by exit that never finishes ends with its own status, the first one given", exit_never_finishes,
		FIRST_STATUS, 1},
};
enum { CASES = sizeof(cases) / sizeof(cases[0]) };

static pid_t start_case(int which)
{
	const pid_t child = fork();
	if (child)
		return child;
	prctl(PR_SET_DUMPABLE, 0);
	cases[which].run();
	_exit(STILL_THERE);
}

int main(void)
{
	const double start = seconds();
	pid_t children[CASES];
	int i, left, failed = 0;
	test_own_root();
	for (i = 0; i < CASES; i++)
		children[i] = start_case(i);
	for (left = CASES; left > 0; left--)
	{
		int status;
		const pid_t ended = wait(&status);
		const double after = seconds() - start;
		for (i = 0; i < CASES && children[i] != ended; i++)
			;
		if (ended < 0 || i == CASES)
			break;
		const int right = cases[i].status ? WIFEXITED(status) && WEXITSTATUS(status) == cases[i].status :
			WIFSIGNALED(status) && WTERMSIG(status) == SIGINT;
		const int good = right && (!cases[i].limited || (after >= earliest_end_seconds && after < latest_end_seconds));
		printf("%s %s %s\n", good ? "PASS" : "FAIL", cases[i].call, cases[i].words);
		if (!good)
			printf("NOTE that child's status: 0x%x after %.1f s\n", (unsigned)status, after);
		failed |= !good;
	}
	failed |= left != 0;
	printf("done %s\n", failed ? "with failures" : "ok");
	return failed;
}
