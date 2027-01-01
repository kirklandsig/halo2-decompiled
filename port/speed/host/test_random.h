/* port/speed/host/test_random.h: the random numbers of the host tests. Each
   test can draw the same row again with the same arguments to repeat a draw
   that went wrong. */

#ifndef PORT_SPEED_TEST_RANDOM_H
#define PORT_SPEED_TEST_RANDOM_H

#include <stdlib.h>

static unsigned long long test_state = 88172645463325252ull;

/* a whole number from 0 to N less one */
static unsigned test_next(unsigned n)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 20) % n;
}

/* a number from 0 to just below 1, exact in a float, in steps of 2^-TEST_PART */
#ifndef TEST_PART
#define TEST_PART 20
#endif
static float test_part(void)
{
	return (float)test_next(1u << TEST_PART) / (float)(1u << TEST_PART);
}

static unsigned test_word(void)
{
	unsigned const high = test_next(65536);
	return high << 16 | test_next(65536);
}

/* argument 1: how many draws, cases or scenes; else COUNT */
static unsigned test_count_of(int argc, char **argv, unsigned count)
{
	return argc > 1 ? (unsigned)strtoul(argv[1], NULL, 0) : count;
}

/* Advances the random sequence by 1,000 calls to test_next for each unit
   of argument 2. With no second argument it leaves the sequence alone. */
static void test_other_row(int argc, char **argv)
{
	unsigned k, passed = argc > 2 ? 1000u * (unsigned)atoi(argv[2]) : 0;
	for (k = 0; k < passed; k++)
		test_next(2);
}

/* a checksum with one more word in it, and the number each begins at */
#define TEST_SUM 14695981039346656037ull
static unsigned long long test_sum(unsigned long long sum, unsigned word)
{
	return (sum ^ word) * 1099511628211ull;
}

#endif
