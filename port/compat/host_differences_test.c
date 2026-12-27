/* Measure how the host sorts ties and rounds math results.
   Start at port_sort_test for the order of ties. The game uses
   its own sort so every host orders ties alike.
   Start at port_math_test for rounding. It repeats the math calls
   at the game's 53-bit x87 precision.
   host_differences_test.py builds this for 32-bit hosts and passes
   an optional sample count for each function. Differences are printed
   for inspection and leave the exit status unchanged. */

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------
   A small random generator of its own, so every host draws the same
   arguments. */
enum { port_default_cases = 200000, port_first_seed = 258, port_float_seed = 358 };
static unsigned long long port_seed = port_first_seed;

static double port_random(void) /* in [0, 1) */
{
	port_seed = port_seed * 6364136223846793005ULL + 1442695040888963407ULL;
	return (double)(port_seed >> 11) / 9007199254740992.0;
}

static double port_uniform(double low, double high)
{
	return low + (high - low) * port_random();
}

/* ------------------------------------------------------------------------
   The lobby compares teams alone. Matchmaking also has a comparison
   that treats all players on the same team as equal. Two AI comparisons
   even give a preference when the keys match. Measure how often the host
   changes the order in each case. */

struct port_player {
	int index; /* join order */
	int team;
};

/* the lobby's compare: by team only */
static int port_compare_team(const void *a, const void *b)
{
	int x = ((const struct port_player *)a)->team;
	int y = ((const struct port_player *)b)->team;
	return x > y ? 1 : x < y ? -1 : 0;
}

/* Models the AI's comparisons that put higher priorities first and never return zero.
   Tracking returns -1 on a tie, props 1 when both are existing or both new.
   The game also gives an existing prop precedence over a new one. */
static int port_compare_equal_first(const void *a, const void *b)
{
	int x = ((const struct port_player *)a)->team;
	int y = ((const struct port_player *)b)->team;
	return x < y ? 1 : -1;
}

static int port_compare_equal_second(const void *a, const void *b)
{
	int x = ((const struct port_player *)a)->team;
	int y = ((const struct port_player *)b)->team;
	return x > y ? -1 : 1;
}

/* a plain quicksort (middle pivot, the two halves swapped toward each
   other), standing for any qsort that is not stable; it is no particular
   library's */
static void port_quicksort(struct port_player *v, int count,
                           int (*compare)(const void *, const void *))
{
	int i = 0, j = count - 1;
	struct port_player pivot, t;
	if (count < 2)
		return;
	pivot = v[count / 2];
	while (i <= j) {
		while (compare(&v[i], &pivot) < 0)
			i++;
		while (compare(&v[j], &pivot) > 0)
			j--;
		if (i <= j) {
			t = v[i];
			v[i] = v[j];
			v[j] = t;
			i++;
			j--;
		}
	}
	port_quicksort(v, j + 1, compare);
	port_quicksort(v + i, count - i, compare);
}

static void port_print_order(const char *what, const struct port_player *v, int count)
{
	int i;
	printf("sort: %s:", what);
	for (i = 0; i < count; i++)
		printf(" %d", v[i].index);
	printf("\n");
}

/* Count random arrays in which the host's qsort preserves join order within each team. */
static int port_orders_kept(int rounds, int (*compare)(const void *, const void *))
{
	struct port_player v[40];
	int i, round, kept = 0;
	for (round = 0; round < rounds; round++) {
		int count = 2 + (int)(port_random() * 38), ok = 1;
		for (i = 0; i < count; i++) {
			v[i].index = i;
			v[i].team = (int)(port_random() * 4);
		}
		qsort(v, count, sizeof(v[0]), compare);
		for (i = 1; i < count; i++)
			if (v[i - 1].team == v[i].team && v[i - 1].index > v[i].index)
				ok = 0;
		kept += ok;
	}
	return kept;
}

static void port_sort_test(void)
{
	static const int teams[8] = {1, 0, 1, 0, 0, 1, 1, 0};
	struct port_player host[8], other[8];
	int i, rounds = 10000;

	for (i = 0; i < 8; i++) {
		host[i].index = other[i].index = i;
		host[i].team = other[i].team = teams[i];
	}
	qsort(host, 8, sizeof(host[0]), port_compare_team);
	port_quicksort(other, 8, port_compare_team);
	printf("sort: the lobby's case, players 0 to 7 in join order on teams 1 0 1 0 0 1 1 0, "
	       "sorted by team:\n");
	port_print_order("  the host's qsort", host, 8);
	port_print_order("  a plain quicksort", other, 8);
	printf("sort: the host's qsort kept equal elements in their first order in %d of %d "
	       "random arrays of 2 to 39 elements with 4 keys\n", port_orders_kept(rounds, port_compare_team), rounds);
	for (i = 0; i < 2; i++)
		printf("sort: with a compare that returns %d for equal elements (as the AI's %s "
		       "candidates do), the host's qsort changed their first order in %d of %d "
		       "arrays\n", i ? 1 : -1, i ? "prop" : "tracking",
		       rounds - port_orders_kept(rounds, i ? port_compare_equal_second : port_compare_equal_first),
		       rounds);
}

/* ------------------------------------------------------------------------
   Compare each double function with the long double function of that name, rounded
   to double. Count differences that survive a further rounding to float.
   For float functions, also compare with the double function rounded to
   float. Repeat the host calls at the game's 53-bit x87 precision. */

/* Count the steps between a and b through consecutive double values.
   Each step is one unit in the last place. Positive and negative zero count as one value. */
static long long port_ulps(double a, double b)
{
	long long x, y;
	memcpy(&x, &a, sizeof(x));
	memcpy(&y, &b, sizeof(y));
	if (x < 0)
		x = (long long)0x8000000000000000ULL - x;
	if (y < 0)
		y = (long long)0x8000000000000000ULL - y;
	return x > y ? x - y : y - x;
}

/* Sets the precision of the x87 unit on 32-bit x86.
   The game selects 53-bit precision with _control87. */
static void port_x87_precision(unsigned short bits)
{
#if defined(__i386__)
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	word = (unsigned short)((word & ~0x300) | bits);
	__asm__ __volatile__("fldcw %0" : : "m"(word));
#else
	(void)bits;
#endif
}

enum { PORT_ONE, PORT_TWO };

struct port_function {
	const char *name;
	int arity;
	double (*f1)(double);
	double (*f2)(double, double);
	long double (*l1)(long double);
	long double (*l2)(long double, long double);
	double low, high;   /* the first argument's range */
	double low2, high2; /* the second's */
};

static const struct port_function port_functions[] = {
	{"sin", PORT_ONE, sin, 0, sinl, 0, -7, 7, 0, 0},
	{"cos", PORT_ONE, cos, 0, cosl, 0, -7, 7, 0, 0},
	{"tan", PORT_ONE, tan, 0, tanl, 0, -1.5, 1.5, 0, 0},
	{"asin", PORT_ONE, asin, 0, asinl, 0, -1, 1, 0, 0},
	{"acos", PORT_ONE, acos, 0, acosl, 0, -1, 1, 0, 0},
	{"atan", PORT_ONE, atan, 0, atanl, 0, -100, 100, 0, 0},
	{"atan2", PORT_TWO, 0, atan2, 0, atan2l, -100, 100, -100, 100},
	{"exp", PORT_ONE, exp, 0, expl, 0, -80, 80, 0, 0},
	{"exp2", PORT_ONE, exp2, 0, exp2l, 0, -64, 64, 0, 0},
	{"log", PORT_ONE, log, 0, logl, 0, 1e-6, 1e6, 0, 0},
	{"log10", PORT_ONE, log10, 0, log10l, 0, 1e-6, 1e6, 0, 0},
	{"pow", PORT_TWO, 0, pow, 0, powl, 0, 100, -8, 8},
};

struct port_float_function {
	const char *name;
	int arity;
	float (*f1)(float);
	float (*f2)(float, float);
	double (*d1)(double);
	double (*d2)(double, double);
	long double (*l1)(long double);
	long double (*l2)(long double, long double);
	double low, high, low2, high2;
};

static const struct port_float_function port_float_functions[] = {
	{"sinf", PORT_ONE, sinf, 0, sin, 0, sinl, 0, -7, 7, 0, 0},
	{"cosf", PORT_ONE, cosf, 0, cos, 0, cosl, 0, -7, 7, 0, 0},
	{"tanf", PORT_ONE, tanf, 0, tan, 0, tanl, 0, -1.5, 1.5, 0, 0},
	{"expf", PORT_ONE, expf, 0, exp, 0, expl, 0, -80, 80, 0, 0},
	{"logf", PORT_ONE, logf, 0, log, 0, logl, 0, 1e-6, 1e6, 0, 0},
	{"powf", PORT_TWO, 0, powf, 0, pow, 0, powl, 0, 100, -8, 8},
};

#define PORT_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* the doubles or floats that differ, and the most units in the last place */
struct port_differences {
	int doubles, floats;
	long long worst;
};

static void port_compare_answers(struct port_differences *d, double a, double b)
{
	long long units = port_ulps(a, b);
	d->doubles += units != 0;
	d->worst = units > d->worst ? units : d->worst;
	d->floats += (float)a != (float)b;
}

static void port_double_test(const struct port_function *f, int cases)
{
	struct port_differences host = {0, 0, 0}, changed = {0, 0, 0};
	int i;
	for (i = 0; i < cases; i++) {
		volatile double x = port_uniform(f->low, f->high);
		volatile double y = port_uniform(f->low2, f->high2);
		volatile double full, game;
		volatile long double reference;
		port_x87_precision(0x300);
		full = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
		reference = f->arity == PORT_ONE ? f->l1(x) : f->l2(x, y);
		port_x87_precision(0x200);
		game = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
		port_x87_precision(0x300);
		port_compare_answers(&host, full, (double)reference);
		port_compare_answers(&changed, game, full);
	}
	printf("math: %-6s last bits: %6d doubles differ (at most %lld units in the last "
	       "place), %d floats; under 53-bit x87 precision: %6d doubles change (at most "
	       "%lld units), %d floats\n", f->name, host.doubles, host.worst, host.floats,
	       changed.doubles, changed.worst, changed.floats);
}

static void port_float_test(const struct port_float_function *f, int cases)
{
	int i, wrong = 0, other_form = 0, changed = 0;
	for (i = 0; i < cases; i++) {
		volatile float x = (float)port_uniform(f->low, f->high);
		volatile float y = (float)port_uniform(f->low2, f->high2);
		volatile float host, in_double, game;
		volatile long double reference;
		port_x87_precision(0x300);
		host = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
		in_double = (float)(f->arity == PORT_ONE ? f->d1(x) : f->d2(x, y));
		reference = f->arity == PORT_ONE ? f->l1(x) : f->l2(x, y);
		port_x87_precision(0x200);
		game = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
		port_x87_precision(0x300);
		wrong += host != (float)(double)reference;
		other_form += host != in_double;
		changed += game != host;
	}
	printf("math: %-6s the host's own: %6d floats differ from the long double result "
	       "rounded, %6d from the double function rounded to float (port/compat/math.h's "
	       "form); %d change under 53-bit x87 precision\n", f->name, wrong, other_form,
	       changed);
}

static void port_math_test(int cases)
{
	int k;
	printf("math: %d random arguments per function; double results against the host's long "
	       "double result rounded to double, float results after rounding both to float\n", cases);
	for (k = 0; k < PORT_COUNT(port_functions); k++) {
		port_seed = port_first_seed + k;
		port_double_test(&port_functions[k], cases);
	}
	for (k = 0; k < PORT_COUNT(port_float_functions); k++) {
		port_seed = port_float_seed + k;
		port_float_test(&port_float_functions[k], cases);
	}
}

int main(int argc, char **argv)
{
	long long cases = argc > 1 ? strtoll(argv[1], NULL, 10) : port_default_cases;
	port_sort_test();
	port_math_test(cases > 0 && cases <= INT_MAX ? (int)cases : port_default_cases);
	return 0;
}
