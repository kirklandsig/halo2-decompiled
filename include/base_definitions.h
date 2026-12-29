/* These types and macros give game code common names for data sizes, missing values and flag tests. */

#ifndef BASE_DEFINITIONS_H
#define BASE_DEFINITIONS_H

typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef float real;

/* A missing index, tag or name has this value. */
#define NONE -1

#ifndef NULL
#define NULL 0
#endif

/* Marks a function meant for its own file only. It is empty, so such a function is not static. */
#define PRIVATE

/* The number of elements of an array. It must not be used on a pointer. */
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* Both macros give a pointer to the entry at index. TABLE_ENTRY measures the entry size in bytes.
   TABLE_ENTRY_BY measures it in units of the given type, such as short. The size is written out to match
   the original's code, for which plain indexing is another form. */
#define TABLE_ENTRY(type, table, index) TABLE_ENTRY_BY(byte, type, table, index)
#define TABLE_ENTRY_BY(unit, type, table, index) \
	((type *)((unit *)(table) + (index) * (long)(sizeof(type) / sizeof(unit))))

/* Reads a flag from a one-bit bitfield or from a word masked or shifted to isolate the bit.
   The cast matches the original's code, where a plain mask test would come out different. */
#define TEST_FIELD_BIT(field) ((bool)(field))

#endif
