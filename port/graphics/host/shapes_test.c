/* Tests how graphics_shapes.c saves shapes for the next run. test.py runs this host test.
   A shape is the set of draw states that determines a draw's shaders and pipeline. The list saves
   each one as a record of a fixed size and compares records only as bytes. The records here are made up.
   Start with run to see how one game reads and adds shapes. See main for the order of the tests.

   The newest run's shapes come first. Within each run they keep their order of use.
   The reader keeps complete valid entries and repairs damaged files, even when a read stops
   partway through the last entry. It leaves unrelated files alone.
   Random runs must agree with a simple model of the list.
   The test removes the file named by SHAPES_TEST_FILE. */

#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../graphics.h"

#define TEST_NAME "shapes"
#include "host_test.h"

#define TEST_BYTES 48                    /* a record here: its number, then bytes made from it (record_of) */
#define TEST_ENTRY_PREFIX 8              /* the record's hash and run number */
#define TEST_ENTRY (TEST_ENTRY_PREFIX + TEST_BYTES)
#define TEST_HEAD 28                     /* the file's head: a name, a version and a record's size */

static char const *test_file;
static unsigned long test_records;

/* This fread also handles reads from graphics_shapes.c. A nonzero
   read_most limits each read larger than the header, so failed_read
   can cut the entries short without cutting the header short. */
static size_t read_most;

size_t fread(void *restrict to, size_t size, size_t count, FILE *restrict from)
{
	unsigned char *at = to;
	size_t const bytes = size * count, most = read_most && bytes > TEST_HEAD && read_most < bytes ? read_most : bytes;
	size_t got = 0;
	int c;
	while (got < most && (c = fgetc(from)) != EOF)
		at[got++] = (unsigned char)c;
	return size ? got / size : 0;
}

static void record_of(int number, unsigned char out[TEST_BYTES])
{
	int i;
	for (i = 0; i < TEST_BYTES; i++)
		out[i] = (unsigned char)(number * (i + 3) + (number >> 5));
	memcpy(out, &number, sizeof(number));
}

/* Reads up to room records, tries to append the count records in add and returns the number read.
   Supply each record only once in add, in order of first use.
   Provide space in got for room numbers. Each holds the record's number or -1
   if its bytes do not match that number. */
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
	test_records += (unsigned long)read;
	return read;
}

static int same(int const *got, int count, int const *want, int wanted)
{
	return count == wanted && !memcmp(got, want, (size_t)count * sizeof(int));
}

/* The file's size, or -1 if fopen or ftell fails. */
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

/* the model: each record's last run and its place in that run. Run 0 means the record is not in the list */
enum { TEST_RECORD_COUNT = 64 };
static int model_run[TEST_RECORD_COUNT], model_place[TEST_RECORD_COUNT];

static int model_order(void const *a, void const *b)
{
	int x = *(int const *)a, y = *(int const *)b;
	return model_run[x] != model_run[y] ? model_run[y] - model_run[x] : model_place[x] - model_place[y];
}

static int got[4096];
static int const first[] = { 5, 3, 9 }, second[] = { 9, 7 };

/* The newest run's records come first. Each run keeps its order of use. No more are read than fit. */
static void order_and_room(void)
{
	int const after[] = { 9, 7, 5, 3 };
	int count;
	remove(test_file);
	count = run(first, 3, got, 100);
	test_check("no file yet: an empty list", count == 0);
	count = run(second, 2, got, 100);
	test_check("the next run reads what the first used, in its order", same(got, count, first, 3));
	count = run(NULL, 0, got, 100);
	test_check("the last run's first, a record used again once", same(got, count, after, 4));
	count = run(NULL, 0, got, 2);
	test_check("at most the room asked for, those used last", same(got, count, second, 2));
}

/* Checks that the reader drops a truncated entry or one with a changed bit, keeps the remaining shapes
   in order and repairs the file. The run that repairs the truncated file must still be able to add to it. */
static void damaged_entries(void)
{
	enum { TEST_DAMAGE_OFFSET = 22 };
	int const cut[] = { 9, 5, 3 }, more[] = { 11 }, mended[] = { 11, 9, 5, 3 }, left[] = { 11, 9, 3 };
	int count, i, n, good;
	FILE *f;
	remove(test_file);
	run(first, 3, got, 100);
	run(second, 2, got, 100);
	good = size_of() == TEST_HEAD + 5 * TEST_ENTRY && truncate(test_file, TEST_HEAD + 5 * TEST_ENTRY - 20) == 0;
	count = run(more, 1, got, 100);
	test_check("an entry cut off is left out and the file mended",
		good && same(got, count, cut, 3) && size_of() == TEST_HEAD + 4 * TEST_ENTRY);
	count = run(NULL, 0, got, 100);
	test_check("the next run reads the record added during repair first", same(got, count, mended, 4));
	f = fopen(test_file, "r+b");
	good = 0;
	for (i = 0; f && i < 4; i++)
	{
		long const record_start = TEST_HEAD + i * TEST_ENTRY + TEST_ENTRY_PREFIX;
		int number = 0;
		fseek(f, record_start, SEEK_SET);
		if (fread(&number, sizeof(number), 1, f) == 1 && number == 5)
		{
			/* Flip a bit in the generated bytes, leaving the record number intact. */
			fseek(f, record_start + TEST_DAMAGE_OFFSET, SEEK_SET);
			n = fgetc(f) ^ 1;
			fseek(f, -1, SEEK_CUR);
			fputc(n, f);
			good++;
		}
	}
	if (f)
		fclose(f);
	count = run(NULL, 0, got, 100);
	test_check("a changed entry is left out and the file mended",
		good == 1 && same(got, count, left, 3) && size_of() == TEST_HEAD + 3 * TEST_ENTRY);
}

/* A power cut can leave the file at full length with the end of the
   last record zeroed. Keep both preceding records through the repair. */
static void zero_tail(void)
{
	unsigned char zeros[TEST_BYTES / 2] = { 0 };
	int const added[] = { 8 }, after[] = { 8, 5, 3 };
	remove(test_file);
	run(first, 3, got, 100);
	FILE *f = fopen(test_file, "r+b");
	int good = f && !fseek(f, -(long)sizeof(zeros), SEEK_END) && fwrite(zeros, sizeof(zeros), 1, f) == 1;
	if (f)
		fclose(f);
	int count = run(added, 1, got, 100);
	test_check("a zero tail costs just the last entry", good && same(got, count, first, 2));
	count = run(NULL, 0, got, 100);
	test_check("the same run replaced the damaged entry", same(got, count, after, 3) &&
		size_of() == TEST_HEAD + 3 * TEST_ENTRY);
}

/* a read that fails in the middle of the last entry */
static void failed_read(void)
{
	int count;
	remove(test_file);
	run(first, 3, got, 100);
	read_most = 2 * TEST_ENTRY + 20;
	count = run(NULL, 0, got, 100);
	read_most = 0;
	test_check("a read that fails gives the entries before it, and the file is mended",
		same(got, count, first, 2) && size_of() == TEST_HEAD + 2 * TEST_ENTRY);
	count = run(NULL, 0, got, 100);
	test_check("and the next run reads the same", same(got, count, first, 2));
}

/* Simulate games starting the same file at once. Write two headers
   before the first entry and a third between the first and second entries. */
static void repeated_headers(void)
{
	int count, good;
	FILE *f;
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
	test_check("a file that games at once have begun two and three times is read whole and mended",
		good && same(got, count, first, 3) && size_of() == TEST_HEAD + 3 * TEST_ENTRY);
}

/* Replace the shapes file with unrelated text. */
static void write_file(char const *text)
{
	FILE *f = fopen(test_file, "wb");
	if (f)
	{
		fputs(text, f);
		fclose(f);
	}
}

/* Checks that a list with a different record size starts over.
   For unrelated files, checks that the reader returns no records and the file
   keeps its original length. The first list comes from repeated_headers. */
static void other_files(void)
{
	int count, n, write_only;
	count = port_shapes_open(TEST_BYTES + 4, 100);
	port_shapes_close();
	test_check("a file of another record size is begun again", count == 0 && size_of() == TEST_HEAD);
	write_file("a file of the user's own, longer than the list's head");
	n = (int)size_of();
	count = run(first, 3, got, 100);
	test_check("a file that is something else is left as it was", count == 0 && n > TEST_HEAD && size_of() == n);
	write_file("short");
	count = run(first, 3, got, 100);
	test_check("a short file that is something else is left as it was", count == 0 && size_of() == 5);
	write_only = chmod(test_file, S_IWUSR) == 0;
	count = run(first, 3, got, 100);
	test_check("a write-only file keeps its original size",
		chmod(test_file, S_IRUSR | S_IWUSR) == 0 && write_only && count == 0 && size_of() == 5);
	remove(test_file);
}

/* a file whose head never got whole: cut off within it, or nothing but zeros */
static void incomplete_or_zero_header(void)
{
	int count, i, good;
	for (i = 0; i < 3; i++)
	{
		int const lengths[] = { 10, 25, 4096 };
		remove(test_file);
		run(first, 3, got, 100);
		/* 10 bytes end within the head's name, 25 within the record size, its last field. Both keep the
		   original bytes. The third file is emptied first, so extending it fills it with zeros. */
		good = i < 2 || truncate(test_file, 0) == 0;
		good = good && truncate(test_file, lengths[i]) == 0;
		count = run(second, 2, got, 100);
		test_check(i < 2 ? "a file cut off in its head has no shapes" : "a file of zeros has no shapes",
			good && count == 0);
		count = run(NULL, 0, got, 100);
		test_check(i < 2 ? "and is begun again" : "and is begun again too", same(got, count, second, 2));
	}
	remove(test_file);
}

/* no list asked for */
static void not_wanted(void)
{
	int count;
	setenv("HALO2_PORT_SHAPES", "0", 1);
	count = run(first, 3, got, 100);
	test_check("no list where none is wanted", count == 0 && size_of() == -1);
	setenv("HALO2_PORT_SHAPES", test_file, 1);
}

/* graphics_shapes.c compacts the file above two entries per retained record plus a fixed allowance.
   A run can then append each possible record once. */
enum
{
	RANDOM_RUNS = 400,
	TEST_EXTRA_ENTRIES = 64,
	TEST_MAX_ENTRIES = 2 * TEST_RECORD_COUNT + TEST_EXTRA_ENTRIES + TEST_RECORD_COUNT
};

/* Check the records read and the file size after each run.
   Build the expected list before choosing this run's additions, then update the model for the next run. */
static void random_runs(void)
{
	int count, i, n, good;
	good = 1;
	for (n = 1; n <= RANDOM_RUNS; n++)
	{
		int add[TEST_RECORD_COUNT], want[TEST_RECORD_COUNT], used[TEST_RECORD_COUNT] = { 0 };
		int added = 0, wanted = 0, room = 1 + (int)(test_next() % 70);
		for (i = 0; i < TEST_RECORD_COUNT; i++)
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
			int number = (int)(test_next() % TEST_RECORD_COUNT);
			if (used[number]++)
				continue;
			model_run[number] = n;
			model_place[number] = added;
			add[added++] = number;
		}
		count = run(add, added, got, room);
		if (!same(got, count, want, wanted))
			good = 0;
		if (size_of() > TEST_HEAD + (long)TEST_MAX_ENTRIES * TEST_ENTRY)
			good = 0;
	}
	test_check("random runs read the list the model has, and the file stays small", good);
	remove(test_file);
}

int main(void)
{
	test_file = getenv("SHAPES_TEST_FILE");
	if (!test_file || !*test_file || setenv("HALO2_PORT_SHAPES", test_file, 1))
	{
		printf("FAIL shapes no file named for the test\n");
		return 1;
	}
	order_and_room();
	damaged_entries();
	zero_tail();
	failed_read();
	repeated_headers();
	other_files();
	incomplete_or_zero_header();
	not_wanted();
	random_runs();
	printf("random runs %d, records read in all %lu\n", RANDOM_RUNS, test_records);
	return test_done();
}
