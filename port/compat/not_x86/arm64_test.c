/* Tests calls between native AArch64 C and game code with four-byte pointers.
   Start at main for the list of checks. arm64_test_game.cpp and the game's
   array sort call back into C using memory and stacks below 4 GB.
   The tests also check stack reuse, x86 shifts and float conversions,
   and access to volatile values at odd addresses. */
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arm64_test.h"

enum { record_count = 1000 };
static int checks, failures;

static void check(const char *what, int good)
{
	checks++;
	failures += !good;
	printf("%s %s\n", good ? "ok  " : "FAIL", what);
}

#define address32(pointer) ((uint32_t)(uintptr_t)(pointer))
#define native_pointer(type, address) ((type *)(uintptr_t)(address))

int game_pointer_and_record_sizes(void);
int game_compare(const void *, const void *, unsigned long long);
void game_take(struct test_values *out, TEST_VALUES);
typedef void take_function(struct test_values *out, TEST_VALUES);
void game_hand_on(struct test_values *out, take_function *to, const struct test_values *v);
take_function *game_take_address(void);
int game_narrow_results(int value);
int game_index(const int *numbers, int index, _Bool twice);
int game_sum(const struct test_record *record);
struct test_record *game_records(void);
int game_sum_of_own_stack(void);
double game_half(float value) __asm__("?game_half~~YAMM~Z");
double game_half_and_one(float value) __asm__("?game_half_and_one~~YAMM~Z");
struct test_three game_three(struct test_three a, float by);
int game_two(int a_a, int a_b, int b); /* the game's side takes the record's words one by one */
void game_ten(struct test_ten *result, int first); /* and writes a record where a first pointer says */
int game_values(const char *kinds, uint32_t values) __asm__("port_values_game_values"); /* any number of values: at one address */
int game_values_call(void);
int game_print(const char *text, const void *address);
void *game_object(void);
int game_order(void);
int game_shift(int value, int count);
int game_float_to_int(float value);
unsigned int game_float_to_unsigned(float value);
int game_odd_volatile(char *at);
/* src/base/array_sort.cpp, by its C++ names */
typedef _Bool compare_function(const void *a, const void *b, const void *context);
void array_quicksort(void *elements, unsigned int count, unsigned int size, compare_function *compare, const void *context)
	__asm__("?array_quicksort~~YAXPAXKKP6A_NPBX11~Z1~Z");

void c_take(struct test_values *out, TEST_VALUES)
{
	struct test_values v = { real8, whole8, whole, before_last, count, real4, address32(address),
		{ flag, signed_byte, unsigned_byte, signed_short, unsigned_short }, last };
	*out = v;
}

float c_half(float value) { return value / 2; }

int c_sum(const struct test_record *record)
{
	int sum = 0;
	for (; record; record = native_pointer(const struct test_record, record->next))
		sum += record->key + *native_pointer(const char, record->text);
	return sum;
}

/* Test that the game ignores unused upper bits in arguments and results.
   The three c_dirty functions set extra bits above their return values.
   dirty_index sets them above two arguments before calling game_index.
   The 64-bit C calling convention allows these bits to have any value. */
__asm__(".text\n"
	".globl c_dirty_bool, c_dirty_short, c_dirty_byte, dirty_index\n"
	"c_dirty_bool: cmp w0, #0\n cset w0, ne\n movk w0, #0xabcd, lsl #16\n movk x0, #0x1234, lsl #32\n ret\n"
	"c_dirty_short: movk w0, #0x7777, lsl #16\n ret\n"
	"c_dirty_byte: and w0, w0, #0xff\n orr w0, w0, #0xff00\n ret\n"
	/* game_index(numbers, index, twice) with extra bits set above index and twice */
	"dirty_index: movk x1, #0x5a5a, lsl #48\n and w2, w2, #1\n orr w2, w2, #0xff00\n b game_index\n");
int dirty_index(const int *numbers, int index, _Bool twice);

static _Bool by_key(const void *a, const void *b, const void *context)
{
	++*native_pointer(int, *(const uint32_t *)context);
	return ((const struct test_record *)a)->key > ((const struct test_record *)b)->key; /* whether a comes after b */
}

enum { stack_sum = 30 + 3 + 'x' + 'y' + 'c' };

static void *thread(void *argument)
{
	*(int *)argument = game_sum_of_own_stack();
	return NULL;
}

static void memory_and_sizes(struct test_record *records)
{
	int here = 0;
	check("the game passes only the low word of a length", !game_compare("ax", "ay", 0x100000001ull));
	check("a pointer has 8 bytes here and 4 in the game's code, a record 12 on both sides",
		sizeof(void *) == 8 && sizeof(struct test_record) == 12 && game_pointer_and_record_sizes() == pack_test_sizes(4, 12));
	check("memory, a variable on the stack and a function lie below 4 GB", (uintptr_t)records >> 32 == 0 &&
		(uintptr_t)&here >> 32 == 0 && (uintptr_t)by_key >> 32 == 0 && records);
}

static void sorting(struct test_record *records)
{
	int i, called = 0, sorted = 1;
	uint32_t context = address32(&called);
	for (i = 0; i < record_count; i++)
	{
		records[i].key = (i * 7919) % 1009;
		records[i].next = address32(&records[i]);
	}
	array_quicksort(records, record_count, sizeof *records, by_key, &context);
	for (i = 1; i < record_count; i++)
		sorted = sorted && records[i - 1].key <= records[i].key;
	check("a file of the game's own sorts 1000 records in low memory and calls a C function through a pointer", sorted && called > record_count);
}

static void values_one_by_one(void)
{
	static const struct test_values sent = { -2.25, -0x123456789all, -5, 1 << 30, 0xfffffff0u, 0.1f, 0x89abcdefu,
		{ 1, -100, 200, -30000, 60000 }, -77 };
	struct test_values got[4];
	const int numbers[4] = { 1, 20, 300, 4000 };

#define SENT_ARGUMENTS sent.narrow[0], sent.narrow[1], sent.real4, sent.narrow[2], sent.narrow[3], sent.whole8, \
	sent.narrow[4], sent.real8, sent.whole, sent.count, native_pointer(void, sent.address), sent.before_last, sent.last
	memset(got, 0, sizeof got);
	game_take(&got[0], SENT_ARGUMENTS);
	check("13 values of each kind from C to the game, in registers and on the stack", !memcmp(&got[0], &sent, sizeof sent));
	game_hand_on(&got[1], NULL, &sent);
	check("the same from the game to C", !memcmp(&got[1], &sent, sizeof sent));
	game_hand_on(&got[2], c_take, &sent);
	check("the same through a pointer from C", !memcmp(&got[2], &sent, sizeof sent));
	game_take_address()(&got[3], SENT_ARGUMENTS);
#undef SENT_ARGUMENTS
	check("the same through a pointer from the game", !memcmp(&got[3], &sent, sizeof sent));
	/* Both inputs give 1 for true and 2 for a matching signed short.
	   Add four times the low byte, 0 for 0x300 and 254 for -2. */
	check("a narrow result with other bits above it",
		game_narrow_results(0x300) == 1 + 2 && game_narrow_results(-2) == 1 + 2 + 4 * 254);
	check("narrow values and an index with other bits above them", dirty_index(numbers, 2, 0) == 300 && dirty_index(numbers, 3, 1) == 8000);
}

static void lists(struct test_record *records)
{
	char *text = malloc(sizeof("A"));
	if (!text)
	{
		check("allocate the list text", 0);
		return;
	}
	records[0] = (struct test_record){5, address32(&records[1]), address32(strcpy(text, "A"))};
	records[1] = (struct test_record){6, 0, address32("B")};
	check("the game walks a list that C made", game_sum(&records[0]) == 5 + 6 + 'A' + 'B');
	check("C walks a list of the game's data", c_sum(game_records()) == 1 + 3 + 'a' + 'c');
	check("C walks a list on the game's stack", game_sum_of_own_stack() == stack_sum);
	free(text);
}

/* A standalone link has 256 MB for all stacks. Keep one worker alive
   while the others use more than that in succession. */
static pthread_mutex_t hold = PTHREAD_MUTEX_INITIALIZER;

static void *held_thread(void *argument)
{
	pthread_mutex_lock(&hold);
	pthread_mutex_unlock(&hold);
	return thread(argument);
}

static void stack_reuse(void)
{
	pthread_t held, other;
	enum { runs = 300 };
	int i, first = 0, sum;
	pthread_mutex_lock(&hold);
	if (pthread_create(&held, NULL, held_thread, &first))
	{
		pthread_mutex_unlock(&hold);
		check("start the waiting thread", 0);
		return;
	}
	for (i = 0; i < runs; i++)
	{
		sum = 0;
		if (pthread_create(&other, NULL, thread, &sum))
			break;
		if (pthread_join(other, NULL))
			exit(1);
		if (sum != stack_sum)
			break;
	}
	pthread_mutex_unlock(&hold);
	if (pthread_join(held, NULL))
		exit(1);
	check("reuse joined stacks while another thread still owns its stack", i == runs && first == stack_sum);
}

static sem_t finished;

static void *detached_thread(void *unused)
{
	if (sem_post(&finished))
		exit(1);
	return unused;
}

/* Test both ways the port detaches a thread. Wait for each to run so
   that a backlog of live threads cannot exhaust the stack area. */
static void detached_stacks(void)
{
	enum { runs = 300 };
	pthread_attr_t attr;
	if (sem_init(&finished, 0, 0) || pthread_attr_init(&attr) ||
		pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED))
		exit(1);
	int i;
	for (i = 0; i < runs; i++)
	{
		pthread_t other;
		if (pthread_create(&other, i % 2 ? &attr : NULL, detached_thread, NULL))
			break;
		if (!(i % 2) && pthread_detach(other))
			exit(1);
		if (sem_wait(&finished))
			exit(1);
	}
	pthread_attr_destroy(&attr);
	sem_destroy(&finished);
	check("reuse detached stacks after their threads finish", i == runs);
}

static void returned_floats(void)
{
	check("a float of a C++ function, a double here", game_half(5) == 2.5);
	check("a float of a C function, and of a C++ function that calls it", game_half_and_one(5) == 3.5);
}

static void records_by_value(void)
{
	struct test_three three = { 1, 2, 3 };
	struct test_ten ten;
	three = game_three(three, 2.5f);
	check("a record of floats by value, there and back", three.x == 2.5f && three.y == 5 && three.z == 7.5f);
	check("a record of whole numbers by value, as its words", game_two(1, 2, 3) == 123);
	game_ten(&ten, 40);
	check("a returned record, through a first pointer", ten.a[0] == 40 && ten.a[9] == 49);
}

static void any_number_of_values(void)
{
	/* The double starts on an eight-byte boundary. Both it and the long long take two words. */
	enum
	{
		int_word = 0, padding_word, double_word,
		long_long_word = double_word + 2,
		pointer_word = long_long_word + 2,
		trailing_padding_word, word_count
	};
	uint32_t values[word_count];
	double real = 2;
	long long whole = 3;
	char here;
	values[int_word] = 1;
	memcpy(&values[double_word], &real, sizeof(real));
	memcpy(&values[long_long_word], &whole, sizeof(whole));
	values[pointer_word] = address32("A");
	const int first_four_total = ((1 * 3 + 2) * 3 + 3) * 3 + 'A';
	check("any number of values from C, at one address", game_values("idlp", address32(values)) == first_four_total);
	check("any number of values within the game", game_values_call() == (first_four_total * 3 + 5) * 3 + 6);
	check("any number of values from the game to the C runtime", game_print("text", &here) > 20);
}

static void before_main(void)
{
	uint32_t *object = game_object();
	const uint32_t *table = native_pointer(const uint32_t, object[0]);
	typedef int native_table_getter(void *, int);
	native_table_getter *get = native_pointer(native_table_getter, table[0]);
	check("an object made before main, its table of 4-byte addresses, a call through it", get(object, 5) == 48 && object[1] == 42);
	check("a variable set before main", game_order() == 200);
}

static void as_on_a_pc(void)
{
	char odd[16];
	check("shifts by more than 31, as on a PC", game_shift(0x40000001, 33) == (int)(0x80000002u ^ 0x20000000u) && game_shift(8, 32) == 0 &&
		game_shift(-8, -1) == -1);
	check("floats out of an integer's range, as on a PC", game_float_to_int(3e9f) == INT32_MIN && game_float_to_int(-3e9f) == INT32_MIN &&
		game_float_to_unsigned(-1) == 0xffffffffu && game_float_to_unsigned(3e9f) == 3000000000u);
	check("volatile values at odd addresses", game_odd_volatile(odd) == 0x12345678 + 0x55);
}

int main(void)
{
	struct test_record *records = calloc(record_count, sizeof *records);
	setvbuf(stdout, NULL, _IONBF, 0);
	memory_and_sizes(records);
	if (!records)
		return 1;
	sorting(records);
	values_one_by_one();
	lists(records);
	free(records);
	stack_reuse();
	detached_stacks();
	returned_floats();
	records_by_value();
	any_number_of_values();
	before_main();
	as_on_a_pc();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
