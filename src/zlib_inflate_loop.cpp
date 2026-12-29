// @flags /O2 /Gr /arch:SSE
/* The main loop of zlib 1.1.4 inflate calls zlib_block_decoder_run to unpack the blocks.
   It also checks the header and final checksum, which raw streams omit.
   It stands apart from zlib_inflate_streams.cpp because its compiler options
   differ, to match the original's code.
   zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler. */

#include "zlib_inflate_streams.h"

enum
{
	k_zlib_method_mask = 0xf,
	k_zlib_window_shift = 4,
	k_zlib_header_divisor = 31,
	k_zlib_preset_dictionary = 0x20
};

/* Takes the next input byte of a stream. The caller has checked that there is one. */
#define INFLATE_NEXT_BYTE(stream) ((stream)->input_left--, (stream)->total_input++, *(stream)->input++)

/* Decodes blocks into the stream's output until it finishes, runs out of input or output space, or fails.
   The caller passes its current result in case the decoder makes no progress. Returns _zlib_stream_end
   after the last block, _zlib_ok on a pause after progress, or _zlib_data_error for damaged data. */
long __stdcall zlib_block_decoder_run(s_block_state *blocks, s_inflate_stream *stream, long result);

// Resumes unpacking a stream until it finishes, needs more input or output space, needs a dictionary or fails.
// Each mode records where to resume. If a dictionary is required, stream->checksum identifies it.
// @retail 0x2cc9d0
long zlib_inflate_stream_run(s_inflate_stream *stream, long flush)
{
	long result;
	dword header_flags;

	if (stream == NULL || stream->state == NULL || stream->input == NULL)
		return _zlib_stream_error;

	// With no progress, running out of input gives a buffer error. After progress, flush holds
	// the result to return on a pause. A finish request still requires the end of the stream.
	flush = flush == _zlib_finish ? _zlib_buffer_error : _zlib_ok;
	result = _zlib_buffer_error;

	while (true)
	{
		switch (stream->state->mode)
		{
		// Check the method and window size packed into the first byte.
		case _inflate_method:
			if (stream->input_left == 0)
				return result;
			result = flush;
			if (((stream->state->sub.method = INFLATE_NEXT_BYTE(stream)) & k_zlib_method_mask) !=
				_zlib_deflate_method)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "unknown compression method";
				stream->state->sub.marker = _inflate_marker_bad_wrapper;
				break;
			}
			if ((stream->state->sub.method >> k_zlib_window_shift) + k_zlib_min_window_bits >
				stream->state->window_log)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "invalid window size";
				stream->state->sub.marker = _inflate_marker_bad_wrapper;
				break;
			}
			stream->state->mode = _inflate_flag;

		// Check both header bytes together before interpreting the flags.
		case _inflate_flag:
			if (stream->input_left == 0)
				return result;
			result = flush;
			header_flags = INFLATE_NEXT_BYTE(stream);
			if (((stream->state->sub.method << 8) + header_flags) % k_zlib_header_divisor)
			{
				stream->state->mode = _inflate_bad;
				stream->message = "incorrect header check";
				stream->state->sub.marker = _inflate_marker_bad_wrapper;
				break;
			}
			if (!(header_flags & k_zlib_preset_dictionary))
			{
				stream->state->mode = _inflate_block_data;
				break;
			}
			stream->state->mode = _inflate_dictionary_4;

		// Read the dictionary checksum high byte first, then ask the caller for that dictionary.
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
			return _zlib_need_dictionary;

		// Resuming without the requested dictionary makes the stream unusable.
		case _inflate_dictionary_0:
			stream->state->mode = _inflate_bad;
			stream->message = "need dictionary";
			stream->state->sub.marker = _inflate_marker_bad_data;
			return _zlib_stream_error;

		// Decode until a pause or the last block. Raw streams end here.
		case _inflate_block_data:
			result = zlib_block_decoder_run(stream->state->blocks, stream, result);
			if (result == _zlib_data_error)
			{
				stream->state->mode = _inflate_bad;
				stream->state->sub.marker = _inflate_marker_bad_data;
				break;
			}
			if (result == _zlib_ok)
				result = flush;
			if (result != _zlib_stream_end)
				return result;
			result = flush;
			// Reset saves the output checksum, if enabled, before clearing the decoder for another stream.
			zlib_block_decoder_reset(stream->state->blocks, stream, &stream->state->sub.check.computed);
			if (stream->state->raw)
			{
				stream->state->mode = _inflate_done;
				break;
			}
			stream->state->mode = _inflate_check_4;

		// Compare the four trailer bytes with the checksum of the unpacked data.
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
				stream->state->sub.marker = _inflate_marker_bad_wrapper;
				break;
			}
			stream->state->mode = _inflate_done;

		case _inflate_done:
			return _zlib_stream_end;
		case _inflate_bad:
			return _zlib_data_error;
		default:
			return _zlib_stream_error;
		}
	}
}
