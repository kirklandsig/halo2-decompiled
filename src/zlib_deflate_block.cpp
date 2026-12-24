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

/* the values of a deflate state's status */
enum
{
	_deflate_init = 42,
	_deflate_busy = 113,
	_deflate_finish = 666
};

/* the stream a deflate works on, with the same layout as s_inflate_stream */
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
typedef char assert_deflate_stream_size[(sizeof(s_deflate_stream) == 0x38) ? 1 : -1];

/* With flush 4, zlib_deflate_stream_compress tries to finish the stream and returns 1 when all
   output has been written. */
long __stdcall zlib_deflate_stream_initialize(s_deflate_stream *stream, long level, long method, long window_bits, long memory_level,
	long strategy, char const *version, long stream_size);
long __stdcall zlib_deflate_stream_compress(s_deflate_stream *stream, long flush);
long zlib_deflate_stream_free(s_deflate_stream *stream);

/* Packs source_size bytes of source into destination at the given level. destination_size holds the room on
   entry and the packed size on success. Returns 0 on success, or -5 when the room is too small. */
// @retail 0x2cb510
long __stdcall zlib_pack_buffer(byte *destination, long *destination_size, byte const *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque)
{
	s_deflate_stream stream;
	long error;

	stream.input = source;
	stream.input_left = source_size;
	stream.output = destination;
	stream.output_size = *destination_size;
	stream.allocate = allocate;
	stream.release = release;
	stream.opaque = opaque;
	error = zlib_deflate_stream_initialize(&stream, level, 8, 15, 8, 0, "1.1.4", sizeof(stream));
	if (error != 0)
		return error;
	error = zlib_deflate_stream_compress(&stream, 4);
	if (error != 1)
	{
		zlib_deflate_stream_free(&stream);
		return error == 0 ? -5 : error;
	}
	*destination_size = stream.total_output;
	error = zlib_deflate_stream_free(&stream);
	return error;
}

/* Returns -2 for a missing stream, missing state or unknown status. Otherwise frees the state and
   returns -3 if compression was in progress or 0 if the stream was new or finished. */
// @retail 0x2cbbf0
long zlib_deflate_stream_free(s_deflate_stream *stream)
{
	long status;

	if (stream == NULL || stream->state == NULL)
		return -2;
	status = stream->state->status;
	if (status != _deflate_init && status != _deflate_busy && status != _deflate_finish)
		return -2;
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
	return status == _deflate_busy ? -3 : 0;
}
