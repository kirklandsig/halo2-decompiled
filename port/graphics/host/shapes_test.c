/* port/graphics/host/shapes_test.c: the list of a run's shapes kept for
   the next run (graphics_shapes.c), a host C test of test.py's
   (one folder down, so port/link.py, which links every C file one level
   under port/, never takes it into the game). Runs one after another on
   one file: what a run adds comes back in the next one's order (the last
   run's first, each as that run first used it, then the older ones'); at
   most the room asked for; a file cut off in the middle of an entry, or
   with a byte of an entry changed, gives the rest and is mended; a file of
   another record size is begun again; a file that is something else is
   left as it was; and random runs against a plain model of the list. Each
   check prints "PASS shapes <what>" or "FAIL shapes <what>"; the counts
   follow on a line of their own. The file is SHAPES_TEST_FILE's. */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../graphics.h"

#define TEST_BYTES 48                    /* a record here */
#define TEST_ENTRY (TEST_BYTES + 8)
#define TEST_HEAD 28

static char const *test_file;
static uint64_t test_state = 0x9e3779b97f4a7c15ull;
static unsigned long test_runs, test_records;

static unsigned test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (unsigned)(test_state >> 13);
}

static int test_failures;

static void check(int good, char const *what)
{
	test_failures += !good;
	printf("%s shapes %s\n", good ? "PASS" : "FAIL", what);
}

static void record_of(int number, unsigned char out[TEST_BYTES])
{
	int i;
	for (i = 0; i < TEST_BYTES; i++)
		out[i] = (unsigned char)(number * (i + 3) + (number >> 5));
	memcpy(out, &number, sizeof(number));
}

/* a run: the list read (its numbers in got), then these added */
static int run(int const *add, int count, int *got, int room)
{
	int read = port_shapes_open(TEST_BYTES, room), i;
	for (i = 0; i < read; i++)
	{
		unsigned char want[TEST_BYTES];
		memcpy(&got[i], port_shapes_at(i), sizeof(int));
		record_of(got[i], want);
		if (memcmp(want, port_shapes_at(i), TEST_BYTES))
			got[i] = -1;
	}
	for (i = 0; i < count; i++)
	{
		unsigned char bytes[TEST_BYTES];
		record_of(add[i], bytes);
		port_shapes_add(bytes);
	}
	port_shapes_close();
	test_runs++;
	test_records += (unsigned long)read;
	return read;
}

static int same(int const *got, int count, int const *want, int wanted)
{
	return count == wanted && !memcmp(got, want, (size_t)count * sizeof(int));
}

static long size_of(void)
{
	FILE *f = fopen(test_file, "rb");
	long size = -1;
	if (f)
	{
		fseek(f, 0, SEEK_END);
		size = ftell(f);
		fclose(f);
	}
	return size;
}

/* the model: each record's last run and its place in that run */
static int model_run[64], model_place[64];

static int model_order(void const *a, void const *b)
{
	int x = *(int const *)a, y = *(int const *)b;
	return model_run[x] != model_run[y] ? model_run[y] - model_run[x] : model_place[x] - model_place[y];
}

int main(void)
{
	static int got[4096];
	int const first[] = { 5, 3, 9 }, second[] = { 9, 7 }, after[] = { 9, 7, 5, 3 }, two[] = { 9, 7 };
	int const cut[] = { 9, 5, 3 }, more[] = { 11 }, mended[] = { 11, 9, 5, 3 };
	int count, i, n, good;
	FILE *f;
	test_file = getenv("SHAPES_TEST_FILE");
	if (!test_file || !*test_file || setenv("HALO2_PORT_SHAPES", test_file, 1))
	{
		printf("FAIL shapes no file named for the test\n");
		return 1;
	}
	remove(test_file);
	count = run(first, 3, got, 100);
	check(count == 0, "no file yet: an empty list");
	count = run(second, 2, got, 100);
	check(same(got, count, first, 3), "the next run reads what the first used, in its order");
	count = run(NULL, 0, got, 100);
	check(same(got, count, after, 4), "the last run's first, a record used again once");
	count = run(NULL, 0, got, 2);
	check(same(got, count, two, 2), "at most the room asked for, those used last");
	/* a file of its own again: the last entry cut off in its middle */
	remove(test_file);
	run(first, 3, got, 100);
	run(second, 2, got, 100);
	good = size_of() == TEST_HEAD + 5 * TEST_ENTRY && truncate(test_file, TEST_HEAD + 5 * TEST_ENTRY - 20) == 0;
	count = run(more, 1, got, 100);
	check(good && same(got, count, cut, 3) && size_of() == TEST_HEAD + 4 * TEST_ENTRY,
		"an entry cut off is left out and the file mended");
	count = run(NULL, 0, got, 100);
	check(same(got, count, mended, 4), "the run after a mended file adds to it");
	/* a byte of the entry of 5 changed */
	f = fopen(test_file, "r+b");
	good = 0;
	for (i = 0; f && i < 4; i++)
	{
		int number = 0;
		fseek(f, TEST_HEAD + i * TEST_ENTRY + 8, SEEK_SET);
		if (fread(&number, sizeof(number), 1, f) == 1 && number == 5)
		{
			fseek(f, TEST_HEAD + i * TEST_ENTRY + 30, SEEK_SET);
			n = fgetc(f) ^ 1;
			fseek(f, -1, SEEK_CUR);
			fputc(n, f);
			good++;
		}
	}
	if (f)
		fclose(f);
	{
		int const left[] = { 11, 9, 3 };
		count = run(NULL, 0, got, 100);
		check(good == 1 && same(got, count, left, 3) && size_of() == TEST_HEAD + 3 * TEST_ENTRY,
			"a changed entry is left out and the file mended");
	}
	/* two games that both found no file: a first line from each, the second one
	   behind the first game's first record */
	{
		int const both[] = { 5, 3, 9 };
		static unsigned char head[TEST_HEAD], entries[3 * TEST_ENTRY];
		remove(test_file);
		run(first, 3, got, 100);
		f = fopen(test_file, "rb");
		good = f && fread(head, sizeof(head), 1, f) == 1 && fread(entries, sizeof(entries), 1, f) == 1;
		if (f)
			fclose(f);
		f = fopen(test_file, "wb");
		good = good && f && fwrite(head, sizeof(head), 1, f) == 1 && fwrite(head, sizeof(head), 1, f) == 1 &&
			fwrite(entries, TEST_ENTRY, 1, f) == 1 && fwrite(head, sizeof(head), 1, f) == 1 &&
			fwrite(entries + TEST_ENTRY, TEST_ENTRY, 2, f) == 2;
		if (f)
			fclose(f);
		count = run(NULL, 0, got, 100);
		check(good && same(got, count, both, 3) && size_of() == TEST_HEAD + 3 * TEST_ENTRY,
			"a file that games at once have begun two and three times is read whole and mended");
	}
	/* a list of other records */
	count = port_shapes_open(TEST_BYTES + 4, 100);
	port_shapes_close();
	check(count == 0 && size_of() == TEST_HEAD, "a file of another record size is begun again");
	/* something else */
	f = fopen(test_file, "wb");
	if (f)
	{
		fputs("a file of the user's own, longer than the list's head", f);
		fclose(f);
	}
	n = (int)size_of();
	count = run(first, 3, got, 100);
	check(count == 0 && n > TEST_HEAD && size_of() == n, "a file that is something else is left as it was");
	f = fopen(test_file, "wb");
	if (f)
	{
		fputs("short", f);
		fclose(f);
	}
	count = run(first, 3, got, 100);
	check(count == 0 && size_of() == 5, "a short file that is something else is left as it was");
	remove(test_file);
	/* a list whose first line never got whole */
	for (i = 0; i < 3; i++)
	{
		int const lengths[] = { 10, 25, 4096 };
		remove(test_file);
		run(first, 3, got, 100);
		good = truncate(test_file, i < 2 ? lengths[i] : 0) == 0 && truncate(test_file, lengths[i]) == 0;
		count = run(second, 2, got, 100);
		check(good && count == 0, i < 2 ? "a file cut off in its first line has no shapes" : "a file of zeros has no shapes");
		count = run(NULL, 0, got, 100);
		check(same(got, count, second, 2), i < 2 ? "and is begun again" : "and is begun again too");
	}
	remove(test_file);
	/* no list asked for */
	setenv("HALO2_PORT_SHAPES", "0", 1);
	count = run(first, 3, got, 100);
	check(count == 0 && size_of() == -1, "no list where none is wanted");
	setenv("HALO2_PORT_SHAPES", test_file, 1);
	/* random runs against the model */
	good = 1;
	for (n = 1; n <= 400; n++)
	{
		int add[64], added = 0, want[64], wanted = 0, room = 1 + (int)(test_next() % 70), used[64] = { 0 };
		for (i = 0; i < 64; i++)
			if (model_run[i])
				want[wanted++] = i;
		qsort(want, (size_t)wanted, sizeof(int), model_order);
		if (wanted > room)
		{
			/* those past the room are let go for good */
			for (i = room; i < wanted; i++)
				model_run[want[i]] = 0;
			wanted = room;
		}
		for (i = (int)(test_next() % 40); i > 0; i--)
		{
			int number = (int)(test_next() % 64);
			if (used[number]++)
				continue;
			model_run[number] = n;
			model_place[number] = added;
			add[added++] = number;
		}
		count = run(add, added, got, room);
		if (!same(got, count, want, wanted))
			good = 0;
		if (size_of() > TEST_HEAD + (long)(2 * 64 + 64 + 64) * TEST_ENTRY)
			good = 0;
	}
	check(good, "random runs read the list the model has, and the file stays small");
	remove(test_file);
	printf("random runs %lu, records read %lu\n", test_runs, test_records);
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
