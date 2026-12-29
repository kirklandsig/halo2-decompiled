/* The tests of qsort for msvc_runtime_test.cpp. They hold the port's sort
   against the game's own quicksort, whose order of equal elements it has
   to give too. They also check that every element is still there and that
   the bytes on either side of the array stay intact.
   Start at test_sort for the list of tests. sort_matches_game
   shows how the two sorts get the same inputs and comparisons. */

#include "../../src/base/array_sort.cpp" /* the game's own sort: array_quicksort */

/* An element with its key and the place it had before the sort */
struct sort_item
{
	long key;
	long order;
};

/* A wider element */
struct sort_wide
{
	enum { payload_words = 8 };
	long key;
	long order;
	long payload[payload_words];
};

/* An element of an odd size, with its key and the two bytes of its place */
enum { SORT_ODD_KEY, SORT_ODD_ORDER_LOW, SORT_ODD_ORDER_HIGH, SORT_ODD_BYTES };

/* Give every host the same arrays. Leave rand at its initial seed
   for the runtime's separate sequence test. */
static unsigned long sort_seed = 261;

static unsigned long sort_random(void)
{
	sort_seed = (sort_seed * 1103515245u + 12345u) & 0xffffffffu;
	return sort_seed >> 8;
}

/* ---- the comparisons ---- */

static long sort_calls; /* of sort_by_key */

static int __cdecl sort_by_key(const void *a, const void *b)
{
	long x = ((const sort_item *)a)->key, y = ((const sort_item *)b)->key;
	sort_calls++;
	return x < y ? -1 : x > y;
}

/* Model two ways the AI breaks ties without returning 0. Tracking
   candidates compare as -1 on equal priority. Clump props compare
   as 1 when both priority and existing-prop status match. */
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

/* No order at all: -1, 0 or 1 at random */
static int __cdecl sort_at_random(const void *a, const void *b)
{
	(void)a;
	(void)b;
	return (int)(sort_random() % 3) - 1;
}

/* The lobby's comparison (session_lobby_screen.cpp): the elements are the
   numbers of players, and the key is a player's team. */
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

/* Whether a goes after b, for array_quicksort, by a comparison for qsort, which is the context. */
typedef int (__cdecl *sort_compare)(const void *, const void *);
static bool __stdcall sort_goes_after(const void *a, const void *b, const void *context)
{
	return ((sort_compare)context)(a, b) > 0;
}

/* ---- the arrays ---- */

/* The array that qsort gets lies between two guard zones, which no sort may touch. The game's own sort gets a copy, in the
   array that ends in _game. */
#define SORT_MOST 2000      /* elements of an ordinary array */
#define SORT_WIDE_MOST 600
#define SORT_ODD_MOST 300
#define SORT_GUARD 16       /* elements on each side of an ordinary array */
#define SORT_WIDE_GUARD 2   /* the same for the wide elements */
#define SORT_ODD_GUARD 8    /* bytes on each side of the array with elements of an odd size */
#define SORT_ITEM_GUARD_BYTES (SORT_GUARD * sizeof(sort_item))
#define SORT_GUARD_BYTE 0x5a
static sort_item sort_storage[SORT_GUARD + SORT_MOST + SORT_GUARD];
static sort_item *const sort_array = sort_storage + SORT_GUARD;
static sort_item sort_array_game[SORT_MOST];
static sort_wide sort_wide_storage[SORT_WIDE_GUARD + SORT_WIDE_MOST + SORT_WIDE_GUARD], sort_wide_game[SORT_WIDE_MOST];
static unsigned char sort_odd_storage[SORT_ODD_GUARD + SORT_ODD_BYTES * SORT_ODD_MOST + SORT_ODD_GUARD];
static unsigned char sort_odd_game[SORT_ODD_BYTES * SORT_ODD_MOST];

/* With this many different keys most elements have equals. */
enum { SORT_FEW_KEYS = 4 };

/* Fills the ordinary array with random keys from 0 to SORT_FEW_KEYS - 1, and the guards around it. */
static void sort_fill(long count)
{
	memset(sort_storage, SORT_GUARD_BYTE, SORT_ITEM_GUARD_BYTES);
	memset(sort_array + count, SORT_GUARD_BYTE, SORT_ITEM_GUARD_BYTES);
	for (long i = 0; i < count; i++) {
		sort_array[i].key = (long)(sort_random() % SORT_FEW_KEYS);
		sort_array[i].order = i;
	}
}

/* Whether both guards around the port's array still contain the fill byte. */
static int sort_guard_bytes_whole(const void *array, size_t bytes, size_t guard_bytes)
{
	const unsigned char *before = (const unsigned char *)array - guard_bytes;
	const unsigned char *after = (const unsigned char *)array + bytes;
	for (size_t i = 0; i < guard_bytes; i++)
		if (before[i] != SORT_GUARD_BYTE || after[i] != SORT_GUARD_BYTE)
			return 0;
	return 1;
}

/* Whether both guards around the ordinary array still contain the fill byte. */
static int sort_guards_whole(long count)
{
	return sort_guard_bytes_whole(sort_array, count * sizeof(sort_item), SORT_ITEM_GUARD_BYTES);
}

/* Whether every element of the ordinary array is there once, by the place it had first. */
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

/* A random length for a test array, from least to most, both included. */
static long sort_length(long least, long most)
{
	return least + (long)(sort_random() % (most - least + 1));
}

/* A random length for the ordinary array. Nine of ten have 2 to 39 elements. The tenth can be as long as the game's
   network priority list. */
static long sort_count(long round)
{
	enum { most_of_short = 39 };
	return sort_length(2, round % 10 == 9 ? SORT_MOST : most_of_short);
}

/* ---- the tests ---- */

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

/* Checks the exact order of players within each team after the lobby's
   sort by team. The players start in slot order. */
static void test_sort_teams(void)
{
	long players[8] = {0, 1, 2, 3, 4, 5, 6, 7}, four[4] = {0, 1, 2, 3};
	/* as the console has them */
	static const long sorted[8] = {1, 4, 3, 7, 5, 6, 2, 0}, sorted_four[4] = {1, 3, 2, 0};
	qsort(players, 8, sizeof(long), sort_by_team);
	CHECK(!memcmp(players, sorted, sizeof(sorted)));
	qsort(four, 4, sizeof(long), sort_by_team);
	CHECK(!memcmp(four, sorted_four, sizeof(sorted_four)));
}

/* Compare both sorts byte for byte and check the guards around the port's array.
   Restore the seed between sorts so sort_at_random gives both the same sequence. */
static int sort_matches_game(void *array, void *reference, long count, size_t size, sort_compare compare, size_t guard_bytes)
{
	const size_t bytes = count * size;
	memcpy(reference, array, bytes);
	unsigned long seed = sort_seed;
	array_quicksort(reference, count, size, sort_goes_after, (const void *)compare);
	sort_seed = seed;
	qsort(array, count, size, compare);
	return !memcmp(reference, array, bytes) && sort_guard_bytes_whole(array, bytes, guard_bytes);
}

/* Compare the complete output of both sorts for each comparison.
   Alternate random lengths with the lengths 2 to 8, which the game's
   sort hands to a selection sort. */
static void test_sort_against_game(void)
{
	static const sort_compare compares[4] = {
		sort_by_key, sort_equal_as_less, sort_equal_as_greater, sort_at_random
	};
	for (int kind = 0; kind < 4; kind++) {
		long same = 0, rounds = 14000;
		for (long round = 0; round < rounds; round++) {
			long count = round & 1 ? 2 + round / 2 % 7 : sort_count(round / 2);
			sort_fill(count);
			same += sort_matches_game(sort_array, sort_array_game, count, sizeof(sort_item), compares[kind],
			                          SORT_ITEM_GUARD_BYTES);
		}
		CHECK(same == rounds);
	}
}

/* Sort one random array and return whether every element and both guards survived. */
static int sort_random_array(long count, sort_compare compare)
{
	sort_fill(count);
	qsort(sort_array, count, sizeof(sort_item), compare);
	return sort_elements_whole(count) && sort_guards_whole(count);
}

enum { SORT_RANDOM_ROUNDS = 10000 };

/* Random arrays with few keys are sorted afterwards. Every element is there
   once, and nothing outside the array is written. */
static void test_sort_by_key(void)
{
	long sorted = 0, whole = 0, rounds = SORT_RANDOM_ROUNDS;
	for (long round = 0; round < rounds; round++) {
		long count = sort_count(round);
		int in_order = 1;
		whole += sort_random_array(count, sort_by_key);
		for (long i = 1; i < count; i++)
			if (sort_array[i - 1].key > sort_array[i].key)
				in_order = 0;
		sorted += in_order;
	}
	CHECK(sorted == rounds);
	CHECK(whole == rounds);
}

/* With a comparison that answers at random every element is still there
   once, and nothing outside the array is written. */
static void test_sort_at_random(void)
{
	long whole = 0, rounds = SORT_RANDOM_ROUNDS;
	for (long round = 0; round < rounds; round++)
		whole += sort_random_array(sort_count(round), sort_at_random);
	CHECK(whole == rounds);
}

/* With no element or one the comparison is not called. */
static void test_sort_nothing(void)
{
	sort_fill(1);
	sort_calls = 0;
	qsort(sort_array, 0, sizeof(sort_item), sort_by_key);
	qsort(sort_array, 1, sizeof(sort_item), sort_by_key);
	CHECK(sort_calls == 0 && sort_array[0].order == 0 && sort_guards_whole(1));
}

/* Wide elements move as a whole, to where the game's own sort has them. */
static void test_sort_wide(void)
{
	long right = 0, rounds = 200;
	for (long round = 0; round < rounds; round++) {
		long count = sort_length(100, SORT_WIDE_MOST);
		sort_wide *wide = sort_wide_storage + SORT_WIDE_GUARD;
		memset(sort_wide_storage, SORT_GUARD_BYTE, sizeof(sort_wide_storage));
		for (long i = 0; i < count; i++) {
			wide[i].key = (long)(sort_random() % 7);
			wide[i].order = i;
			for (long k = 0; k < sort_wide::payload_words; k++)
				wide[i].payload[k] = i * 31 + k;
		}
		right += sort_matches_game(wide, sort_wide_game, count, sizeof(sort_wide), sort_by_key,
		                           SORT_WIDE_GUARD * sizeof(sort_wide));
	}
	CHECK(right == rounds);
}

/* Elements of three bytes move as a whole too. */
static void test_sort_odd_size(void)
{
	long right = 0, rounds = 1000;
	for (long round = 0; round < rounds; round++) {
		long count = sort_length(2, SORT_ODD_MOST);
		unsigned char *array = sort_odd_storage + SORT_ODD_GUARD;
		memset(sort_odd_storage, SORT_GUARD_BYTE, sizeof(sort_odd_storage));
		for (long i = 0; i < count; i++) {
			unsigned char *element = array + i * SORT_ODD_BYTES;
			element[SORT_ODD_KEY] = (unsigned char)(sort_random() % 5);
			element[SORT_ODD_ORDER_LOW] = (unsigned char)i;
			element[SORT_ODD_ORDER_HIGH] = (unsigned char)(i >> 8);
		}
		right += sort_matches_game(array, sort_odd_game, count, SORT_ODD_BYTES, sort_by_first_byte, SORT_ODD_GUARD);
	}
	CHECK(right == rounds);
}

static void test_sort(void)
{
	test_sort_longs();
	test_sort_teams();
	test_sort_against_game();
	test_sort_by_key();
	test_sort_at_random();
	test_sort_nothing();
	test_sort_wide();
	test_sort_odd_size();
}
