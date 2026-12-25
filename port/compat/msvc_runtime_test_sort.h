/* port/compat/msvc_runtime_test_sort.h: the part of msvc_runtime_test.cpp for qsort, which is the runtime's own on every
   host. */

#include "../../src/array_sort.cpp" /* the game's own sort, against which the port's is held */

/* an element with its key and the place it had before the sort */
struct sort_item
{
	long key;
	long order;
};

/* a wider element, sorted through the heap's room when there are many */
struct sort_wide
{
	long key;
	long order;
	long payload[8];
};

/* the test's own generator, so every host sorts the same arrays (and the
   rand check below still starts from rand's first value) */
static unsigned long sort_seed = 261;

static unsigned long sort_random(void)
{
	sort_seed = (sort_seed * 1103515245u + 12345u) & 0xffffffffu;
	return sort_seed >> 8;
}

static long sort_calls;

static int __cdecl sort_by_key(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	sort_calls++;
	return x < y ? -1 : x > y;
}

/* compare functions that never answer 0, as two of the game's: -1 for
   equal keys (the AI's tracking candidates), 1 for equal keys (its prop
   candidates) */
static int __cdecl sort_equal_as_less(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	return x > y ? 1 : -1;
}

static int __cdecl sort_equal_as_greater(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	return x < y ? -1 : 1;
}

/* no order at all: -1, 0 or 1 at random */
static int __cdecl sort_at_random(const void *a, const void *b)
{
	(void)a;
	(void)b;
	return (int)(sort_random() % 3) - 1;
}

/* the lobby's compare: the elements are player indices, the key is the
   player's team (session_lobby_screen.cpp) */
static const char sort_teams[8] = {1, 0, 1, 0, 0, 1, 1, 0};

static int __cdecl sort_by_team(const void *a, const void *b)
{
	char x = sort_teams[*(const long *)a], y = sort_teams[*(const long *)b];
	return x > y ? 1 : x < y ? -1 : 0;
}

static int __cdecl sort_by_first_byte(const void *a, const void *b)
{
	unsigned char x = *(const unsigned char *)a, y = *(const unsigned char *)b;
	return x < y ? -1 : x > y;
}

/* the game's own sort, made after the console's library's
   (src/array_sort.cpp): of up to eight elements it leaves the order that
   the library does. Its compare function says whether one goes after
   another, so the test's function goes along as the sort's context */
typedef int (__cdecl *sort_compare)(const void *, const void *);
static bool __stdcall sort_goes_after(const void *a, const void *b, const void *context)
{
	return ((sort_compare)context)(a, b) > 0;
}

/* the array under test lies between two guard zones, which no sort may
   touch */
#define SORT_MOST 2000
#define SORT_GUARD 16
static sort_item sort_storage[SORT_GUARD + SORT_MOST + SORT_GUARD];
static sort_item *const sort_array = sort_storage + SORT_GUARD;
static sort_wide sort_wide_storage[2 + 600 + 2];
static unsigned char sort_bytes[8 + 3 * 300 + 8];

static void sort_fill(long count, long keys)
{
	for (long i = 0; i < SORT_GUARD; i++) {
		sort_storage[i].key = sort_storage[i].order = 0x5a5a5a5a;
		sort_array[count + i].key = sort_array[count + i].order = 0x5a5a5a5a;
	}
	for (long i = 0; i < count; i++) {
		sort_array[i].key = (long)(sort_random() % (unsigned long)keys);
		sort_array[i].order = i;
	}
}

static int sort_guards_whole(long count)
{
	for (long i = 0; i < SORT_GUARD; i++)
		if (sort_storage[i].key != 0x5a5a5a5a || sort_storage[i].order != 0x5a5a5a5a ||
		    sort_array[count + i].key != 0x5a5a5a5a || sort_array[count + i].order != 0x5a5a5a5a)
			return 0;
	return 1;
}

/* every element of the array is there once (by its first place) */
static int sort_elements_whole(long count)
{
	static char seen[SORT_MOST];
	memset(seen, 0, sizeof(seen));
	for (long i = 0; i < count; i++) {
		long order = sort_array[i].order;
		if (order < 0 || order >= count || seen[order])
			return 0;
		seen[order] = 1;
	}
	return 1;
}

/* a count for one random array: mostly short, as the game's lists are, and
   one in ten up to the longest (the network priority list's 2,000) */
static long sort_count(long round)
{
	return 2 + (long)(sort_random() % (round % 10 == 9 ? SORT_MOST - 1 : 38));
}

static int __cdecl compare_longs(const void *a, const void *b)
{
	long x = *(const long *)a, y = *(const long *)b;
	return x < y ? -1 : x > y;
}

static void test_sort_longs(void)
{
	long values[5] = {5, -3, 9, 0, 2};
	qsort(values, 5, sizeof(long), compare_longs);
	CHECK(values[0] == -3 && values[1] == 0 && values[2] == 2 && values[3] == 5 && values[4] == 9);
}

/* the lobby's case: players 0 to 7 in join order on teams 1 0 1 0 0 1
   1 0, sorted by team; and the first four of them, two on each side */
static void test_sort_teams(void)
{
	long players[8] = {0, 1, 2, 3, 4, 5, 6, 7}, four[4] = {0, 1, 2, 3};
	static const long sorted[8] = {1, 4, 3, 7, 5, 6, 2, 0}, sorted_four[4] = {1, 3, 2, 0};
	qsort(players, 8, sizeof(long), sort_by_team);
	CHECK(!memcmp(players, sorted, sizeof(sorted)));
	qsort(four, 4, sizeof(long), sort_by_team);
	CHECK(!memcmp(four, sorted_four, sizeof(sorted_four)));
}

/* up to eight elements: the order the game's own sort leaves, with every
   kind of compare function the game has, one without any order among
   them */
static void test_sort_few(void)
{
	static const sort_compare compares[4] = {sort_by_key, sort_equal_as_less, sort_equal_as_greater, sort_at_random};
	static sort_item theirs[8];
	for (int kind = 0; kind < 4; kind++) {
		long same = 0, rounds = 7000;
		for (long round = 0; round < rounds; round++) {
			long count = 2 + round % 7;
			unsigned long seed;
			sort_fill(count, 4);
			memcpy(theirs, sort_array, count * sizeof(sort_item));
			seed = sort_seed;
			array_quicksort(theirs, count, sizeof(sort_item), sort_goes_after, (const void *)compares[kind]);
			sort_seed = seed;
			qsort(sort_array, count, sizeof(sort_item), compares[kind]);
			same += !memcmp(theirs, sort_array, count * sizeof(sort_item)) && sort_guards_whole(count);
		}
		CHECK(same == rounds);
	}
}

/* random arrays with few keys: sorted, equal elements of more than eight
   in their first order, every element there once, nothing outside the
   array written */
static void test_sort_by_key(void)
{
	long sorted = 0, stable = 0, whole = 0, rounds = 10000;
	for (long round = 0; round < rounds; round++) {
		long count = sort_count(round);
		int in_order = 1, kept = 1;
		sort_fill(count, 4);
		qsort(sort_array, count, sizeof(sort_item), sort_by_key);
		for (long i = 1; i < count; i++) {
			if (sort_array[i - 1].key > sort_array[i].key)
				in_order = 0;
			if (count > 8 && sort_array[i - 1].key == sort_array[i].key &&
			    sort_array[i - 1].order > sort_array[i].order)
				kept = 0;
		}
		sorted += in_order;
		stable += kept;
		whole += sort_elements_whole(count) && sort_guards_whole(count);
	}
	CHECK(sorted == rounds);
	CHECK(stable == rounds);
	CHECK(whole == rounds);
}

/* more than eight: a compare that answers -1 for equal elements keeps
   their first order, and one that answers 1 reverses it exactly: the
   compare function gets the earlier element first, on every host */
static void test_sort_without_equals(void)
{
	long kept = 0, reversed = 0, rounds = 10000;
	for (long round = 0; round < rounds; round++) {
		long count = 9 + sort_count(round) % (SORT_MOST - 9);
		int first_order = 1, last_order = 1;
		sort_fill(count, 4);
		qsort(sort_array, count, sizeof(sort_item), sort_equal_as_less);
		for (long i = 1; i < count; i++)
			if (sort_array[i - 1].key > sort_array[i].key ||
			    (sort_array[i - 1].key == sort_array[i].key &&
			     sort_array[i - 1].order > sort_array[i].order))
				first_order = 0;
		kept += first_order && sort_guards_whole(count);
		sort_fill(count, 4);
		qsort(sort_array, count, sizeof(sort_item), sort_equal_as_greater);
		for (long i = 1; i < count; i++)
			if (sort_array[i - 1].key > sort_array[i].key ||
			    (sort_array[i - 1].key == sort_array[i].key &&
			     sort_array[i - 1].order < sort_array[i].order))
				last_order = 0;
		reversed += last_order && sort_guards_whole(count);
	}
	CHECK(kept == rounds);
	CHECK(reversed == rounds);
}

/* a compare that answers at random: every element is still there once
   and nothing outside the array is written */
static void test_sort_at_random(void)
{
	long whole = 0, rounds = 10000;
	for (long round = 0; round < rounds; round++) {
		long count = sort_count(round);
		sort_fill(count, 4);
		qsort(sort_array, count, sizeof(sort_item), sort_at_random);
		whole += sort_elements_whole(count) && sort_guards_whole(count);
	}
	CHECK(whole == rounds);
}

/* no elements, or one: the compare function is not called */
static void test_sort_nothing(void)
{
	sort_fill(1, 4);
	sort_calls = 0;
	qsort(sort_array, 0, sizeof(sort_item), sort_by_key);
	qsort(sort_array, 1, sizeof(sort_item), sort_by_key);
	CHECK(sort_calls == 0 && sort_array[0].order == 0 && sort_guards_whole(1));
}

/* wide elements, enough of them that the merge's room comes from the
   heap: whole elements move, in a stable order */
static void test_sort_wide(void)
{
	long right = 0, rounds = 200;
	for (long round = 0; round < rounds; round++) {
		long count = 100 + (long)(sort_random() % 501);
		sort_wide *wide = sort_wide_storage + 2;
		int ok = 1;
		memset(sort_wide_storage, 0x5a, sizeof(sort_wide_storage));
		for (long i = 0; i < count; i++) {
			wide[i].key = (long)(sort_random() % 7);
			wide[i].order = i;
			for (long k = 0; k < 8; k++)
				wide[i].payload[k] = i * 31 + k;
		}
		qsort(wide, count, sizeof(sort_wide), sort_by_key);
		for (long i = 0; i < count; i++) {
			if (i && (wide[i - 1].key > wide[i].key ||
			          (wide[i - 1].key == wide[i].key && wide[i - 1].order > wide[i].order)))
				ok = 0;
			for (long k = 0; k < 8; k++)
				if (wide[i].payload[k] != wide[i].order * 31 + k)
					ok = 0;
		}
		for (long i = 0; i < 2 * (long)sizeof(sort_wide); i++)
			if (((unsigned char *)sort_wide_storage)[i] != 0x5a ||
			    ((unsigned char *)(wide + count))[i] != 0x5a)
				ok = 0;
		right += ok;
	}
	CHECK(right == rounds);
}

/* elements of an odd size (3 bytes: a key and a 16-bit place): up to eight
   as the game's own sort leaves them, more in a stable order */
static void test_sort_odd_size(void)
{
	long right = 0, rounds = 1000;
	for (long round = 0; round < rounds; round++) {
		long count = 2 + (long)(sort_random() % 299);
		unsigned char *bytes = sort_bytes + 8, theirs[24];
		int ok = 1;
		if (round < 70)
			count = 2 + round % 7;
		memset(sort_bytes, 0x5a, sizeof(sort_bytes));
		for (long i = 0; i < count; i++) {
			bytes[i * 3] = (unsigned char)(sort_random() % 5);
			bytes[i * 3 + 1] = (unsigned char)i;
			bytes[i * 3 + 2] = (unsigned char)(i >> 8);
		}
		if (count <= 8) {
			memcpy(theirs, bytes, count * 3);
			array_quicksort(theirs, count, 3, sort_goes_after, (const void *)sort_by_first_byte);
		}
		qsort(bytes, count, 3, sort_by_first_byte);
		if (count <= 8)
			ok = !memcmp(theirs, bytes, count * 3);
		for (long i = 1; i < count && count > 8; i++) {
			long before = bytes[i * 3 - 2] | bytes[i * 3 - 1] << 8;
			long after = bytes[i * 3 + 1] | bytes[i * 3 + 2] << 8;
			if (bytes[i * 3 - 3] > bytes[i * 3] || (bytes[i * 3 - 3] == bytes[i * 3] && before > after))
				ok = 0;
		}
		for (long i = 0; i < 8; i++)
			if (sort_bytes[i] != 0x5a || bytes[count * 3 + i] != 0x5a)
				ok = 0;
		right += ok;
	}
	CHECK(right == rounds);
}

static void test_sort(void)
{
	test_sort_longs();
	test_sort_teams();
	test_sort_few();
	test_sort_by_key();
	test_sort_without_equals();
	test_sort_at_random();
	test_sort_nothing();
	test_sort_wide();
	test_sort_odd_size();
}
