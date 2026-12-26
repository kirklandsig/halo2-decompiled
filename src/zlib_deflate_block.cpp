// @flags /O2 /Gr
/* The deflate side of the game's copy of zlib 1.1.4: packing a whole buffer with the caller's allocator, and
   freeing a deflate stream. zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler. */

#include "zlib_inflate_streams.h"

/* the state of a deflate stream, as far as it is read here */
struct s_deflate_state
{
	void *stream;
	long status;
	byte *pending_buffer;
	byte unknown0c[0x30 - 0xc];
	byte *window;
	dword window_size;
	word *previous;
	word *head;
};
CHECK_OFFSET(s_deflate_state, window, 0x30);

/* The settings of every stream that zlib_pack_buffer makes, for the memory_level and strategy of
   zlib_deflate_stream_initialize. */
enum
{
	k_deflate_memory_level = 8,
	k_deflate_strategy = 0
};

/* What a deflate stream is doing (s_deflate_state::status). */
enum
{
	_deflate_init = 42,
	_deflate_busy = 113,
	_deflate_finish = 666
};

// The stream layout is shared with inflate. Only the state pointer has a different type.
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
	long content_kind;
	dword checksum;
	dword reserved;
};
CHECK_SIZE(s_deflate_stream, 0x38);

/* These functions of the library prepare a stream and pack its input. With flush set to _zlib_finish,
   zlib_deflate_stream_compress tries to finish the stream and returns _zlib_stream_end when all output has
   been written. */
long __stdcall zlib_deflate_stream_initialize(s_deflate_stream *stream, long level, long method, long window_bits,
	long memory_level, long strategy, char const *version, long stream_size);
long __stdcall zlib_deflate_stream_compress(s_deflate_stream *stream, long flush);
long zlib_deflate_stream_free(s_deflate_stream *stream);

/* Packs source_size bytes of source into destination at the given level. destination_size holds the room on
   entry and the packed size on success. Returns _zlib_ok on success, _zlib_buffer_error when the room is too
   small or another negative error. */
// @retail 0x2cb510
long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, byte const *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque)
{
	s_deflate_stream stream;
	long result;

	stream.input = source;
	stream.input_left = source_size;
	stream.output = destination;
	stream.output_size = *destination_size;
	stream.allocate = allocate;
	stream.release = release;
	stream.opaque = opaque;
	result = zlib_deflate_stream_initialize(&stream, level, _zlib_deflate_method, k_zlib_max_window_bits,
		k_deflate_memory_level, k_deflate_strategy, "1.1.4", sizeof(stream));
	if (result != _zlib_ok)
		return result;

	// This is the only compression call. Even _zlib_ok means the output buffer was too small to finish.
	result = zlib_deflate_stream_compress(&stream, _zlib_finish);
	if (result != _zlib_stream_end)
	{
		zlib_deflate_stream_free(&stream);
		return result == _zlib_ok ? _zlib_buffer_error : result;
	}
	*destination_size = stream.total_output;
	result = zlib_deflate_stream_free(&stream);
	return result;
}

// Frees the compression stream's buffers and state. Reports a data error after freeing a busy stream.
// A missing stream, missing state or unknown status gives a stream error without freeing anything.
// @retail 0x2cbbf0
long zlib_deflate_stream_free(s_deflate_stream *stream)
{
	long status;

	if (stream == NULL || stream->state == NULL)
		return _zlib_stream_error;
	status = stream->state->status;
	if (status != _deflate_init && status != _deflate_busy && status != _deflate_finish)
		return _zlib_stream_error;
	if (stream->state->pending_buffer)
		stream->release(stream->opaque, stream->state->pending_buffer);
	if (stream->state->head)
		stream->release(stream->opaque, stream->state->head);
	if (stream->state->previous)
		stream->release(stream->opaque, stream->state->previous);
	if (stream->state->window)
		stream->release(stream->opaque, stream->state->window);
	stream->release(stream->opaque, stream->state);
	stream->state = NULL;
	return status == _deflate_busy ? _zlib_data_error : _zlib_ok;
}
