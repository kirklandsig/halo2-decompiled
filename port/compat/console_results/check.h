/* Supplies the test runner and checks shared by the console results tests. Each test includes this header
   after the game's source files and calls port_check() from port_test(). main returns zero if every check passes. */

extern "C" int __cdecl printf(char const *, ...);

static int port_failed;

static void port_check(bool right, char const *what)
{
	printf("%s: %s\n", right ? "ok" : "FAIL", what);
	port_failed += !right;
}

/* How far a number may be from the console's in a build without optimization, in steps of its last digit.
   Each float operation rounds to float precision. Explicit double calculations keep their extra precision
   (port/compat/docs/float_rounding.md). The player's build is optimized and gets no allowance by this. */
#ifdef __OPTIMIZE__
#define PORT_UNOPTIMIZED(steps) 0
#else
#define PORT_UNOPTIMIZED(steps) (steps)
#endif

/* Return true if all count pairs have the same sign and each pair differs by at most allowed[i] steps.
   One step changes the float's bit pattern by one. An allowance of zero requires an exact match.
   Each test that allows a difference says why. */
static bool port_same(float const *ours, float const *console, int const *allowed, int count)
{
	bool same = true;

	for (int i = 0; i < count; i++)
	{
		long const a = ((long const *)ours)[i], b = ((long const *)console)[i];

		/* Count steps only between numbers of the same sign. Subtracting bit patterns of opposite signs can overflow a long. */
		if ((a ^ b) < 0)
			printf("number %d is %.9g, and the console's %.9g has the other sign\n", i, (double)ours[i], (double)console[i]);
		else if ((a > b ? a - b : b - a) > allowed[i])
			printf("number %d is %.9g, %ld steps from the console's\n", i, (double)ours[i], a - b);
		else
			continue;
		same = false;
	}
	return same;
}

/* Advance port_seed, the test's own seed, by the game's rule and return a float in [0, 1].
   Started from the same seed as the game, it draws the same numbers.
   The game multiplies the seed by 1664525 and adds 1013904223.
   Divide the upper 16 bits by their largest possible value, 65535. */
static unsigned long port_seed;
static float port_draw(void)
{
	port_seed = port_seed * 1664525 + 1013904223;
	return (float)(port_seed >> 16) * (1.0f / 65535.0f);
}

/* Fill a stack array with value and return its last element. The next call can read the pattern
   if it leaves a local variable unset. Keep the frame under 4 KB to avoid the console's stack check.
   Leave the template externally visible so the rounding pass keeps noinline and the array has its own frame. */
template <class T, int count>
__declspec(noinline) T port_fill_stack(T value)
{
	T volatile words[count];
	for (int i = 0; i < count; i++)
		words[i] = value;
	return words[count - 1];
}

static void port_test(void);

extern "C" int __cdecl main(void)
{
	port_test();
	return port_failed != 0;
}
