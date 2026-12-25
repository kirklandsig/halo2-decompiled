/* port/compat/not_x86/arm64_test.c: the other side of arm64_test.py: ordinary 64-bit C, as the port's own files would be.
   It calls arm64_test_game.cpp and one file of the game (src/array_sort.cpp), and they call it. low_memory.c puts what
   it hands over below 4 GB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arm64_test.h"

static int checks, failures;

static void check(const char *what, int good)
{
	checks++;
	failures += !good;
	printf("%s %s\n", good ? "ok  " : "FAIL", what);
}

#define LOW(pointer) ((uint32_t)(uintptr_t)(pointer))
#define HIGH(type, address) ((type *)(uintptr_t)(address))

int game_pointer_size(void);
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
/* src/array_sort.cpp, by its C++ names */
typedef _Bool compare_function(const void *a, const void *b, const void *context);
void array_quicksort(void *elements, unsigned int count, unsigned int size, compare_function *compare, const void *context)
	__asm__("?array_quicksort~~YAXPAXKKP6A_NPBX11~Z1~Z");

void c_take(struct test_values *out, TEST_VALUES)
{
	struct test_values v = { h, f, i, l, j, c, LOW(k), { a, b, d, e, g }, m };
	*out = v;
}

int c_sum(const struct test_record *record)
{
	int sum = 0;
	for (; record; record = HIGH(const struct test_record, record->next))
		sum += record->key + *HIGH(const char, record->text);
	return sum;
}

/* 64-bit C may leave anything above a narrow result, and above a narrow value that it hands over */
__asm__(".text\n"
	".globl c_dirty_bool, c_dirty_short, c_dirty_byte, dirty_index\n"
	"c_dirty_bool: cmp w0, #0\n cset w0, ne\n movk w0, #0xabcd, lsl #16\n movk x0, #0x1234, lsl #32\n ret\n"
	"c_dirty_short: movk w0, #0x7777, lsl #16\n ret\n"
	"c_dirty_byte: and w0, w0, #0xff\n orr w0, w0, #0xff00\n ret\n"
	/* game_index(numbers, index, twice) with the other bits of each register set */
	"dirty_index: movk x1, #0x5a5a, lsl #48\n and w2, w2, #1\n orr w2, w2, #0xff00\n b game_index\n");
int dirty_index(const int *numbers, int index, _Bool twice);

static _Bool by_key(const void *a, const void *b, const void *context)
{
	++*(int *)HIGH(int, *(const uint32_t *)context);
	return ((const struct test_record *)a)->key > ((const struct test_record *)b)->key; /* whether a comes after b */
}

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
		sizeof(void *) == 8 && sizeof(struct test_record) == 12 && game_pointer_size() == 4 + 16 * 12);
	check("memory, a variable on the stack and a function lie below 4 GB", (uintptr_t)records >> 32 == 0 &&
		(uintptr_t)&here >> 32 == 0 && (uintptr_t)by_key >> 32 == 0 && records);
}

static void sorting(struct test_record *records)
{
	int i, called = 0, sorted = 1;
	uint32_t context = LOW(&called);
	for (i = 0; i < 1000; i++)
		records[i].key = (i * 7919) % 1009, records[i].next = LOW(&records[i]);
	array_quicksort(records, 1000, sizeof *records, by_key, &context);
	for (i = 1; i < 1000; i++)
		sorted = sorted && records[i - 1].key <= records[i].key;
	check("a file of the game's own sorts 1000 records in low memory and calls a C function through a pointer", sorted && called > 1000);
}

static void values_one_by_one(void)
{
	static const struct test_values sent = { -2.25, -0x123456789all, -5, 1 << 30, 0xfffffff0u, 0.1f, 0x89abcdefu,
		{ 1, -100, 200, -30000, 60000 }, -77 };
	struct test_values got[4];
	const int numbers[4] = { 1, 20, 300, 4000 };
	memset(got, 0, sizeof got);
	game_take(&got[0], 1, -100, 0.1f, 200, -30000, sent.whole8, 60000, sent.real8, -5, sent.count, HIGH(void, sent.address), 1 << 30, -77);
	check("13 values of each kind from C to the game, in registers and on the stack", !memcmp(&got[0], &sent, sizeof sent));
	game_hand_on(&got[1], NULL, &sent);
	check("the same from the game to C", !memcmp(&got[1], &sent, sizeof sent));
	game_hand_on(&got[2], c_take, &sent);
	check("the same through a pointer from C", !memcmp(&got[2], &sent, sizeof sent));
	game_take_address()(&got[3], 1, -100, 0.1f, 200, -30000, sent.whole8, 60000, sent.real8, -5, sent.count, HIGH(void, sent.address),
		1 << 30, -77);
	check("the same through a pointer from the game", !memcmp(&got[3], &sent, sizeof sent));
	check("a narrow result with other bits above it", game_narrow_results(0x300) == 1 + 2 && game_narrow_results(-2) == 1 + 2 + 4 * 254);
	check("narrow values and an index with other bits above them", dirty_index(numbers, 2, 0) == 300 && dirty_index(numbers, 3, 1) == 8000);
}

static void lists(struct test_record *records)
{
	int from_thread = 0;
	pthread_t other;
	records[0].key = 5, records[0].next = LOW(&records[1]), records[0].text = LOW(strcpy(malloc(4), "A"));
	records[1].key = 6, records[1].next = 0, records[1].text = LOW("B");
	check("the game walks a list that C made", game_sum(&records[0]) == 5 + 6 + 'A' + 'B');
	check("C walks a list of the game's data", c_sum(game_records()) == 1 + 3 + 'a' + 'c');
	check("C walks a list on the game's stack", game_sum_of_own_stack() == 30 + 3 + 'x' + 'y' + 'c');
	pthread_create(&other, NULL, thread, &from_thread);
	pthread_join(other, NULL);
	check("the same in another thread", from_thread == 30 + 3 + 'x' + 'y' + 'c');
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
	uint32_t values[8];
	double real = 2;
	long long whole = 3;
	char here;
	values[0] = 1;
	memcpy(&values[2], &real, 8);
	memcpy(&values[4], &whole, 8);
	values[6] = LOW("A");
	check("any number of values from C, at one address", game_values("idlp", LOW(values)) == ((1 * 3 + 2) * 3 + 3) * 3 + 'A');
	check("any number of values within the game", game_values_call() == ((((1 * 3 + 2) * 3 + 3) * 3 + 'A') * 3 + 5) * 3 + 6);
	check("any number of values from the game to the C runtime", game_print("text", &here) > 20);
}

static void before_main(void)
{
	uint32_t *object = game_object();
	int (*get)(void *, int) = (int (*)(void *, int))(uintptr_t)HIGH(uint32_t, object[0])[0];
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
	struct test_record *records = calloc(1000, sizeof *records);
	setvbuf(stdout, NULL, _IONBF, 0);
	memory_and_sizes(records);
	sorting(records);
	values_one_by_one();
	lists(records);
	records_by_value();
	any_number_of_values();
	before_main();
	as_on_a_pc();
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}
