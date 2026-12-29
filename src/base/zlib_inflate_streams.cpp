// @flags /O2 /Gr
/* The inflate side of the game's copy of zlib 1.1.4: unpacking a whole buffer with the caller's allocator,
   and setting up, resetting and freeing an inflate stream and its block decoder. zlib_inflate_loop.cpp runs a
   stream. It checks the header and final checksum unless the stream is raw. It passes the blocks to
   zlib_block_decoder_run, which unpacks them. It is only declared there, and its body is not in this source.
   zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler. */

#include "zlib_inflate_streams.h"
#include <stdlib.h>

/* The block decoder's workspace for its code tables. The entry size is in bytes. */
enum
{
	k_inflate_table_entry_size = 8,
	k_inflate_table_capacity = 1440
};

/* Updates the checksum over size bytes of unpacked data. A NULL buffer requests the starting value.
   The block decoder uses this function as its block_checksum callback. */
dword __stdcall zlib_output_checksum_update(dword checksum, byte const *buffer, dword size);

// Allocates cleared memory from the C heap, for a stream whose caller supplies no allocator.
// @retail 0x2ce780
void *__stdcall zlib_default_allocate(void *opaque, long count, long size)
{
	return calloc(count, size);
}

// Frees memory from the C heap, for a stream whose caller supplies no release callback.
// @retail 0x2ce7a0
void __stdcall zlib_default_release(void *opaque, void *address)
{
	free(address);
}

/* Sets the block decoder back to the start of a block with an empty window and frees what its mode owns.
   If checksum is not NULL, it receives the old value of blocks->checksum. That value represents the
   output so far only when checksumming is enabled. In that case the decoder restarts the checksum. */
// @retail 0x2ce8e0
void zlib_block_decoder_reset(s_block_state *blocks, s_inflate_stream *stream, dword *checksum)
{
	if (checksum != NULL)
		*checksum = blocks->checksum;
	if (blocks->mode == _block_bit_tree || blocks->mode == _block_distance_tree)
		stream->release(stream->opaque, blocks->sub.trees.lengths);
	if (blocks->mode == _block_codes)
		stream->release(stream->opaque, blocks->sub.decode.codes);
	blocks->mode = _block_type;
	blocks->bit_count = 0;
	blocks->bit_buffer = 0;
	blocks->read = blocks->write = blocks->window;
	if (blocks->checksum_function != NULL)
		stream->checksum = blocks->checksum = blocks->checksum_function(0, NULL, 0);
}

/* Allocates a block decoder with a window of window_length bytes. Without a checksum_function it computes no
   checksum. Returns NULL when out of memory. */
// @retail 0x2ce950
s_block_state *zlib_block_decoder_create(s_inflate_stream *stream, block_checksum checksum_function, dword window_length)
{
	s_block_state *blocks;

	if ((blocks = (s_block_state *)stream->allocate(stream->opaque, 1, sizeof(s_block_state))) == NULL)
		return blocks;
	// The allocator receives the entry size as count and the table capacity as size. Their product is in bytes.
	if ((blocks->tables = stream->allocate(stream->opaque, k_inflate_table_entry_size, k_inflate_table_capacity)) == NULL)
	{
		stream->release(stream->opaque, blocks);
		return NULL;
	}
	if ((blocks->window = (byte *)stream->allocate(stream->opaque, 1, window_length)) == NULL)
	{
		stream->release(stream->opaque, blocks->tables);
		stream->release(stream->opaque, blocks);
		return NULL;
	}
	blocks->window_end = blocks->window + window_length;
	blocks->checksum_function = checksum_function;
	// Reset inspects the old mode to decide what to free. A new decoder owns no tree or codes yet.
	blocks->mode = _block_type;
	zlib_block_decoder_reset(blocks, stream, NULL);
	return blocks;
}

/* Frees a block decoder and everything it owns. Always returns _zlib_ok. */
// @retail 0x2cf480
long zlib_block_decoder_free(s_block_state *blocks, s_inflate_stream *stream)
{
	zlib_block_decoder_reset(blocks, stream, NULL);
	stream->release(stream->opaque, blocks->window);
	stream->release(stream->opaque, blocks->tables);
	stream->release(stream->opaque, blocks);
	return _zlib_ok;
}

/* Starts a stream over at its header, or at its blocks if it has no header. Leaves both buffer
   pointers in place. Returns _zlib_ok on success, _zlib_stream_error for a stream without a state. */
// @retail 0x2cc850
long zlib_inflate_stream_reset(s_inflate_stream *stream)
{
	if (stream == NULL || stream->state == NULL)
		return _zlib_stream_error;
	stream->total_input = stream->total_output = 0;
	stream->message = NULL;
	stream->state->mode = stream->state->raw ? _inflate_block_data : _inflate_method;
	zlib_block_decoder_reset(stream->state->blocks, stream, NULL);
	return _zlib_ok;
}

/* Frees a stream's state, not the stream itself. Returns _zlib_ok on success, _zlib_stream_error if there is no
   state or no release callback. */
// @retail 0x2cc890
long zlib_inflate_stream_free(s_inflate_stream *stream)
{
	if (stream == NULL || stream->state == NULL || stream->release == NULL)
		return _zlib_stream_error;
	if (stream->state->blocks != NULL)
		zlib_block_decoder_free(stream->state->blocks, stream);
	stream->release(stream->opaque, stream->state);
	stream->state = NULL;
	return _zlib_ok;
}

/* Allocates the stream's state and block decoder and prepares the stream for decoding. The window, which holds the
   latest output for the decoder to copy from, has 2^abs(window_log) bytes. Values 8 to 15 select a stream with a
   header and checksum, and -8 to -15 raw data without either. Returns _zlib_ok, _zlib_stream_error for a missing
   stream or bad window size, _zlib_memory_error if allocation fails, or _zlib_version_error if version does not begin
   with '1' or stream_size is wrong. */
// @retail 0x2cc8d0
long zlib_inflate_stream_initialize(s_inflate_stream *stream, long window_log, char const *version, long stream_size)
{
	if (version == NULL || version[0] != '1' || stream_size != sizeof(s_inflate_stream))
		return _zlib_version_error;
	if (stream == NULL)
		return _zlib_stream_error;
	stream->message = NULL;

	// Install missing callbacks before allocating any part of the decoder. The default allocator needs no opaque.
	if (stream->allocate == NULL)
	{
		stream->allocate = zlib_default_allocate;
		stream->opaque = NULL;
	}
	if (stream->release == NULL)
		stream->release = zlib_default_release;
	if ((stream->state = (s_inflate_state *)stream->allocate(stream->opaque, 1, sizeof(s_inflate_state))) == NULL)
		return _zlib_memory_error;
	stream->state->blocks = NULL;
	stream->state->raw = 0;

	// A negative window size exponent selects a stream without a wrapper.
	if (window_log < 0)
	{
		window_log = -window_log;
		stream->state->raw = 1;
	}
	if (window_log < k_zlib_min_window_bits || window_log > k_zlib_max_window_bits)
	{
		zlib_inflate_stream_free(stream);
		return _zlib_stream_error;
	}

	stream->state->window_log = window_log;
	if ((stream->state->blocks = zlib_block_decoder_create(stream,
		stream->state->raw ? NULL : zlib_output_checksum_update, (dword)1 << window_log)) == NULL)
	{
		zlib_inflate_stream_free(stream);
		return _zlib_memory_error;
	}
	zlib_inflate_stream_reset(stream);
	return _zlib_ok;
}

/* Unpacks one stream from source into destination in one pass. destination_size is the room on entry and the unpacked
   size on return; it is unchanged if unpacking fails. Returns _zlib_ok on success, _zlib_need_dictionary if the data
   needs a preset dictionary, or a negative error. _zlib_buffer_error means that unpacking stopped before the end of
   the data. */
// @retail 0x2cb5b0
long __stdcall zlib_unpack_buffer(byte *destination, long *destination_size, byte const *source, long source_size,
	block_allocate allocate, block_free release, void *opaque)
{
	s_inflate_stream stream;
	long result;

	stream.input = source;
	stream.input_left = source_size;
	stream.output = destination;
	stream.output_left = *destination_size;
	stream.allocate = allocate;
	stream.release = release;
	stream.opaque = opaque;
	result = zlib_inflate_stream_initialize(&stream, k_zlib_max_window_bits, "1.1.4", sizeof(stream));
	if (result != _zlib_ok)
		return result;
	result = zlib_inflate_stream_run(&stream, _zlib_finish);
	if (result != _zlib_stream_end)
	{
		zlib_inflate_stream_free(&stream);
		return result == _zlib_ok ? _zlib_buffer_error : result;
	}
	*destination_size = stream.total_output;
	result = zlib_inflate_stream_free(&stream);
	return result;
}
