/* Measure how the host's C library sorts ties and rounds math results.
   Start at port_sort_test for the order of ties. The port sorts as the
   game's own quicksort does (runtime/sort.h), so that every host orders
   ties alike. Start at port_math_test for rounding. It repeats the math
   calls at the game's 53-bit x87 precision.
   host_differences_test.py builds this for 32-bit hosts. The one argument
   is the number of random arguments for each function, if it is not to be
   port_default_cases. Differences are printed for inspection and leave
   the exit status zero. */

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ------------------------------------------------------------------------
   A small random generator of its own, so every host draws the same
   arguments. Each function begins with a seed of its own: the double
   functions from port_first_seed on and the float ones from
   port_float_seed on, in the order of port_functions. */
enum { port_default_cases = 200000, port_first_seed = 258, port_float_seed = 358 };
static unsigned long long port_seed = port_first_seed;

/* Return a random number in [0, 1). Take the upper 53 bits of the
   64-bit seed, as many as a double keeps. */
static double port_random(void)
{
	const double two_to_53 = 9007199254740992.0;
	port_seed = port_seed * 6364136223846793005ULL + 1442695040888963407ULL;
	return (double)(port_seed >> 11) / two_to_53;
}

static double port_uniform(double low, double high)
{
	return low + (high - low) * port_random();
}

/* ------------------------------------------------------------------------
   The order of elements that compare as equal. The lobby sorts players
   by their team alone, and matchmaking has such a comparison too. Two of
   the AI's comparisons never say equal: with the same key they put one
   element first. Measure how often the host changes the order in each
   case. */

/* A player for the lobby's comparison, a candidate for the AI's */
struct port_player {
	int index; /* the place before the sort: the order of joining */
	int team;  /* the key: the team, or the priority */
};

/* the lobby's comparison: by team alone */
static int port_compare_team(const void *a, const void *b)
{
	int x = ((const struct port_player *)a)->team;
	int y = ((const struct port_player *)b)->team;
	return x > y ? 1 : x < y ? -1 : 0;
}

/* The next two stand for the AI's comparisons, which put higher priorities
   first and never return zero. On a tie the one of tracking targets
   returns -1 and the one of props 1, if both props are old or both new.
   (The game also puts an old prop before a new one.) */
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

/* Sort the players with a quicksort that can change the order of ties.
   It uses the middle element as the pivot and swaps elements from
   opposite ends. It represents no particular library.
   The comparison must return zero for equal keys so that the scans
   stop at the pivot or an equal key. Neither AI comparison does this. */
static void port_quicksort(struct port_player *players, int count,
                           int (*compare)(const void *, const void *))
{
	int low = 0, high = count - 1;
	struct port_player pivot, held;
	if (count < 2)
		return;
	pivot = players[count / 2];
	while (low <= high) {
		while (compare(&players[low], &pivot) < 0)
			low++;
		while (compare(&players[high], &pivot) > 0)
			high--;
		if (low <= high) {
			held = players[low];
			players[low] = players[high];
			players[high] = held;
			low++;
			high--;
		}
	}
	port_quicksort(players, high + 1, compare);
	port_quicksort(players + low, count - low, compare);
}

static void port_print_order(const char *what, const struct port_player *v, int count)
{
	int i;
	printf("sort: %s:", what);
	for (i = 0; i < count; i++)
		printf(" %d", v[i].index);
	printf("\n");
}

enum { port_most_players = 39, port_teams = 4 }; /* in the random arrays; the least is two players */

/* Return in how many of so many random arrays the host's qsort preserves the first order within each team. */
static int port_orders_kept(int rounds, int (*compare)(const void *, const void *))
{
	struct port_player v[port_most_players];
	int i, round, kept = 0;
	for (round = 0; round < rounds; round++) {
		int count = 2 + (int)(port_random() * (port_most_players - 1)), ok = 1;
		for (i = 0; i < count; i++) {
			v[i].index = i;
			v[i].team = (int)(port_random() * port_teams);
		}
		qsort(v, count, sizeof(v[0]), compare);
		for (i = 1; i < count; i++)
			if (v[i - 1].team == v[i].team && v[i - 1].index > v[i].index)
				ok = 0;
		kept += ok;
	}
	return kept;
}

/* Prints the order in which the host's qsort leaves a lobby of eight players that it sorts by team alone, and the order that a
   plain quicksort leaves. */
static void port_lobby_test(void)
{
	enum { players = 8 };
	static const int teams[players] = {1, 0, 1, 0, 0, 1, 1, 0};
	struct port_player host[players], other[players];
	int i;

	for (i = 0; i < players; i++) {
		host[i].index = other[i].index = i;
		host[i].team = other[i].team = teams[i];
	}
	qsort(host, players, sizeof(host[0]), port_compare_team);
	port_quicksort(other, players, port_compare_team);
	printf("sort: the lobby's case, players 0 to 7 in join order on teams");
	for (i = 0; i < players; i++)
		printf(" %d", teams[i]);
	printf(", sorted by team:\n");
	port_print_order("  the host's qsort", host, players);
	port_print_order("  a plain quicksort", other, players);
}

static void port_sort_test(void)
{
	static const struct {
		const char *candidates;
		int (*compare)(const void *, const void *);
	} never_equal[] = {{"tracking", port_compare_equal_first}, {"prop", port_compare_equal_second}};
	static const struct port_player anybody;
	const int rounds = 10000;
	int i;

	port_lobby_test();
	printf("sort: the host's qsort kept equal elements in their first order in %d of %d "
	       "random arrays of 2 to %d elements with %d keys\n", port_orders_kept(rounds, port_compare_team), rounds,
	       port_most_players, port_teams);
	for (i = 0; i < PORT_COUNT(never_equal); i++)
		printf("sort: with a compare that returns %d for equal elements (as the AI's %s "
		       "candidates do), the host's qsort changed their first order in %d of %d "
		       "arrays\n", never_equal[i].compare(&anybody, &anybody), never_equal[i].candidates,
		       rounds - port_orders_kept(rounds, never_equal[i].compare), rounds);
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

enum { port_x87_precision_mask = 0x300, port_x87_53_bits = 0x200, port_x87_64_bits = 0x300 };

/* Sets the precision of the x87 unit on 32-bit x86.
   The game selects 53-bit precision with _control87. */
static void port_x87_precision(unsigned short bits)
{
#if defined(__i386__)
	unsigned short word;
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
	word = (unsigned short)((word & ~port_x87_precision_mask) | bits);
	__asm__ __volatile__("fldcw %0" : : "m"(word));
#else
	(void)bits;
#endif
}

/* A function of the C library in its forms for double, long double and float. It takes one argument or two (arity), and has
   the pointers for that number alone. */
enum { PORT_ONE, PORT_TWO };

struct port_function {
	const char *name;
	int arity;
	double (*double1)(double);
	double (*double2)(double, double);
	long double (*long_double1)(long double);
	long double (*long_double2)(long double, long double);
	double low, high;   /* the first argument's range */
	double low2, high2; /* the second's */
	/* Only functions with a float name take part in the second pass. */
	const char *float_name;
	float (*float1)(float);
	float (*float2)(float, float);
};

static const struct port_function port_functions[] = {
	{"sin", PORT_ONE, sin, 0, sinl, 0, -7, 7, 0, 0, "sinf", sinf, 0},
	{"cos", PORT_ONE, cos, 0, cosl, 0, -7, 7, 0, 0, "cosf", cosf, 0},
	{"tan", PORT_ONE, tan, 0, tanl, 0, -1.5, 1.5, 0, 0, "tanf", tanf, 0},
	{"asin", PORT_ONE, asin, 0, asinl, 0, -1, 1, 0, 0},
	{"acos", PORT_ONE, acos, 0, acosl, 0, -1, 1, 0, 0},
	{"atan", PORT_ONE, atan, 0, atanl, 0, -100, 100, 0, 0},
	{"atan2", PORT_TWO, 0, atan2, 0, atan2l, -100, 100, -100, 100},
	{"exp", PORT_ONE, exp, 0, expl, 0, -80, 80, 0, 0, "expf", expf, 0},
	{"exp2", PORT_ONE, exp2, 0, exp2l, 0, -64, 64, 0, 0},
	{"log", PORT_ONE, log, 0, logl, 0, 1e-6, 1e6, 0, 0, "logf", logf, 0},
	{"log10", PORT_ONE, log10, 0, log10l, 0, 1e-6, 1e6, 0, 0},
	{"pow", PORT_TWO, 0, pow, 0, powl, 0, 100, -8, 8, "powf", 0, powf},
};

/* how many answers differ as doubles, how many still do as floats, and the most units in the last place */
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

/* Hold a double function against the long double one, and against itself at the game's precision. */
static void port_double_test(const struct port_function *f, int cases)
{
	struct port_differences host = {0, 0, 0}, changed = {0, 0, 0};
	int i;
	for (i = 0; i < cases; i++) {
		volatile double x = port_uniform(f->low, f->high);
		volatile double y = port_uniform(f->low2, f->high2);
		volatile double full, game;
		volatile long double reference;
		port_x87_precision(port_x87_64_bits);
		full = f->arity == PORT_ONE ? f->double1(x) : f->double2(x, y);
		reference = f->arity == PORT_ONE ? f->long_double1(x) : f->long_double2(x, y);
		port_x87_precision(port_x87_53_bits);
		game = f->arity == PORT_ONE ? f->double1(x) : f->double2(x, y);
		port_x87_precision(port_x87_64_bits);
		port_compare_answers(&host, full, (double)reference);
		port_compare_answers(&changed, game, full);
	}
	printf("math: %-6s last bits: %6d doubles differ (at most %lld units in the last "
	       "place), %d floats; under 53-bit x87 precision: %6d doubles change (at most "
	       "%lld units), %d floats\n", f->name, host.doubles, host.worst, host.floats,
	       changed.doubles, changed.worst, changed.floats);
}

/* Hold a float function against the long double one, against the double one rounded to float, which is how the port's math.h
   makes it, and against itself at the game's precision. */
static void port_float_test(const struct port_function *f, int cases)
{
	int i, wrong = 0, other_form = 0, changed = 0;
	for (i = 0; i < cases; i++) {
		volatile float x = (float)port_uniform(f->low, f->high);
		volatile float y = (float)port_uniform(f->low2, f->high2);
		volatile float host, in_double, game;
		volatile long double reference;
		port_x87_precision(port_x87_64_bits);
		host = f->arity == PORT_ONE ? f->float1(x) : f->float2(x, y);
		in_double = (float)(f->arity == PORT_ONE ? f->double1(x) : f->double2(x, y));
		reference = f->arity == PORT_ONE ? f->long_double1(x) : f->long_double2(x, y);
		port_x87_precision(port_x87_53_bits);
		game = f->arity == PORT_ONE ? f->float1(x) : f->float2(x, y);
		port_x87_precision(port_x87_64_bits);
		wrong += host != (float)(double)reference;
		other_form += host != in_double;
		changed += game != host;
	}
	printf("math: %-6s the host's own: %6d floats differ from the long double result "
	       "rounded, %6d from the double function rounded to float (port/compat/math.h's "
	       "form); %d change under 53-bit x87 precision\n", f->float_name, wrong, other_form,
	       changed);
}

static void port_math_test(int cases)
{
	int k, float_seed = port_float_seed;
	printf("math: %d random arguments per function; double results against the host's long "
	       "double result rounded to double, float results after rounding both to float\n", cases);
	for (k = 0; k < PORT_COUNT(port_functions); k++) {
		port_seed = port_first_seed + k;
		port_double_test(&port_functions[k], cases);
	}
	for (k = 0; k < PORT_COUNT(port_functions); k++) {
		if (!port_functions[k].float_name)
			continue;
		port_seed = float_seed++;
		port_float_test(&port_functions[k], cases);
	}
}

int main(int argc, char **argv)
{
	long long cases = argc > 1 ? strtoll(argv[1], NULL, 10) : port_default_cases;
	port_sort_test();
	port_math_test(cases > 0 && cases <= INT_MAX ? (int)cases : port_default_cases);
	return 0;
}
