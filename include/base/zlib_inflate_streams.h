/* The game's copy of zlib 1.1.4, for packing and unpacking data. Begin with zlib_pack_buffer and
   zlib_unpack_buffer at the end, which pack and unpack a whole buffer in one call. Most of the rest
   describes the inflate stream that zlib_unpack_buffer uses. The stream remembers where to resume
   when the input runs out or the output fills up. */

#ifndef ZLIB_INFLATE_STREAMS_H
#define ZLIB_INFLATE_STREAMS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Packing and unpacking share these results. */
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

/* The flush mode that asks a call to finish the stream, the number of the packing method in the header, and the
   limits of the window size as a power of two. */
enum
{
	_zlib_finish = 4,
	_zlib_deflate_method = 8,
	k_zlib_min_window_bits = 8,
	k_zlib_max_window_bits = 15
};

/* The modes of an inflate stream (s_inflate_state::mode): what it reads next, or that it is done or bad.
   Raw streams start at _inflate_block_data and skip the final checksum. In dictionary and check modes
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

/* What stopped a stream in the mode _inflate_bad (s_inflate_state::sub.marker). The wrapper is the header in front of
   the blocks and the checksum behind them. The game stores these values and never reads them. */
enum
{
	_inflate_marker_bad_data = 0, /* damaged blocks or a missing dictionary */
	_inflate_marker_bad_wrapper = 5
};

/* The modes of the block decoder (s_block_state::mode) that a reset reads or sets. The reset
   needs no special handling for modes 1 to 3. The PC decoder uses 1 once decoding starts.
   The two tree modes own sub.trees.lengths and the
   codes mode owns sub.decode.codes. */
enum
{
	_block_type = 0,
	_block_bit_tree = 4,
	_block_distance_tree,
	_block_codes
};

/* The caller's functions that reserve and free the working memory of a stream. opaque is the caller's
   own pointer, which the stream passes to both. The allocator reserves count times size bytes.
   Usually size gives the bytes per element. For the decoding tables, count gives the bytes per entry
   and size gives the number of entries. */
typedef void *(__stdcall *block_allocate)(void *opaque, long count, long size);
typedef void (__stdcall *block_free)(void *opaque, void *address);

/* Continues the checksum over size bytes. A NULL buffer gives the starting value. */
typedef dword (__stdcall *block_checksum)(dword checksum, byte const *buffer, dword size);

/* The state of a block decoder, which unpacks the data blocks of an inflate stream. The stream keeps
   it across calls. The window holds the latest output for the decoder to copy from. */
struct s_block_state
{
	long mode;
	union
	{
		dword stored_left; /* Bytes left in an uncompressed block. */
		/* A dynamic block brings its own Huffman codes.
		   After the three block header bits, 14 bits give the counts of literal and length
		   codes, distance codes and code length codes. A temporary Huffman tree decodes
		   the lengths of the literal, length and distance codes.
		   The console saves the counts, the next length index and the tree here.
		   The PC version keeps them in the allocated workspace in read_trees
		   (port/library/blocks.c). */
		struct
		{
			dword packed_code_counts; /* Holds the three code counts packed into 14 bits. The decoding tables use the separate allocation below. */
			dword index;
			dword *lengths; /* Temporary code lengths freed on reset in either tree mode. */
			dword depth;
			void *tree;
		} trees;
		struct
		{
			void *codes;
		} decode;
	} sub;
	dword last; /* Set for the final block. */
	dword bit_count;
	dword bit_buffer;
	void *tables; /* Allocated workspace for decoding tables, retained across resets. */
	byte *window;
	byte *window_end; /* Points just past the last byte. */
	byte *read;
	byte *write;
	block_checksum checksum_function; /* NULL for raw data. */
	dword checksum;
};
CHECK_SIZE(s_block_state, 0x40);

/* Each stream keeps the next decoding step and the checksums needed to verify the output. */
struct s_inflate_state
{
	long mode;
	union
	{
		dword method; /* First header byte. */
		struct
		{
			dword computed; /* Computed over the output. */
			dword expected; /* Read from the input. */
		} check;
		dword marker; /* An _inflate_marker_... value, set when the stream turns bad. */
	} sub;
	long raw; /* Skip the header and checksum. */
	dword window_log; /* 8 through 15 for a window of 2^window_log bytes. */
	s_block_state *blocks;
};
CHECK_SIZE(s_inflate_state, 0x18);

/* The caller supplies buffers and optional memory callbacks. Inflate supplies calloc and free
   for missing callbacks and clears opaque if it supplies calloc. It advances both buffer pointers
   and counts bytes consumed and produced since the last stream reset. */
struct s_inflate_stream
{
	byte const *input;
	dword input_left; /* Bytes still to read. */
	dword total_input;
	byte *output;
	dword output_left; /* Bytes still free in the output buffer. */
	dword total_output;
	char const *message; /* Error text or NULL. */
	s_inflate_state *state;
	block_allocate allocate;
	block_free release;
	void *opaque;
	long content_kind;
	dword checksum; /* Running output checksum or requested dictionary checksum. Reset before reading the trailer. */
	dword reserved;
};
CHECK_SIZE(s_inflate_stream, 0x38);

/* Sets the block decoder back to the start of a block: frees temporary code lengths or codes, empties the
   window and restarts the checksum if enabled. If checksum is not NULL, it gets the previous checksum first.
   The stream's byte totals are unchanged. */
void zlib_block_decoder_reset(s_block_state *blocks, s_inflate_stream *stream, dword *checksum);

/* Unpacks as much as the input and the output space allow. Another call goes on from there.
   Returns _zlib_stream_end on completion, _zlib_need_dictionary for a preset dictionary or a negative
   error. A preset dictionary supplies bytes the decoder can copy from before it has produced any output.
   On a dictionary request, stream->checksum identifies the dictionary. Resuming without it returns
   _zlib_stream_error and marks the stream bad. No function in this source supplies a dictionary.
   A pause returns _zlib_buffer_error if flush is _zlib_finish or no progress was made, otherwise _zlib_ok. */
long zlib_inflate_stream_run(s_inflate_stream *stream, long flush);

/* Packs source_size bytes at the requested level. On entry destination_size gives the available bytes.
   On success it gives the packed length. Returns _zlib_ok or a negative error such as _zlib_buffer_error
   if the result does not fit. */
long __stdcall zlib_pack_buffer(
	byte *destination, long *destination_size, byte const *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque);

/* Unpacks one stream from source in one pass. source_size gives the available input in bytes, and any after
   the end of the stream are ignored. On success returns _zlib_ok and replaces the available byte count in
   destination_size with the unpacked length. A dictionary request or negative error leaves the count alone.
   _zlib_buffer_error can mean short input as well as insufficient output space. */
long __stdcall zlib_unpack_buffer(
	byte *destination, long *destination_size, byte const *source, long source_size,
	block_allocate allocate, block_free release, void *opaque);

#endif
