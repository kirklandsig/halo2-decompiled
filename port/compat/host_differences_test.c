/* port/compat/host_differences_test.c: short tests of three behaviours of
   the host's C library that differ from the console's, or could
   (port/README.md, "Host differences"): the order the host's own qsort
   leaves equal elements in, the last bits of the math functions, and what
   the game's 53-bit x87 precision does to the double math functions. Each
   prints what it measured, one finding a line; nothing here fails. The
   console's own library code is not read: the tests measure the host, and
   the README says what a player could notice.

   The game no longer meets the first: its qsort is the port's own stable
   sort on every host (port_qsort in msvc_runtime.c, which the runtime test
   checks). The sort test stays as the record of what a host's own qsort
   does, which is why the port has its own. The other two are left as the
   host has them.

   Host code, for the host's own 32-bit ABI: gcc -m32 or clang
   --target=i686-linux-gnu, linked with the math library (probe.py
   --host-differences builds and runs it). An optional argument gives the
   number of random arguments per function (default 200000). */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------
   A small random generator of its own, so every host draws the same
   arguments. */
static unsigned long long port_seed = 258;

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
   1. Sort ties, with the host's own qsort. The game sorts with 13 qsort
   calls; several compare functions return 0 for different elements (the
   lobby's and matchmaking's team compares), and two return 1 or -1 for
   equal priorities whichever comes first, so with a library's qsort equal
   elements end up wherever that library's algorithm leaves them. (The
   game's calls now go to the port's own sort, which keeps them in their
   first order on every host.) */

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

/* compares that never return 0: the AI's tracking candidates (the higher
   priority first, -1 for an equal one) and its prop candidates (the
   higher priority first, 1 for an equal one) */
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

static void port_sort_test(void)
{
	static const int teams[8] = {1, 0, 1, 0, 0, 1, 1, 0};
	struct port_player host[8], other[8], v[40];
	int i, k, round, stable = 0, rounds = 10000, reversed = 0;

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

	/* does the host keep equal elements in their first order? */
	for (round = 0; round < rounds; round++) {
		int count = 2 + (int)(port_random() * 38), ok = 1;
		for (i = 0; i < count; i++) {
			v[i].index = i;
			v[i].team = (int)(port_random() * 4);
		}
		qsort(v, count, sizeof(v[0]), port_compare_team);
		for (i = 1; i < count; i++)
			if (v[i - 1].team == v[i].team && v[i - 1].index > v[i].index)
				ok = 0;
		stable += ok;
	}
	printf("sort: the host's qsort kept equal elements in their first order in %d of %d "
	       "random arrays of 2 to 39 elements with 4 keys\n", stable, rounds);

	/* compares that never return 0: is the first order kept? */
	for (k = 0; k < 2; k++) {
		reversed = 0;
		for (round = 0; round < rounds; round++) {
			int count = 2 + (int)(port_random() * 38), kept = 1;
			for (i = 0; i < count; i++) {
				v[i].index = i;
				v[i].team = (int)(port_random() * 4);
			}
			qsort(v, count, sizeof(v[0]),
			      k ? port_compare_equal_second : port_compare_equal_first);
			for (i = 1; i < count; i++)
				if (v[i - 1].team == v[i].team && v[i - 1].index > v[i].index)
					kept = 0;
			reversed += !kept;
		}
		printf("sort: with a compare that returns %d for equal elements (as the AI's %s "
		       "candidates do), the host's qsort changed their first order in %d of %d "
		       "arrays\n", k ? 1 : -1, k ? "prop" : "tracking", reversed, rounds);
	}
}

/* ------------------------------------------------------------------------
   2 and 3. The math functions. The reference for each double function is
   the host's long double function (11 more bits) rounded to double; a
   float result is compared after rounding both to float, which is what the
   game keeps of nearly every call. */

/* the distance in units in the last place between two doubles */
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

/* the x87 precision control: 0x0 for 24 bits, 0x200 for 53, 0x300 for 64,
   in the hardware's control word (the game's _control87(0x10000, 0x30000)
   is 53 bits) */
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

static void port_math_test(int cases)
{
	int k, i;
	printf("math: %d random arguments per function; double results against the host's long "
	       "double result rounded to double, float results after rounding both to float\n", cases);
	for (k = 0; k < PORT_COUNT(port_functions); k++) {
		const struct port_function *f = &port_functions[k];
		int wrong_double = 0, wrong_float = 0, changed_double = 0, changed_float = 0;
		long long worst = 0, worst_changed = 0;
		port_seed = 258 + k;
		for (i = 0; i < cases; i++) {
			volatile double x = port_uniform(f->low, f->high);
			volatile double y = port_uniform(f->low2, f->high2);
			volatile double full, reference, game;
			volatile long double exact;
			long long d;
			port_x87_precision(0x300);
			full = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
			exact = f->arity == PORT_ONE ? f->l1(x) : f->l2(x, y);
			reference = (double)exact;
			port_x87_precision(0x200);
			game = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
			port_x87_precision(0x300);
			d = port_ulps(full, reference);
			if (d) {
				wrong_double++;
				if (d > worst)
					worst = d;
			}
			if ((float)full != (float)reference)
				wrong_float++;
			d = port_ulps(game, full);
			if (d) {
				changed_double++;
				if (d > worst_changed)
					worst_changed = d;
			}
			if ((float)game != (float)full)
				changed_float++;
		}
		printf("math: %-6s last bits: %6d doubles differ (at most %lld units in the last "
		       "place), %d floats; under 53-bit x87 precision: %6d doubles change (at most "
		       "%lld units), %d floats\n", f->name, wrong_double, worst, wrong_float,
		       changed_double, worst_changed, changed_float);
	}
	for (k = 0; k < PORT_COUNT(port_float_functions); k++) {
		const struct port_float_function *f = &port_float_functions[k];
		int wrong = 0, other_form = 0, changed = 0;
		port_seed = 358 + k;
		for (i = 0; i < cases; i++) {
			volatile float x = (float)port_uniform(f->low, f->high);
			volatile float y = (float)port_uniform(f->low2, f->high2);
			volatile float host, in_double, game;
			volatile long double exact;
			port_x87_precision(0x300);
			host = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
			in_double = (float)(f->arity == PORT_ONE ? f->d1(x) : f->d2(x, y));
			exact = f->arity == PORT_ONE ? f->l1(x) : f->l2(x, y);
			port_x87_precision(0x200);
			game = f->arity == PORT_ONE ? f->f1(x) : f->f2(x, y);
			port_x87_precision(0x300);
			if (host != (float)(double)exact)
				wrong++;
			if (host != in_double)
				other_form++;
			if (game != host)
				changed++;
		}
		printf("math: %-6s the host's own: %6d floats differ from the long double result "
		       "rounded, %6d from the double function rounded to float (port/compat/math.h's "
		       "form); %d change under 53-bit x87 precision\n", f->name, wrong, other_form,
		       changed);
	}
}

int main(int argc, char **argv)
{
	int cases = argc > 1 ? atoi(argv[1]) : 200000;
	port_sort_test();
	port_math_test(cases > 0 ? cases : 200000);
	return 0;
}
