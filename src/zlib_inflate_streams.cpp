// @flags /O2 /Gr
/* ZLIB_INFLATE_STREAMS.CPP: the inflate side of the zlib 1.1.4 copy the game links
   (built with the game's link-time code generation, so it takes its arguments
   in registers): unpacking a whole block with caller-supplied allocators, and
   setting up, resetting and ending an inflate stream, and the block
   decoder's allocation and reset (inflating itself is in
   src/zlib_inflate_loop.cpp). zlib is (C) 1995-2002 Jean-loup Gailly and
   Mark Adler, under the zlib license; these bodies are rebuilt from the
   game's binary */

#include "zlib_inflate_streams.h"
#include <stdlib.h>

dword __stdcall function_2ce7b0(dword checksum, byte const *buffer, dword size);

/* the default allocator of a stream that brings none */
// @retail 0x2ce780
void *__stdcall zlib_default_allocate(void *opaque, long count, long size)
{
	return calloc(count, size);
}

/* the default release of a stream that brings none */
// @retail 0x2ce7a0
void __stdcall zlib_default_release(void *opaque, void *address)
{
	free(address);
}

/* returns the block decoder to the start of a block, freeing what its mode
   holds; checksum (if not NULL) gets the check of the output so far */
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

/* allocates a block decoder with a window of window_length bytes; NULL when
   out of memory */
// @retail 0x2ce950
s_block_state *zlib_block_decoder_create(s_inflate_stream *stream, block_checksum checksum_function, dword window_length)
{
	s_block_state *blocks;

	if ((blocks = (s_block_state *)stream->allocate(stream->opaque, 1, sizeof(s_block_state))) == NULL)
		return blocks;
	if ((blocks->tables = stream->allocate(stream->opaque, 8, 1440)) == NULL)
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
	blocks->mode = _block_type;
	zlib_block_decoder_reset(blocks, stream, NULL);
	return blocks;
}

/* frees a block decoder and everything it holds */
// @retail 0x2cf480
long zlib_block_decoder_free(s_block_state *blocks, s_inflate_stream *stream)
{
	zlib_block_decoder_reset(blocks, stream, NULL);
	stream->release(stream->opaque, blocks->window);
	stream->release(stream->opaque, blocks->tables);
	stream->release(stream->opaque, blocks);
	return 0;
}

/* starts a stream over at its header (or at its blocks, without one) */
// @retail 0x2cc850
long zlib_inflate_stream_reset(s_inflate_stream *stream)
{
	if (stream == NULL || stream->state == NULL)
		return -2;
	stream->total_input = stream->total_output = 0;
	stream->message = NULL;
	stream->state->mode = stream->state->raw ? _inflate_block_data : _inflate_method;
	zlib_block_decoder_reset(stream->state->blocks, stream, NULL);
	return 0;
}

/* frees a stream's state; 0, or a negative error */
// @retail 0x2cc890
long zlib_inflate_stream_free(s_inflate_stream *stream)
{
	if (stream == NULL || stream->state == NULL || stream->release == NULL)
		return -2;
	if (stream->state->blocks != NULL)
		zlib_block_decoder_free(stream->state->blocks, stream);
	stream->release(stream->opaque, stream->state);
	stream->state = NULL;
	return 0;
}

/* sets up a stream for inflating with a window of 2^window_log bytes
   (negative: no header or checksum); 0, or a negative error */
// @retail 0x2cc8d0
long zlib_inflate_stream_initialize(s_inflate_stream *stream, long window_log, char const *version, long stream_size)
{
	if (version == NULL || version[0] != '1' || stream_size != sizeof(s_inflate_stream))
		return -6;
	if (stream == NULL)
		return -2;
	stream->message = NULL;
	if (stream->allocate == NULL)
	{
		stream->allocate = zlib_default_allocate;
		stream->opaque = NULL;
	}
	if (stream->release == NULL)
		stream->release = zlib_default_release;
	if ((stream->state = (s_inflate_state *)stream->allocate(stream->opaque, 1, sizeof(s_inflate_state))) == NULL)
		return -4;
	stream->state->blocks = NULL;
	stream->state->raw = 0;
	if (window_log < 0)
	{
		window_log = -window_log;
		stream->state->raw = 1;
	}
	if (window_log < 8 || window_log > 15)
	{
		zlib_inflate_stream_free(stream);
		return -2;
	}
	stream->state->window_log = window_log;
	if ((stream->state->blocks = zlib_block_decoder_create(stream, stream->state->raw ? NULL : function_2ce7b0,
		(dword)1 << window_log)) == NULL)
	{
		zlib_inflate_stream_free(stream);
		return -4;
	}
	zlib_inflate_stream_reset(stream);
	return 0;
}

/* inflates source into destination in one pass; destination_size is the room
   on entry and the size produced on return; 0, or a negative error */
// @retail 0x2cb5b0
long __stdcall zlib_unpack_buffer(byte *destination, long *destination_size, byte const *source, long source_size,
	block_allocate allocate, block_free release, void *opaque)
{
	s_inflate_stream stream;
	long error;

	stream.input = source;
	stream.input_left = source_size;
	stream.output = destination;
	stream.output_size = *destination_size;
	stream.allocate = allocate;
	stream.release = release;
	stream.opaque = opaque;
	error = zlib_inflate_stream_initialize(&stream, 15, "1.1.4", sizeof(stream));
	if (error != 0)
		return error;
	error = zlib_inflate_stream_run(&stream, 4);
	if (error != 1)
	{
		zlib_inflate_stream_free(&stream);
		return error == 0 ? -5 : error;
	}
	*destination_size = stream.total_output;
	error = zlib_inflate_stream_free(&stream);
	return error;
}
