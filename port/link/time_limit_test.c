/* Deliver the time limit just as the hang-up handler claims shutdown.
   Both requests must let exit finish the save.
   clang port/link/time_limit_test.c -pthread -ldl -o build/time_limit_test */
#define _GNU_SOURCE

int port_link_time_end(void);
static int can_return;
static int after_claim(int previous)
{
	if (!previous)
		can_return = port_link_time_end();
	return previous;
}

#define __sync_lock_test_and_set(p, n) after_claim(__sync_lock_test_and_set(p, n))
#define __sync_val_compare_and_swap(p, a, b) after_claim(__sync_val_compare_and_swap(p, a, b))
#include "time_limit.c"

int main(void)
{
	if (pipe(port_link_time_pipe) != 0)
		return 2;
	port_link_signal_handler(SIGHUP);
	_exit(can_return != 1);
}
