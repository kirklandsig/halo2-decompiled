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

/* Reads a flag that is a bitfield of one bit. Written this way to match the original's code, where a plain
   mask test would come out different. */
#define TEST_FIELD_BIT(field) ((bool)(field))

#endif
