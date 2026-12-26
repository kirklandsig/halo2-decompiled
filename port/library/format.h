/* What the reader (blocks.c), the writer (encode.c) and the checksum (checksum.c)
   of the game's packed blocks share: the game's calls and results, and the two
   tables of RFC 1951 that turn a code into a match's length and distance. */
#ifndef PORT_LIBRARY_FORMAT_H
#define PORT_LIBRARY_FORMAT_H

#include "../compat/symbol_names.h"

typedef unsigned char byte;
typedef unsigned long dword;
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);
typedef dword (__stdcall *block_checksum)(dword, const byte *, dword);

dword __stdcall zlib_output_checksum_update(dword, const byte *, dword) __asm__("?zlib_output_checksum_update@@Y" PORT_CC("G") "KKPBEK@Z");
long __stdcall zlib_pack_buffer(byte *, long *, const byte *, long, long, block_allocate, block_free, void *)
	__asm__("?zlib_pack_buffer@@Y" PORT_CC("G") "JPAEPAJPBEJJP6" PORT_CC("G") "PAXPAXJJ@ZP6" PORT_CC("G") "X33@Z3@Z");

/* The results the game knows. After short_buffer a stream can go on with more room or input. */
enum {
	block_ok = 0, stream_end = 1, invalid_stream = -2, invalid_block = -3,
	no_memory = -4, short_buffer = -5
};

/* The literal alphabet starts with the 256 byte values. A length
   symbol and a distance symbol together describe a match. */
enum { end_symbol = 256, first_length = 257, last_length = 285, distance_codes = 30 };

/* Add the following EXTRA bits to FIRST to get the length or distance. */
struct code_range {
	unsigned short first;
	byte extra;
};

static const struct code_range length_range[] = {
	{3,0}, {4,0}, {5,0}, {6,0}, {7,0}, {8,0}, {9,0}, {10,0},
	{11,1}, {13,1}, {15,1}, {17,1}, {19,2}, {23,2}, {27,2}, {31,2},
	{35,3}, {43,3}, {51,3}, {59,3}, {67,4}, {83,4}, {99,4}, {115,4},
	{131,5}, {163,5}, {195,5}, {227,5}, {258,0}
};

static const struct code_range distance_range[] = {
	{1,0}, {2,0}, {3,0}, {4,0}, {5,1}, {7,1}, {9,2}, {13,2}, {17,3}, {25,3},
	{33,4}, {49,4}, {65,5}, {97,5}, {129,6}, {193,6}, {257,7}, {385,7}, {513,8}, {769,8},
	{1025,9}, {1537,9}, {2049,10}, {3073,10}, {4097,11}, {6145,11}, {8193,12}, {12289,12},
	{16385,13}, {24577,13}
};

#endif
