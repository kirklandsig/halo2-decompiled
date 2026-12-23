/* port/checks/pools_test_host.c: the host's side of port/checks/test.py's
   small program: its main, and the memory that stands for the game state.

       pools_test CASE

   runs one case of pools_test.cpp and prints its result; what the
   checkers found is in their own reports. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long port_checks_test_case(const char *name);

#define STATE_SIZE 0x2000

/* the state as the game's is: memory the checker takes for in use, all of it */
static char state[STATE_SIZE] __attribute__((aligned(16))), copy[STATE_SIZE];

char *port_checks_test_state(long *size)
{
	if (size)
		*size = STATE_SIZE;
	return state;
}

/* all of the state copied, as a save does, and put back, as a load does */
void port_checks_test_keep(void)
{
	memcpy(copy, state, STATE_SIZE);
}

void port_checks_test_restore(void)
{
	memcpy(state, copy, STATE_SIZE);
}

void *port_checks_test_block(long size)
{
	return malloc(size);
}

void port_checks_test_block_free(void *block)
{
	free(block);
}

int main(int argc, char **argv)
{
	long result;
	if (argc < 2)
		return 2;
	result = port_checks_test_case(argv[1]);
	printf("case %s: %ld\n", argv[1], result);
	fflush(stdout);
	return result < 0 ? 3 : 0;
}
