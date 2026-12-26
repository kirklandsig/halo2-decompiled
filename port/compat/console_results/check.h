/* Supplies the test runner and checks shared by the console results tests. Each test includes this header
   after the game's source files and calls port_check() from port_test(). main returns zero if every check passes. */

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

/* the game's random step, and its result as a float in [0, 1] */
static unsigned long port_seed;
static float port_draw(void)
{
	port_seed = port_seed * 1664525 + 1013904223;
	return (float)(port_seed >> 16) * (1.0f / 65535.0f);
}

static void port_test(void);

extern "C" int __cdecl main(void)
{
	port_test();
	return port_failed != 0;
}
