/* The stream, the states and the callback types of the game's copy of zlib 1.1.4 inflate, which unpacks
   compressed data. The code is in zlib_inflate_streams.cpp and zlib_inflate_loop.cpp;
   zlib_deflate_block.cpp uses the callback types for packing. */

#ifndef ZLIB_INFLATE_STREAMS_H
#define ZLIB_INFLATE_STREAMS_H

#include "base_definitions.h"
#include "layout_checks.h"

// Packing and unpacking use the same stream results and finish request.
enum
{
	_zlib_ok = 0,
	_zlib_stream_end = 1,
	_zlib_need_dictionary = 2,
	_zlib_stream_error = -2,
	_zlib_data_error = -3,
	_zlib_memory_error = -4,
	_zlib_buffer_error = -5,
	_zlib_version_error = -6
};

enum
{
	_zlib_finish = 4,
	_zlib_deflate_method = 8,
	k_zlib_min_window_bits = 8,
	k_zlib_max_window_bits = 15
};

/* The memory callbacks get the stream's opaque value first, then the count and the size of the elements to
   allocate, or the address to free. */
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);

/* Returns the checksum continued over size more bytes; a NULL buffer gives the starting value. */
typedef dword (__stdcall *block_checksum)(dword checksum, byte const *buffer, dword size);

/* The state of the block decoder of an inflate stream. The window is a buffer of window_end - window bytes
   for the output, with a read and a write position; tables has room for 1440 entries of 8 bytes. */
struct s_block_state
{
	long mode;
	union
	{
		dword stored_left;
		struct
		{
			dword table;
			dword index;
			dword *lengths;
			dword depth;
			void *tree;
		} trees;
		struct
		{
			void *codes;
		} decode;
	} sub;
	dword last;
	dword bit_count;
	dword bit_buffer;
	void *tables;
	byte *window;
	byte *window_end;
	byte *read;
	byte *write;
	block_checksum checksum_function;
	dword checksum;
};
CHECK_SIZE(s_block_state, 0x40);

/* The private state of an inflate stream. raw is set for data without header and checksum; the window has
   2^window_log bytes. */
struct s_inflate_state
{
	long mode;
	union
	{
		dword method; /* the first header byte */
		struct
		{
			dword computed; /* from the output */
			dword expected; /* from the input */
		} check;
		dword marker; /* A bad header or checksum sets 5. Bad block data or a missing dictionary sets 0. */
	} sub;
	long raw;
	dword window_log;
	s_block_state *blocks;
};

/* The stream an inflate works on. The caller fills in input, output, the callbacks and opaque; message is the
   text of the last error, or NULL. */
struct s_inflate_stream
{
	byte const *input;
	dword input_left;
	dword total_input;
	byte *output;
	dword output_size;
	dword total_output;
	char const *message;
	s_inflate_state *state;
	block_allocate allocate;
	block_free release;
	void *opaque;
	long content_kind;
	dword checksum;
	dword reserved;
};
CHECK_SIZE(s_inflate_stream, 0x38);
CHECK_SIZE(s_inflate_state, 0x18);

/* Raw streams start at _inflate_block_data and skip the final checksum. In dictionary and check modes
   the suffix counts checksum bytes left to read, most significant byte first. */
enum
{
	_inflate_method = 0,
	_inflate_flag,
	_inflate_dictionary_4,
	_inflate_dictionary_3,
	_inflate_dictionary_2,
	_inflate_dictionary_1,
	_inflate_dictionary_0,
	_inflate_block_data,
	_inflate_check_4,
	_inflate_check_3,
	_inflate_check_2,
	_inflate_check_1,
	_inflate_done,
	_inflate_bad
};

/* The modes of the block decoder that its reset uses. The two tree modes own sub.trees.lengths, the codes
   mode owns sub.decode.codes; the reset returns to _block_type. */
enum
{
	_block_type = 0,
	_block_bit_tree = 4,
	_block_distance_tree,
	_block_codes
};

void zlib_block_decoder_reset(s_block_state *blocks, s_inflate_stream *stream, dword *checksum);
long zlib_inflate_stream_run(s_inflate_stream *stream, long flush);

// Both whole-buffer operations take the available space in destination_size.
long __stdcall zlib_pack_buffer(
	byte *destination, long *destination_size, byte const *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque);

/* Inflates source into destination in one pass. destination_size is the room on entry and the unpacked
   size on return; it is unchanged if inflating fails. */
long __stdcall zlib_unpack_buffer(
	byte *destination, long *destination_size, byte const *source, long source_size,
	block_allocate allocate, block_free release, void *opaque);

#endif
