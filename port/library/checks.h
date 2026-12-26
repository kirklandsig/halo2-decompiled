/* The checks of the test programs that are built as game code: a line for each,
   PASS or FAIL, and DONE at the end, which test.py waits for. */
#ifndef PORT_LIBRARY_CHECKS_H
#define PORT_LIBRARY_CHECKS_H

extern "C" int __cdecl printf(const char *, ...);
static int failures;
static void check(const char *label, bool passed, int line)
{
	printf("%s %s (line %d)\n", passed ? "PASS" : "FAIL", label, line);
	if (!passed)
		++failures;
}

#define CHECK(label, expression) check(label, !!(expression), __LINE__)

/* The program's exit status: 1 when a check failed. */
static int finish()
{
	printf("DONE\n");
	return failures != 0;
}
#endif
