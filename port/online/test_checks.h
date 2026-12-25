/* port: how this folder's C++ tests count: each check that fails is one line
   on the output, "FAIL: " and what should have been, and the test ends with a
   line that says how many of them pass. */
#ifndef PORT_ONLINE_TEST_CHECKS_H
#define PORT_ONLINE_TEST_CHECKS_H

#include <stdio.h>

static int failures;
static int checks;
static const char *who = "";               /* which copy speaks, as "(client) "; nothing where there is one */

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

#endif
