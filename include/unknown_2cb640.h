/* UNKNOWN_2CB640.H: the streams and state of the deflate side of the game's
   zlib 1.1.4 copy (src/unknown_2cb640.cpp is deflate.c, src/unknown_2ccdc0.cpp
   is trees.c). zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler, under
   the zlib license; the layouts are rebuilt from the game's binary */

#ifndef UNKNOWN_2CB640_H
#define UNKNOWN_2CB640_H

#include "unknown_2cb5b0.h"

#define LENGTH_CODES 29
#define LITERALS 256
#define L_CODES (LITERALS + 1 + LENGTH_CODES)
#define D_CODES 30
#define BL_CODES 19
#define HEAP_SIZE (2 * L_CODES + 1)
#define MAX_BITS 15
#define END_BLOCK 256

#define MIN_MATCH 3
#define MAX_MATCH 258
#define MIN_LOOKAHEAD (MAX_MATCH + MIN_MATCH + 1)
#define MAX_DIST(s) ((s)->window_size - MIN_LOOKAHEAD)

/* a node of a Huffman tree: its frequency or code, its parent or length */
struct s_tree_node
{
	union
	{
		word frequency;
		word code;
	} fc;
	union
	{
		word parent;
		word length;
	} dl;
};

/* what is fixed about a kind of tree */
struct s_static_tree
{
	s_tree_node const *static_tree;
	long const *extra_bits;
	long extra_base;
	long elements;
	long max_length;
};

/* a dynamic tree and what describes it */
struct s_tree_descriptor
{
	s_tree_node *dynamic_tree;
	long max_code;
	s_static_tree const *static_descriptor;
};

/* the private state of a deflate stream */
struct s_deflate_state
{
	struct s_deflate_stream *stream;
	long status;
	byte *pending_buffer;
	dword pending_buffer_size;
	byte *pending_output;
	long pending;
	long raw;
	byte data_type;
	byte method;
	long last_flush;
	dword window_size;
	dword window_bits;
	dword window_mask;
	byte *window;
	dword window_length;
	word *previous;
	word *head;
	dword insert_hash;
	dword hash_size;
	dword hash_bits;
	dword hash_mask;
	dword hash_shift;
	long block_start;
	dword match_length;
	dword previous_match;
	long match_available;
	dword string_start;
	dword match_start;
	dword lookahead;
	dword previous_length;
	dword max_chain_length;
	dword max_lazy_match;
	long level;
	long strategy;
	dword good_match;
	long nice_match;
	s_tree_node dynamic_literal_tree[HEAP_SIZE];
	s_tree_node dynamic_distance_tree[2 * D_CODES + 1];
	s_tree_node bit_length_tree[2 * BL_CODES + 1];
	s_tree_descriptor literal_descriptor;
	s_tree_descriptor distance_descriptor;
	s_tree_descriptor bit_length_descriptor;
	word bit_length_count[MAX_BITS + 1];
	long heap[2 * L_CODES + 1];
	long heap_length;
	long heap_max;
	byte depth[2 * L_CODES + 1];
	byte *literal_buffer;
	dword literal_buffer_size;
	dword last_literal;
	word *distance_buffer;
	dword optimal_length;
	dword static_length;
	dword matches;
	long last_eob_length;
	word bit_buffer;
	long bit_valid;
};
typedef char assert_deflate_state_size[(sizeof(s_deflate_state) == 0x16b8) ? 1 : -1];

/* the stream a deflate works on (the inflate stream's layout) */
struct s_deflate_stream
{
	byte const *input;
	dword input_left;
	dword total_input;
	byte *output;
	dword output_size;
	dword total_output;
	char const *message;
	s_deflate_state *state;
	block_allocate allocate;
	block_free release;
	void *opaque;
	long data_type;
	dword checksum;
	dword reserved;
};
typedef char assert_deflate_stream_size[(sizeof(s_deflate_stream) == 0x38) ? 1 : -1];

/* a deflate stream's states */
enum
{
	_deflate_init = 42,
	_deflate_busy = 113,
	_deflate_finish = 666
};

/* the lengths and distances of the last block, and the code of each */
extern byte const g_450038[512];
extern byte const g_450238[256];

/* (zlib is C, where the two arms of this choice are promoted to int) */
#define DISTANCE_CODE(distance) ((distance) < 256 ? (long)g_450038[distance] : (long)g_450038[256 + ((distance) >> 7)])

/* records a literal or a match in the current block; true when the block is full */
#define TALLY_LITERAL(s, c, flush) \
	{ \
		byte cc = (c); \
		(s)->distance_buffer[(s)->last_literal] = 0; \
		(s)->literal_buffer[(s)->last_literal++] = cc; \
		(s)->dynamic_literal_tree[cc].fc.frequency++; \
		flush = ((s)->last_literal == (s)->literal_buffer_size - 1); \
	}
#define TALLY_DISTANCE(s, distance, length, flush) \
	{ \
		byte len = (length); \
		word dist = (distance); \
		(s)->distance_buffer[(s)->last_literal] = dist; \
		(s)->literal_buffer[(s)->last_literal++] = len; \
		dist--; \
		(s)->dynamic_literal_tree[g_450238[len] + LITERALS + 1].fc.frequency++; \
		(s)->dynamic_distance_tree[DISTANCE_CODE(dist)].fc.frequency++; \
		flush = ((s)->last_literal == (s)->literal_buffer_size - 1); \
	}

void __stdcall function_2ccdc0(s_deflate_state *s);
void __stdcall function_2cdce0(s_deflate_state *s, char *buffer, dword stored_length, long eof);
void __stdcall function_2cdd80(s_deflate_state *s);
void __stdcall function_2cdf70(s_deflate_state *s, char *buffer, dword stored_length, long eof);

#endif
