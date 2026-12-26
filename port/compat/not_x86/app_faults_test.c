/* Install a handler before the port's fault handler. Signals sent
   to this process with kill must still reach the earlier handler. */
#include <assert.h>
#include <signal.h>
#include <stdio.h>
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

int main(void)
{
	for (unsigned i = 0; i < sizeof(signals) / sizeof(*signals); i++)
	{
		assert(!kill(getpid(), signals[i]));
		assert(caught == signals[i]);
	}
	puts("PASS external signals passed to the previous handler");
	return 0;
}
