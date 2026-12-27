/* What the tests of the walks down a search tree share: the commands that set one of the four values of a walk. */

#include "../network_limits/limits.h"

enum { VALUES = 4 }; /* a command with the lowest code of its size sets the first of them, the next one the second... */

static unsigned char const first_value[] = { 0x60, 1, 0x64, 1, 2, 0x68, 1, 2, 3, 4 };
static unsigned char const other_values[] = {
	0x61, 0xff, 0x62, 0xff, 0x63, 0xff,
	0x65, 0xff, 0xff, 0x66, 0xff, 0xff, 0x67, 0xff, 0xff,
	0x69, 0xff, 0xff, 0xff, 0xff, 0x6a, 0xff, 0xff, 0xff, 0xff, 0x6b, 0xff, 0xff, 0xff, 0xff
};

/* A tree has a head of 48 bytes, which starts with its origin and its scale. Its commands: 10 is added to the leaves'
   numbers, then come the values, then a split with leaf 2 on its first side and leaf 3 behind the values on the other. */
static __declspec(align(16)) unsigned char tree[0x30 + 96];

static void tree_make(unsigned char const *values, long size)
{
	static unsigned char const start[] = { 0x09, 10 }, split[] = { 0x10, 0xff, 0, 1, 0x32 };
	unsigned char *next = tree + 0x30;

	memset(tree, 0, sizeof(tree));
	((float *)tree)[3] = 1.0f;
	memcpy(next, start, sizeof(start));
	next += sizeof(start);
	memcpy(next, values, size);
	next += size;
	memcpy(next, split, sizeof(split));
	next += sizeof(split);
	memcpy(next, values, size);
	next[size] = 0x33;
}

/* The leaves that a walk finds. */
static long leaves[8], leaf_count;

static bool finds_leaves(void (*walk)(void), unsigned char const *values, long size)
{
	leaf_count = 0;
	tree_make(values, size);
	walk();
	return leaf_count == 2 && leaves[0] == 12 && leaves[1] == 13;
}

/* Checks that the walk finds the same two leaves with and without commands that set values.
   room is the number of values the walk's record holds. Check it separately because a write past the record
   can leave the results unchanged. It overwrites whatever the compiler puts after the record. */
static void check_walk(void (*walk)(void), long room)
{
	limit_check(finds_leaves(walk, first_value, 0), "the walk finds what is in the tree");
	limit_check(finds_leaves(walk, first_value, sizeof(first_value)), "also behind commands that set the first value");
	limit_check(room == VALUES, "it has room for each value that a command can name");
	limit_check(finds_leaves(walk, other_values, sizeof(other_values)), "and finds the same behind those for the others");
}

/* how many values a record has */
#define ROOM_OF(record) ((long)NUMBEROF(((record *)0)->values))
