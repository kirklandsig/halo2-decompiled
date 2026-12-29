/* port/graphics/host/host_test.h: what the host C tests share: random numbers that are the same in
   every run, a line for each check and the program's last line, which test.py reads. A test defines
   TEST_NAME, the name on its check lines, before it includes this.
   The test runner groups checks by the first word of that name. */
#ifndef PORT_HOST_TEST_H
#define PORT_HOST_TEST_H

#include <stdint.h>
#include <stdio.h>
#include <time.h>

static uint64_t test_state = 0x9e3779b97f4a7c15ull;

static inline uint32_t test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (uint32_t)(test_state >> 11);
}

static int test_failures, test_checks;

static inline void test_check(char const *what, int good)
{
	printf("%s " TEST_NAME " %s\n", good ? "PASS" : "FAIL", what);
	test_checks++;
	test_failures += !good;
}

static inline double test_seconds(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (double)now.tv_sec + 1e-9 * (double)now.tv_nsec;
}

/* the last line, and what main gives back */
static inline int test_done(void)
{
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}

#endif
