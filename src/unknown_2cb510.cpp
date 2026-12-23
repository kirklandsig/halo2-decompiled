// @flags /O2 /Gr
/* UNKNOWN_2CB510.CPP: the deflate side of the zlib 1.1.4 copy the game links
   (built with the game's link-time code generation, so it takes its arguments
   in registers): packing a whole block with caller-supplied allocators, and
   ending a deflate stream. zlib is (C) 1995-2002 Jean-loup Gailly and Mark
   Adler, under the zlib license; these bodies are rebuilt from the game's
   binary */

#include "unknown_2cb5b0.h"

/* the private state of a deflate stream, as far as it is read here */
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

/* the deflate stream's states */
enum
{
	_deflate_init = 42,
	_deflate_busy = 113,
	_deflate_finish = 666
};

/* the stream a deflate works on (zlib's z_stream, as s_inflate_stream) */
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

long __stdcall function_2cb640(s_deflate_stream *stream, long level, long method, long window_bits, long memory_level,
	long strategy, char const *version, long stream_size);
long __stdcall function_2cb960(s_deflate_stream *stream, long flush);
long function_2cbbf0(s_deflate_stream *stream);

/* packs source_size bytes of source into destination at the given level;
   destination_size holds the room on entry and the packed size on return */
// score 44: only the calls to the stubs differ; retail passes 0x2cb640 the version, window bits and stream in
// EAX/ECX/EDX and 0x2cb960 the stream in EBX. BLOCKED-BY 0x2cb640, 0x2cb960.
// @retail 0x2cb510
long __stdcall function_2cb510(byte *destination, long *destination_size, byte const *source, long source_size,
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
	error = function_2cb640(&stream, level, 8, 15, 8, 0, "1.1.4", sizeof(stream));
	if (error != 0)
		return error;
	error = function_2cb960(&stream, 4);
	if (error != 1)
	{
		function_2cbbf0(&stream);
		return error == 0 ? -5 : error;
	}
	*destination_size = stream.total_output;
	error = function_2cbbf0(&stream);
	return error;
}

/* frees a deflate stream's state; -3 when it was ended mid-stream */
// @retail 0x2cbbf0
long function_2cbbf0(s_deflate_stream *stream)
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
