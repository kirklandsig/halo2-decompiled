// @flags /O2 /Ob1 /Gr /arch:SSE
/* UNKNOWN_2CB640.CPP: the deflate side of the zlib 1.1.4 copy the game links
   (deflate.c: setting up, resetting, running and ending a deflate stream, and
   its stored, fast and lazy block compressors; the Huffman trees are in
   src/unknown_2ccdc0.cpp). Built with the game's link-time code generation,
   so most of it takes its arguments in registers; built for SSE (it selects
   with cmov) and without automatic inlining (retail calls every helper).
   zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler, under the zlib
   license; these bodies are rebuilt from the game's binary */

#include "unknown_2cb640.h"
#include <string.h>

void *__stdcall function_2ce780(void *opaque, long count, long size);
void __stdcall function_2ce7a0(void *opaque, void *address);
dword __stdcall function_2ce7b0(dword checksum, byte const *buffer, dword size);

/* what a block compressor reports */
enum
{
	_block_need_more = 0,
	_block_done,
	_block_finish_started,
	_block_finish_done
};

typedef long (__stdcall *block_compressor)(s_deflate_state *s, long flush);

/* how hard each compression level works */
struct s_compression_level
{
	word good_length;
	word max_lazy;
	word nice_length;
	word max_chain;
	block_compressor compress;
};

long __stdcall function_2cc020(s_deflate_state *s, long flush);
long __stdcall function_2cc170(s_deflate_state *s, long flush);
long __stdcall function_2cc470(s_deflate_state *s, long flush);

/* the configuration table of zlib's levels 0 to 9 */
s_compression_level const g_44f970[10] =
{
	{0, 0, 0, 0, function_2cc020},
	{4, 4, 8, 4, function_2cc170},
	{4, 5, 16, 8, function_2cc170},
	{4, 6, 32, 32, function_2cc170},
	{4, 4, 16, 16, function_2cc470},
	{8, 16, 32, 32, function_2cc470},
	{8, 16, 128, 128, function_2cc470},
	{8, 32, 128, 256, function_2cc470},
	{32, 128, 258, 1024, function_2cc470},
	{32, 258, 258, 4096, function_2cc470}
};

/* zlib's version, which a stream's user must agree with */
char const *g_475d80 = "1.1.4";

/* zlib's error messages, from Z_NEED_DICT (2) down to Z_VERSION_ERROR (-6) */
char const *g_475dc0[10] =
{
	"need dictionary",
	"stream end",
	"",
	"file error",
	"stream error",
	"data error",
	"insufficient memory",
	"buffer error",
	"incompatible version",
	""
};

#define ERROR_MESSAGE(error) g_475dc0[2 - (error)]

#define UPDATE_HASH(s, h, c) (h = (((h) << (s)->hash_shift) ^ (c)) & (s)->hash_mask)
#define INSERT_STRING(s, string, match_head) \
	(UPDATE_HASH(s, (s)->insert_hash, (s)->window[(string) + (MIN_MATCH - 1)]), \
	(s)->previous[(string) & (s)->window_mask] = match_head = (s)->head[(s)->insert_hash], \
	(s)->head[(s)->insert_hash] = (word)(string))
#define CLEAR_HASH(s) \
	(s)->head[(s)->hash_size - 1] = 0; \
	memset((byte *)(s)->head, 0, (unsigned)((s)->hash_size - 1) * sizeof(*(s)->head));

#define TOO_FAR 4096

long __stdcall function_2cb850(s_deflate_stream *stream);
long __stdcall function_2cbbf0(s_deflate_stream *stream);
void __stdcall function_2cbd00(s_deflate_state *s);

/* sets up a stream for deflating; 0, or a negative error */
// @retail 0x2cb640
long __stdcall function_2cb640(s_deflate_stream *stream, long level, long method, long window_bits, long memory_level,
	long strategy, char const *version, long stream_size)
{
	s_deflate_state *s;
	long raw = 0;
	word *overlay;

	if (version == NULL || version[0] != g_475d80[0] || stream_size != sizeof(s_deflate_stream))
		return -6;
	if (stream == NULL)
		return -2;
	stream->message = NULL;
	if (stream->allocate == NULL)
	{
		stream->allocate = function_2ce780;
		stream->opaque = NULL;
	}
	if (stream->release == NULL)
		stream->release = function_2ce7a0;
	if (level == -1)
		level = 6;
	if (window_bits < 0)
	{
		raw = 1;
		window_bits = -window_bits;
	}
	if (memory_level < 1 || memory_level > 9 || method != 8 || window_bits < 9 || window_bits > 15 || level < 0 ||
		level > 9 || strategy < 0 || strategy > 2)
		return -2;
	s = (s_deflate_state *)stream->allocate(stream->opaque, 1, sizeof(s_deflate_state));
	if (s == NULL)
		return -4;
	stream->state = s;
	s->stream = stream;
	s->raw = raw;
	s->window_bits = window_bits;
	s->window_size = 1 << s->window_bits;
	s->window_mask = s->window_size - 1;
	s->hash_bits = memory_level + 7;
	s->hash_size = 1 << s->hash_bits;
	s->hash_mask = s->hash_size - 1;
	s->hash_shift = (s->hash_bits + MIN_MATCH - 1) / MIN_MATCH;
	s->window = (byte *)stream->allocate(stream->opaque, s->window_size, 2 * sizeof(byte));
	s->previous = (word *)stream->allocate(stream->opaque, s->window_size, sizeof(word));
	s->head = (word *)stream->allocate(stream->opaque, s->hash_size, sizeof(word));
	s->literal_buffer_size = 1 << (memory_level + 6);
	overlay = (word *)stream->allocate(stream->opaque, s->literal_buffer_size, sizeof(word) + 2);
	s->pending_buffer = (byte *)overlay;
	s->pending_buffer_size = s->literal_buffer_size * (sizeof(word) + 2L);
	if (s->window == NULL || s->previous == NULL || s->head == NULL || s->pending_buffer == NULL)
	{
		stream->message = ERROR_MESSAGE(-4);
		function_2cbbf0(stream);
		return -4;
	}
	s->distance_buffer = overlay + s->literal_buffer_size / sizeof(word);
	s->literal_buffer = s->pending_buffer + (1 + sizeof(word)) * s->literal_buffer_size;
	s->level = level;
	s->strategy = strategy;
	s->method = (byte)method;
	return function_2cb850(stream);
}

/* starts a stream over; 0, or -2 when it is no stream */
// @retail 0x2cb850
long __stdcall function_2cb850(s_deflate_stream *stream)
{
	s_deflate_state *s;

	if (stream == NULL || stream->state == NULL || stream->allocate == NULL || stream->release == NULL)
		return -2;
	stream->total_input = stream->total_output = 0;
	stream->message = NULL;
	stream->data_type = 2;
	s = stream->state;
	s->pending = 0;
	s->pending_output = s->pending_buffer;
	if (s->raw < 0)
		s->raw = 0;
	s->status = s->raw ? _deflate_busy : _deflate_init;
	stream->checksum = 1;
	s->last_flush = 0;
	function_2ccdc0(s);
	function_2cbd00(s);
	return 0;
}

/* puts a 16-bit value in the pending output, high byte first */
// @retail 0x2cb8c0
void __stdcall function_2cb8c0(s_deflate_state *s, dword b)
{
	s->pending_buffer[s->pending++] = (byte)(b >> 8);
	s->pending_buffer[s->pending++] = (byte)(b & 0xff);
}

/* copies as much pending output as fits to the stream's output */
// @retail 0x2cb8f0
void __stdcall function_2cb8f0(s_deflate_stream *stream)
{
	unsigned length = stream->state->pending;

	if (length > stream->output_size)
		length = stream->output_size;
	if (length == 0)
		return;
	memcpy(stream->output, stream->state->pending_output, length);
	stream->output += length;
	stream->state->pending_output += length;
	stream->total_output += length;
	stream->output_size -= length;
	stream->state->pending -= length;
	if (stream->state->pending == 0)
		stream->state->pending_output = stream->state->pending_buffer;
}

/* deflates as much input as there is room for; flush 4 finishes the stream. 0, 1 at its end, or a negative error */
// @retail 0x2cb960
long __stdcall function_2cb960(s_deflate_stream *stream, long flush)
{
	long old_flush;
	s_deflate_state *s;

	if (stream == NULL || stream->state == NULL || flush > 4 || flush < 0)
		return -2;
	s = stream->state;
	if (stream->output == NULL || (stream->input == NULL && stream->input_left != 0) ||
		(s->status == _deflate_finish && flush != 4))
	{
		stream->message = ERROR_MESSAGE(-2);
		return -2;
	}
	if (stream->output_size == 0)
	{
		stream->message = ERROR_MESSAGE(-5);
		return -5;
	}
	s->stream = stream;
	old_flush = s->last_flush;
	s->last_flush = flush;
	if (s->status == _deflate_init)
	{
		dword header = (8 + ((s->window_bits - 8) << 4)) << 8;
		dword level_flags = (s->level - 1) >> 1;

		if (level_flags > 3)
			level_flags = 3;
		header |= level_flags << 6;
		if (s->string_start != 0)
			header |= 0x20;
		header += 31 - (header % 31);
		s->status = _deflate_busy;
		function_2cb8c0(s, header);
		if (s->string_start != 0)
		{
			function_2cb8c0(s, (dword)(stream->checksum >> 16));
			function_2cb8c0(s, (dword)(stream->checksum & 0xffff));
		}
		stream->checksum = 1;
	}
	if (s->pending != 0)
	{
		function_2cb8f0(stream);
		if (stream->output_size == 0)
		{
			s->last_flush = -1;
			return 0;
		}
	}
	else if (stream->input_left == 0 && flush <= old_flush && flush != 4)
	{
		stream->message = ERROR_MESSAGE(-5);
		return -5;
	}
	if (s->status == _deflate_finish && stream->input_left != 0)
	{
		stream->message = ERROR_MESSAGE(-5);
		return -5;
	}
	if (stream->input_left != 0 || s->lookahead != 0 || (flush != 0 && s->status != _deflate_finish))
	{
		long state;

		state = g_44f970[s->level].compress(s, flush);
		if (state == _block_finish_started || state == _block_finish_done)
			s->status = _deflate_finish;
		if (state == _block_need_more || state == _block_finish_started)
		{
			if (stream->output_size == 0)
				s->last_flush = -1;
			return 0;
		}
		if (state == _block_done)
		{
			if (flush == 1)
				function_2cdd80(s);
			else
			{
				function_2cdce0(s, NULL, 0, 0);
				if (flush == 3)
				{
					CLEAR_HASH(s);
				}
			}
			function_2cb8f0(stream);
			if (stream->output_size == 0)
			{
				s->last_flush = -1;
				return 0;
			}
		}
	}
	if (flush != 4)
		return 0;
	if (s->raw)
		return 1;
	function_2cb8c0(s, (dword)(stream->checksum >> 16));
	function_2cb8c0(s, (dword)(stream->checksum & 0xffff));
	function_2cb8f0(stream);
	s->raw = -1;
	return s->pending != 0 ? 0 : 1;
}

/* frees everything a deflate stream holds; 0, -3 when it ends in the middle of its data, -2 when it is no stream */
// @retail 0x2cbbf0
long __stdcall function_2cbbf0(s_deflate_stream *stream)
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

/* reads up to size bytes of the stream's input into buffer (and into its checksum); the count read */
// @retail 0x2cbc90
long __stdcall function_2cbc90(s_deflate_stream *stream, byte *buffer, unsigned size)
{
	unsigned length = stream->input_left;

	if (length > size)
		length = size;
	if (length == 0)
		return 0;
	stream->input_left -= length;
	if (!stream->state->raw)
		stream->checksum = function_2ce7b0(stream->checksum, stream->input, length);
	memcpy(buffer, stream->input, length);
	stream->input += length;
	stream->total_input += length;
	return (long)length;
}

/* sets up the longest-match state of a new stream */
// @retail 0x2cbd00
void __stdcall function_2cbd00(s_deflate_state *s)
{
	s->window_length = (dword)2L * s->window_size;
	CLEAR_HASH(s);
	s->max_lazy_match = g_44f970[s->level].max_lazy;
	s->good_match = g_44f970[s->level].good_length;
	s->nice_match = g_44f970[s->level].nice_length;
	s->max_chain_length = g_44f970[s->level].max_chain;
	s->string_start = 0;
	s->block_start = 0L;
	s->lookahead = 0;
	s->match_length = s->previous_length = MIN_MATCH - 1;
	s->match_available = 0;
	s->insert_hash = 0;
}

/* the length of the longest match at the current string along the hash chain from current_match (and its start
   in match_start) */
// @retail 0x2cbd90
dword __stdcall function_2cbd90(s_deflate_state *s, dword current_match)
{
	unsigned chain_length = s->max_chain_length;
	byte *scan = s->window + s->string_start;
	byte *match;
	long length;
	long best_length = s->previous_length;
	long nice_match = s->nice_match;
	dword limit = s->string_start > (dword)MAX_DIST(s) ? s->string_start - (dword)MAX_DIST(s) : 0;
	word *previous = s->previous;
	dword window_mask = s->window_mask;
	byte *string_end = s->window + s->string_start + MAX_MATCH;
	byte scan_end1 = scan[best_length - 1];
	byte scan_end = scan[best_length];

	if (s->previous_length >= s->good_match)
		chain_length >>= 2;
	if ((dword)nice_match > s->lookahead)
		nice_match = s->lookahead;
	do
	{
		match = s->window + current_match;
		if (match[best_length] != scan_end || match[best_length - 1] != scan_end1 || *match != *scan ||
			*++match != scan[1])
			continue;
		scan += 2, match++;
		do
		{
		} while (*++scan == *++match && *++scan == *++match && *++scan == *++match && *++scan == *++match &&
			*++scan == *++match && *++scan == *++match && *++scan == *++match && *++scan == *++match &&
			scan < string_end);
		length = MAX_MATCH - (long)(string_end - scan);
		scan = string_end - MAX_MATCH;
		if (length > best_length)
		{
			s->match_start = current_match;
			best_length = length;
			if (length >= nice_match)
				break;
			scan_end1 = scan[best_length - 1];
			scan_end = scan[best_length];
		}
	} while ((current_match = previous[current_match & window_mask]) > limit && --chain_length != 0);
	if ((dword)best_length <= s->lookahead)
		return (dword)best_length;
	return s->lookahead;
}

/* reads more input into the window when the lookahead runs short, sliding the window when it is full */
// @retail 0x2cbf00
void __stdcall function_2cbf00(s_deflate_state *s)
{
	unsigned n, m;
	word *p;
	unsigned more;
	dword window_size = s->window_size;

	do
	{
		more = (unsigned)(s->window_length - (dword)s->lookahead - (dword)s->string_start);
		if (more == 0 && s->string_start == 0 && s->lookahead == 0)
			more = window_size;
		else if (more == (unsigned)-1)
			more--;
		else if (s->string_start >= window_size + MAX_DIST(s))
		{
			memcpy(s->window, s->window + window_size, (unsigned)window_size);
			s->match_start -= window_size;
			s->string_start -= window_size;
			s->block_start -= (long)window_size;
			n = s->hash_size;
			p = &s->head[n];
			do
			{
				m = *--p;
				*p = (word)(m >= window_size ? m - window_size : 0);
			} while (--n);
			n = window_size;
			p = &s->previous[n];
			do
			{
				m = *--p;
				*p = (word)(m >= window_size ? m - window_size : 0);
			} while (--n);
			more += window_size;
		}
		if (s->stream->input_left == 0)
			return;
		n = function_2cbc90(s->stream, s->window + s->string_start + s->lookahead, more);
		s->lookahead += n;
		if (s->lookahead >= MIN_MATCH)
		{
			s->insert_hash = s->window[s->string_start];
			UPDATE_HASH(s, s->insert_hash, s->window[s->string_start + 1]);
		}
	} while (s->lookahead < MIN_LOOKAHEAD && s->stream->input_left != 0);
}

/* ends the current block at the current string (eof: as the last block) and flushes it */
#define FLUSH_BLOCK_ONLY(s, eof) \
	{ \
		function_2cdf70(s, (s)->block_start >= 0L ? (char *)&(s)->window[(unsigned)(s)->block_start] : (char *)NULL, \
			(dword)((long)(s)->string_start - (s)->block_start), (eof)); \
		(s)->block_start = (s)->string_start; \
		function_2cb8f0((s)->stream); \
	}
#define FLUSH_BLOCK(s, eof) \
	{ \
		FLUSH_BLOCK_ONLY(s, eof); \
		if ((s)->stream->output_size == 0) \
			return (eof) ? _block_finish_started : _block_need_more; \
	}

/* level 0: copies the input into stored blocks */
// @retail 0x2cc020
long __stdcall function_2cc020(s_deflate_state *s, long flush)
{
	dword max_block_size = 0xffff;
	dword max_start;

	if (max_block_size > s->pending_buffer_size - 5)
		max_block_size = s->pending_buffer_size - 5;
	for (;;)
	{
		if (s->lookahead <= 1)
		{
			function_2cbf00(s);
			if (s->lookahead == 0 && flush == 0)
				return _block_need_more;
			if (s->lookahead == 0)
				break;
		}
		s->string_start += s->lookahead;
		s->lookahead = 0;
		max_start = s->block_start + max_block_size;
		if (s->string_start == 0 || (dword)s->string_start >= max_start)
		{
			s->lookahead = (dword)(s->string_start - max_start);
			s->string_start = (dword)max_start;
			FLUSH_BLOCK(s, 0);
		}
		if (s->string_start - (dword)s->block_start >= MAX_DIST(s))
		{
			FLUSH_BLOCK(s, 0);
		}
	}
	FLUSH_BLOCK(s, flush == 4);
	return flush == 4 ? _block_finish_done : _block_done;
}

/* levels 1 to 3: takes each match as it is found, inserting new strings only for short matches */
// @retail 0x2cc170
long __stdcall function_2cc170(s_deflate_state *s, long flush)
{
	dword hash_head = 0;
	long block_flush;

	for (;;)
	{
		if (s->lookahead < MIN_LOOKAHEAD)
		{
			function_2cbf00(s);
			if (s->lookahead < MIN_LOOKAHEAD && flush == 0)
				return _block_need_more;
			if (s->lookahead == 0)
				break;
		}
		if (s->lookahead >= MIN_MATCH)
		{
			INSERT_STRING(s, s->string_start, hash_head);
		}
		if (hash_head != 0 && s->string_start - hash_head <= MAX_DIST(s))
		{
			if (s->strategy != 2)
				s->match_length = function_2cbd90(s, hash_head);
		}
		if (s->match_length >= MIN_MATCH)
		{
			TALLY_DISTANCE(s, s->string_start - s->match_start, s->match_length - MIN_MATCH, block_flush);
			s->lookahead -= s->match_length;
			if (s->match_length <= s->max_lazy_match && s->lookahead >= MIN_MATCH)
			{
				s->match_length--;
				do
				{
					s->string_start++;
					INSERT_STRING(s, s->string_start, hash_head);
				} while (--s->match_length != 0);
				s->string_start++;
			}
			else
			{
				s->string_start += s->match_length;
				s->match_length = 0;
				s->insert_hash = s->window[s->string_start];
				UPDATE_HASH(s, s->insert_hash, s->window[s->string_start + 1]);
			}
		}
		else
		{
			TALLY_LITERAL(s, s->window[s->string_start], block_flush);
			s->lookahead--;
			s->string_start++;
		}
		if (block_flush)
			FLUSH_BLOCK(s, 0);
	}
	FLUSH_BLOCK(s, flush == 4);
	return flush == 4 ? _block_finish_done : _block_done;
}

/* levels 4 to 9: lazy matching, taking a match only when the next string has no longer one */
// @retail 0x2cc470
long __stdcall function_2cc470(s_deflate_state *s, long flush)
{
	dword hash_head = 0;
	long block_flush;

	for (;;)
	{
		if (s->lookahead < MIN_LOOKAHEAD)
		{
			function_2cbf00(s);
			if (s->lookahead < MIN_LOOKAHEAD && flush == 0)
				return _block_need_more;
			if (s->lookahead == 0)
				break;
		}
		if (s->lookahead >= MIN_MATCH)
		{
			INSERT_STRING(s, s->string_start, hash_head);
		}
		s->previous_length = s->match_length, s->previous_match = s->match_start;
		s->match_length = MIN_MATCH - 1;
		if (hash_head != 0 && s->previous_length < s->max_lazy_match && s->string_start - hash_head <= MAX_DIST(s))
		{
			if (s->strategy != 2)
				s->match_length = function_2cbd90(s, hash_head);
			if (s->match_length <= 5 &&
				(s->strategy == 1 || (s->match_length == MIN_MATCH && s->string_start - s->match_start > TOO_FAR)))
				s->match_length = MIN_MATCH - 1;
		}
		if (s->previous_length >= MIN_MATCH && s->match_length <= s->previous_length)
		{
			dword max_insert = s->string_start + s->lookahead - MIN_MATCH;

			TALLY_DISTANCE(s, s->string_start - 1 - s->previous_match, s->previous_length - MIN_MATCH, block_flush);
			s->lookahead -= s->previous_length - 1;
			s->previous_length -= 2;
			do
			{
				if (++s->string_start <= max_insert)
				{
					INSERT_STRING(s, s->string_start, hash_head);
				}
			} while (--s->previous_length != 0);
			s->match_available = 0;
			s->match_length = MIN_MATCH - 1;
			s->string_start++;
			if (block_flush)
				FLUSH_BLOCK(s, 0);
		}
		else if (s->match_available)
		{
			TALLY_LITERAL(s, s->window[s->string_start - 1], block_flush);
			if (block_flush)
			{
				FLUSH_BLOCK_ONLY(s, 0);
			}
			s->string_start++;
			s->lookahead--;
			if (s->stream->output_size == 0)
				return _block_need_more;
		}
		else
		{
			s->match_available = 1;
			s->string_start++;
			s->lookahead--;
		}
	}
	if (s->match_available)
	{
		TALLY_LITERAL(s, s->window[s->string_start - 1], block_flush);
		s->match_available = 0;
	}
	FLUSH_BLOCK(s, flush == 4);
	return flush == 4 ? _block_finish_done : _block_done;
}
