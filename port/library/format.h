/* Shared declarations and result codes for the game's zlib routines.
   The deflate reader (blocks.c) and writer (encode.c) use the RFC 1951
   tables below to convert between match lengths, distances and their codes. */
#ifndef PORT_LIBRARY_FORMAT_H
#define PORT_LIBRARY_FORMAT_H

#include "../compat/symbol_names.h"

typedef unsigned char byte;
typedef unsigned long dword;
typedef void *(__stdcall *block_allocate)(void *opaque, long count, long size);
typedef void (__stdcall *block_free)(void *opaque, void *address);
typedef dword (__stdcall *block_checksum)(dword checksum, const byte *buffer, dword size);

dword __stdcall zlib_output_checksum_update(dword checksum, const byte *buffer, dword size)
	__asm__("?zlib_output_checksum_update@@Y" PORT_CC("G") "KKPBEK@Z");
long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, const byte *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque)
	__asm__("?zlib_pack_buffer@@Y" PORT_CC("G") "JPAEPAJPBEJJP6"
		PORT_CC("G") "PAXPAXJJ@ZP6" PORT_CC("G") "X33@Z3@Z");

/* Result codes shared with the game. A streaming decoder can resume after
   short_buffer. A whole-buffer call must be repeated with enough input or space. */
enum {
	block_ok = 0, stream_end = 1, invalid_stream = -2, invalid_block = -3,
	no_memory = -4, short_buffer = -5
};

/* Symbols 0 through 255 are literal bytes. Symbol 256 ends the block.
   A length symbol followed by a distance symbol describes a match.
   The distance symbols run from 0 through distance_codes - 1. */
enum { end_symbol = 256, first_length = 257, last_length = 285, distance_codes = 30 };

/* The lengths or distances that one symbol stands for. first is the smallest
   value in the range. extra is the number of bits to read after the code. Add
   their unsigned value to first to get the length or distance.
   length_range begins with symbol first_length, distance_range with symbol 0. */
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
