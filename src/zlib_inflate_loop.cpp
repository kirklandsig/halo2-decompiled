// @flags /O2 /Gr /arch:SSE
/* The main loop of the game's copy of zlib 1.1.4 inflate: it reads the stream's header, has the blocks
   decoded and compares the checksum at the end. The rest is in zlib_inflate_streams.cpp; this function has
   its own file because it needs other compiler flags to match the original's code.
   zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler. */

#include "zlib_inflate_streams.h"

/* Takes the next input byte of a stream. The caller has checked that there is one. */
#define INFLATE_NEXT_BYTE(stream) ((stream)->input_left--, (stream)->total_input++, *(stream)->input++)

/* Decodes the stream's blocks into its output. Returns 1 after the last block, -3 if the data is damaged. */
long __stdcall zlib_block_decoder_run(s_block_state *blocks, s_inflate_stream *stream, long result);

/* Inflates as much of the stream's input as it can. The state keeps the place, so a later call goes on where
   the input ran out. Returns 0 after some progress, 1 at the end of the stream, 2 if the data needs a preset
   dictionary (its checksum is then in stream->checksum), or a negative error: -2 for an unusable stream, -3
   for damaged data, -5 for no progress. With flush 4 every stop before the end of the stream gives -5. */
// @retail 0x2cc9d0
long zlib_inflate_stream_run(s_inflate_stream *stream, long flush)
{
	long result;
	dword flags;

	if (stream == NULL || stream->state == NULL || stream->input == NULL)
		return -2;
	flush = flush == 4 ? -5 : 0;
	result = -5;
	while (true)
	{
		switch (stream->state->mode)
		{
		/* The first header byte: the low four bits are the method, which must be 8; the high four bits plus 8
		   are the window size as a power of two. */
		case _inflate_method:
			if (stream->input_left == 0)
				return result;
			result = flush;
			if (((stream->state->sub.method = INFLATE_NEXT_BYTE(stream)) & 0xf) != 8)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "unknown compression method";
				stream->state->sub.marker = 5;
				break;
			}
			if ((stream->state->sub.method >> 4) + 8 > stream->state->window_log)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "invalid window size";
				stream->state->sub.marker = 5;
				break;
			}
			stream->state->mode = _inflate_flag;
		/* The second header byte: the two bytes together are a multiple of 31, and bit 0x20 says that the
		   checksum of a preset dictionary follows. */
		case _inflate_flag:
			if (stream->input_left == 0)
				return result;
			result = flush;
			flags = INFLATE_NEXT_BYTE(stream);
			if (((stream->state->sub.method << 8) + flags) % 31)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "incorrect header check";
				stream->state->sub.marker = 5;
				break;
			}
			if (!(flags & 0x20))
			{
				stream->state->mode = _inflate_block_data;
				break;
			}
			stream->state->mode = _inflate_dictionary_4;
		case _inflate_dictionary_4:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected = (dword)INFLATE_NEXT_BYTE(stream) << 24;
			stream->state->mode = _inflate_dictionary_3;
		case _inflate_dictionary_3:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream) << 16;
			stream->state->mode = _inflate_dictionary_2;
		case _inflate_dictionary_2:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream) << 8;
			stream->state->mode = _inflate_dictionary_1;
		case _inflate_dictionary_1:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream);
			stream->checksum = stream->state->sub.check.expected;
			stream->state->mode = _inflate_dictionary_0;
			return 2;
		/* Reached only by calling again after the result 2. */
		case _inflate_dictionary_0:
			stream->state->mode = _inflate_bad;
			stream->message = "need dictionary";
			stream->state->sub.marker = 0;
			return -2;
		case _inflate_block_data:
			result = zlib_block_decoder_run(stream->state->blocks, stream, result);
			if (result == -3)
			{
				stream->state->mode = _inflate_bad;
				stream->state->sub.marker = 0;
				break;
			}
			if (result == 0)
				result = flush;
			if (result != 1)
				return result;
			result = flush;
			zlib_block_decoder_reset(stream->state->blocks, stream, &stream->state->sub.check.computed);
			if (stream->state->raw)
			{
				stream->state->mode = _inflate_done;
				break;
			}
			stream->state->mode = _inflate_check_4;
		case _inflate_check_4:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected = (dword)INFLATE_NEXT_BYTE(stream) << 24;
			stream->state->mode = _inflate_check_3;
		case _inflate_check_3:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream) << 16;
			stream->state->mode = _inflate_check_2;
		case _inflate_check_2:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream) << 8;
			stream->state->mode = _inflate_check_1;
		case _inflate_check_1:
			if (stream->input_left == 0)
				return result;
			result = flush;
			stream->state->sub.check.expected += (dword)INFLATE_NEXT_BYTE(stream);
			if (stream->state->sub.check.computed != stream->state->sub.check.expected)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "incorrect data check";
				stream->state->sub.marker = 5;
				break;
			}
			stream->state->mode = _inflate_done;
		case _inflate_done:
			return 1;
		case _inflate_bad:
			return -3;
		default:
			return -2;
		}
	}
}
