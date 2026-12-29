/* port: counts the checks of this folder's C++ tests. check prints one line for
   each that fails, "FAIL: " and what should have been. The rest is the test's
   own to do: it prints the last line, which says how many of them pass, and ends
   with a status other than 0 when failures is not 0. */
#ifndef PORT_ONLINE_TEST_CHECKS_H
#define PORT_ONLINE_TEST_CHECKS_H

#include <stdio.h>

static int failures;
static int checks;
static const char *who = "";               /* which copy speaks, as "(client) "; empty by default */

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s%s\n", who, what);
	}
	fflush(NULL);                      /* a copy that faults or is stopped has said all it found */
}

/* Returns true if every byte in the output buffer is zero. */
static inline bool all_zero(const void *data, unsigned size)
{
	const unsigned char *bytes = (const unsigned char *)data;
	for (unsigned i = 0; i < size; i++)
		if (bytes[i])
			return false;
	return true;
}

#endif
