/* Supplies the test runner and checks shared by the console results tests. Each test includes this header
   after the game's source files and calls port_check() from port_test(). main returns zero if every check passes. */

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

/* Whether each of COUNT numbers is the console's but for its last digits: a small number is as near as the largest of
   them. Where only the picture, the sound or a choice hangs on a function, the port adds and rounds as the source is
   written (docs/float_rounding.md). */
static bool port_same_but_last_digits(float const *ours, float const *console, int count)
{
	float largest = 0.0f;

	for (int i = 0; i < count; i++)
	{
		float size = console[i] < 0.0f ? -console[i] : console[i];
		largest = size > largest ? size : largest;
	}
	for (int i = 0; i < count; i++)
	{
		float difference = ours[i] > console[i] ? ours[i] - console[i] : console[i] - ours[i];
		if (!(difference <= largest * 1e-6f))
			return false;
	}
	return true;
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
