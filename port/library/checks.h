/* Reports checks for tests built as game code. CHECK prints PASS or FAIL,
   the label and the source line. finish prints DONE for the test runner. */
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
