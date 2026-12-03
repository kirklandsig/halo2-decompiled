// @flags /O2 /Gr /arch:SSE
/* UNKNOWN_2CC9D0.CPP: the inflate loop of the game's zlib 1.1.4 copy (the
   rest of it is in src/unknown_2cb5b0.cpp; this part is built for SSE, so it
   selects with cmov). zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler,
   under the zlib license; this body is rebuilt from the game's binary */

#include "unknown_2cb5b0.h"
#include <string.h>

/* takes the next input byte of a stream (the caller has checked there is one) */
#define INFLATE_NEXT_BYTE(stream) ((stream)->input_left--, (stream)->total_input++, *(stream)->input++)

long __stdcall function_2ce9e0(s_block_state *blocks, s_inflate_stream *stream, long result);

/* inflates as much of the stream's input as it can; flush 4 asks for the
   end of the stream. 0, 1 at its end, 2 for a preset dictionary, or a
   negative error */
// @retail 0x2cc9d0
long function_2cc9d0(s_inflate_stream *stream, long flush)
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
		case _inflate_dictionary_0:
			stream->state->mode = _inflate_bad;
			stream->message = "need dictionary";
			stream->state->sub.marker = 0;
			return -2;
		case _inflate_block_data:
			result = function_2ce9e0(stream->state->blocks, stream, result);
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
			function_2ce8e0(stream->state->blocks, stream, &stream->state->sub.check.computed);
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

#define BMAX 15
#define MANY 1440

enum
{
	_codes_start = 0,
	_codes_len,
	_codes_len_ext,
	_codes_dist,
	_codes_dist_ext,
	_codes_copy,
	_codes_lit,
	_codes_wash,
	_codes_end,
	_codes_bad_code
};

static dword inflate_mask[17] =
{
	0x0000, 0x0001, 0x0003, 0x0007, 0x000f, 0x001f, 0x003f, 0x007f, 0x00ff,
	0x01ff, 0x03ff, 0x07ff, 0x0fff, 0x1fff, 0x3fff, 0x7fff, 0xffff
};

static dword const border[19] =
{
	16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static dword const cplens[31] =
{
	3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
	35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 0, 0
};

static dword const cplext[31] =
{
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0, 112, 112
};

static dword const cpdist[30] =
{
	1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
	257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};

static dword const cpdext[30] =
{
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
	7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static dword fixed_bl = 9;
static dword fixed_bd = 5;

static s_inflate_huft fixed_tl[512] =
{
	{96, 7, 256}, {0, 8, 80}, {0, 8, 16}, {84, 8, 115}, {82, 7, 31}, {0, 8, 112}, {0, 8, 48}, {0, 9, 192},
	{80, 7, 10}, {0, 8, 96}, {0, 8, 32}, {0, 9, 160}, {0, 8, 0}, {0, 8, 128}, {0, 8, 64}, {0, 9, 224},
	{80, 7, 6}, {0, 8, 88}, {0, 8, 24}, {0, 9, 144}, {83, 7, 59}, {0, 8, 120}, {0, 8, 56}, {0, 9, 208},
	{81, 7, 17}, {0, 8, 104}, {0, 8, 40}, {0, 9, 176}, {0, 8, 8}, {0, 8, 136}, {0, 8, 72}, {0, 9, 240},
	{80, 7, 4}, {0, 8, 84}, {0, 8, 20}, {85, 8, 227}, {83, 7, 43}, {0, 8, 116}, {0, 8, 52}, {0, 9, 200},
	{81, 7, 13}, {0, 8, 100}, {0, 8, 36}, {0, 9, 168}, {0, 8, 4}, {0, 8, 132}, {0, 8, 68}, {0, 9, 232},
	{80, 7, 8}, {0, 8, 92}, {0, 8, 28}, {0, 9, 152}, {84, 7, 83}, {0, 8, 124}, {0, 8, 60}, {0, 9, 216},
	{82, 7, 23}, {0, 8, 108}, {0, 8, 44}, {0, 9, 184}, {0, 8, 12}, {0, 8, 140}, {0, 8, 76}, {0, 9, 248},
	{80, 7, 3}, {0, 8, 82}, {0, 8, 18}, {85, 8, 163}, {83, 7, 35}, {0, 8, 114}, {0, 8, 50}, {0, 9, 196},
	{81, 7, 11}, {0, 8, 98}, {0, 8, 34}, {0, 9, 164}, {0, 8, 2}, {0, 8, 130}, {0, 8, 66}, {0, 9, 228},
	{80, 7, 7}, {0, 8, 90}, {0, 8, 26}, {0, 9, 148}, {84, 7, 67}, {0, 8, 122}, {0, 8, 58}, {0, 9, 212},
	{82, 7, 19}, {0, 8, 106}, {0, 8, 42}, {0, 9, 180}, {0, 8, 10}, {0, 8, 138}, {0, 8, 74}, {0, 9, 244},
	{80, 7, 5}, {0, 8, 86}, {0, 8, 22}, {192, 8, 0}, {83, 7, 51}, {0, 8, 118}, {0, 8, 54}, {0, 9, 204},
	{81, 7, 15}, {0, 8, 102}, {0, 8, 38}, {0, 9, 172}, {0, 8, 6}, {0, 8, 134}, {0, 8, 70}, {0, 9, 236},
	{80, 7, 9}, {0, 8, 94}, {0, 8, 30}, {0, 9, 156}, {84, 7, 99}, {0, 8, 126}, {0, 8, 62}, {0, 9, 220},
	{82, 7, 27}, {0, 8, 110}, {0, 8, 46}, {0, 9, 188}, {0, 8, 14}, {0, 8, 142}, {0, 8, 78}, {0, 9, 252},
	{96, 7, 256}, {0, 8, 81}, {0, 8, 17}, {85, 8, 131}, {82, 7, 31}, {0, 8, 113}, {0, 8, 49}, {0, 9, 194},
	{80, 7, 10}, {0, 8, 97}, {0, 8, 33}, {0, 9, 162}, {0, 8, 1}, {0, 8, 129}, {0, 8, 65}, {0, 9, 226},
	{80, 7, 6}, {0, 8, 89}, {0, 8, 25}, {0, 9, 146}, {83, 7, 59}, {0, 8, 121}, {0, 8, 57}, {0, 9, 210},
	{81, 7, 17}, {0, 8, 105}, {0, 8, 41}, {0, 9, 178}, {0, 8, 9}, {0, 8, 137}, {0, 8, 73}, {0, 9, 242},
	{80, 7, 4}, {0, 8, 85}, {0, 8, 21}, {80, 8, 258}, {83, 7, 43}, {0, 8, 117}, {0, 8, 53}, {0, 9, 202},
	{81, 7, 13}, {0, 8, 101}, {0, 8, 37}, {0, 9, 170}, {0, 8, 5}, {0, 8, 133}, {0, 8, 69}, {0, 9, 234},
	{80, 7, 8}, {0, 8, 93}, {0, 8, 29}, {0, 9, 154}, {84, 7, 83}, {0, 8, 125}, {0, 8, 61}, {0, 9, 218},
	{82, 7, 23}, {0, 8, 109}, {0, 8, 45}, {0, 9, 186}, {0, 8, 13}, {0, 8, 141}, {0, 8, 77}, {0, 9, 250},
	{80, 7, 3}, {0, 8, 83}, {0, 8, 19}, {85, 8, 195}, {83, 7, 35}, {0, 8, 115}, {0, 8, 51}, {0, 9, 198},
	{81, 7, 11}, {0, 8, 99}, {0, 8, 35}, {0, 9, 166}, {0, 8, 3}, {0, 8, 131}, {0, 8, 67}, {0, 9, 230},
	{80, 7, 7}, {0, 8, 91}, {0, 8, 27}, {0, 9, 150}, {84, 7, 67}, {0, 8, 123}, {0, 8, 59}, {0, 9, 214},
	{82, 7, 19}, {0, 8, 107}, {0, 8, 43}, {0, 9, 182}, {0, 8, 11}, {0, 8, 139}, {0, 8, 75}, {0, 9, 246},
	{80, 7, 5}, {0, 8, 87}, {0, 8, 23}, {192, 8, 0}, {83, 7, 51}, {0, 8, 119}, {0, 8, 55}, {0, 9, 206},
	{81, 7, 15}, {0, 8, 103}, {0, 8, 39}, {0, 9, 174}, {0, 8, 7}, {0, 8, 135}, {0, 8, 71}, {0, 9, 238},
	{80, 7, 9}, {0, 8, 95}, {0, 8, 31}, {0, 9, 158}, {84, 7, 99}, {0, 8, 127}, {0, 8, 63}, {0, 9, 222},
	{82, 7, 27}, {0, 8, 111}, {0, 8, 47}, {0, 9, 190}, {0, 8, 15}, {0, 8, 143}, {0, 8, 79}, {0, 9, 254},
	{96, 7, 256}, {0, 8, 80}, {0, 8, 16}, {84, 8, 115}, {82, 7, 31}, {0, 8, 112}, {0, 8, 48}, {0, 9, 193},
	{80, 7, 10}, {0, 8, 96}, {0, 8, 32}, {0, 9, 161}, {0, 8, 0}, {0, 8, 128}, {0, 8, 64}, {0, 9, 225},
	{80, 7, 6}, {0, 8, 88}, {0, 8, 24}, {0, 9, 145}, {83, 7, 59}, {0, 8, 120}, {0, 8, 56}, {0, 9, 209},
	{81, 7, 17}, {0, 8, 104}, {0, 8, 40}, {0, 9, 177}, {0, 8, 8}, {0, 8, 136}, {0, 8, 72}, {0, 9, 241},
	{80, 7, 4}, {0, 8, 84}, {0, 8, 20}, {85, 8, 227}, {83, 7, 43}, {0, 8, 116}, {0, 8, 52}, {0, 9, 201},
	{81, 7, 13}, {0, 8, 100}, {0, 8, 36}, {0, 9, 169}, {0, 8, 4}, {0, 8, 132}, {0, 8, 68}, {0, 9, 233},
	{80, 7, 8}, {0, 8, 92}, {0, 8, 28}, {0, 9, 153}, {84, 7, 83}, {0, 8, 124}, {0, 8, 60}, {0, 9, 217},
	{82, 7, 23}, {0, 8, 108}, {0, 8, 44}, {0, 9, 185}, {0, 8, 12}, {0, 8, 140}, {0, 8, 76}, {0, 9, 249},
	{80, 7, 3}, {0, 8, 82}, {0, 8, 18}, {85, 8, 163}, {83, 7, 35}, {0, 8, 114}, {0, 8, 50}, {0, 9, 197},
	{81, 7, 11}, {0, 8, 98}, {0, 8, 34}, {0, 9, 165}, {0, 8, 2}, {0, 8, 130}, {0, 8, 66}, {0, 9, 229},
	{80, 7, 7}, {0, 8, 90}, {0, 8, 26}, {0, 9, 149}, {84, 7, 67}, {0, 8, 122}, {0, 8, 58}, {0, 9, 213},
	{82, 7, 19}, {0, 8, 106}, {0, 8, 42}, {0, 9, 181}, {0, 8, 10}, {0, 8, 138}, {0, 8, 74}, {0, 9, 245},
	{80, 7, 5}, {0, 8, 86}, {0, 8, 22}, {192, 8, 0}, {83, 7, 51}, {0, 8, 118}, {0, 8, 54}, {0, 9, 205},
	{81, 7, 15}, {0, 8, 102}, {0, 8, 38}, {0, 9, 173}, {0, 8, 6}, {0, 8, 134}, {0, 8, 70}, {0, 9, 237},
	{80, 7, 9}, {0, 8, 94}, {0, 8, 30}, {0, 9, 157}, {84, 7, 99}, {0, 8, 126}, {0, 8, 62}, {0, 9, 221},
	{82, 7, 27}, {0, 8, 110}, {0, 8, 46}, {0, 9, 189}, {0, 8, 14}, {0, 8, 142}, {0, 8, 78}, {0, 9, 253},
	{96, 7, 256}, {0, 8, 81}, {0, 8, 17}, {85, 8, 131}, {82, 7, 31}, {0, 8, 113}, {0, 8, 49}, {0, 9, 195},
	{80, 7, 10}, {0, 8, 97}, {0, 8, 33}, {0, 9, 163}, {0, 8, 1}, {0, 8, 129}, {0, 8, 65}, {0, 9, 227},
	{80, 7, 6}, {0, 8, 89}, {0, 8, 25}, {0, 9, 147}, {83, 7, 59}, {0, 8, 121}, {0, 8, 57}, {0, 9, 211},
	{81, 7, 17}, {0, 8, 105}, {0, 8, 41}, {0, 9, 179}, {0, 8, 9}, {0, 8, 137}, {0, 8, 73}, {0, 9, 243},
	{80, 7, 4}, {0, 8, 85}, {0, 8, 21}, {80, 8, 258}, {83, 7, 43}, {0, 8, 117}, {0, 8, 53}, {0, 9, 203},
	{81, 7, 13}, {0, 8, 101}, {0, 8, 37}, {0, 9, 171}, {0, 8, 5}, {0, 8, 133}, {0, 8, 69}, {0, 9, 235},
	{80, 7, 8}, {0, 8, 93}, {0, 8, 29}, {0, 9, 155}, {84, 7, 83}, {0, 8, 125}, {0, 8, 61}, {0, 9, 219},
	{82, 7, 23}, {0, 8, 109}, {0, 8, 45}, {0, 9, 187}, {0, 8, 13}, {0, 8, 141}, {0, 8, 77}, {0, 9, 251},
	{80, 7, 3}, {0, 8, 83}, {0, 8, 19}, {85, 8, 195}, {83, 7, 35}, {0, 8, 115}, {0, 8, 51}, {0, 9, 199},
	{81, 7, 11}, {0, 8, 99}, {0, 8, 35}, {0, 9, 167}, {0, 8, 3}, {0, 8, 131}, {0, 8, 67}, {0, 9, 231},
	{80, 7, 7}, {0, 8, 91}, {0, 8, 27}, {0, 9, 151}, {84, 7, 67}, {0, 8, 123}, {0, 8, 59}, {0, 9, 215},
	{82, 7, 19}, {0, 8, 107}, {0, 8, 43}, {0, 9, 183}, {0, 8, 11}, {0, 8, 139}, {0, 8, 75}, {0, 9, 247},
	{80, 7, 5}, {0, 8, 87}, {0, 8, 23}, {192, 8, 0}, {83, 7, 51}, {0, 8, 119}, {0, 8, 55}, {0, 9, 207},
	{81, 7, 15}, {0, 8, 103}, {0, 8, 39}, {0, 9, 175}, {0, 8, 7}, {0, 8, 135}, {0, 8, 71}, {0, 9, 239},
	{80, 7, 9}, {0, 8, 95}, {0, 8, 31}, {0, 9, 159}, {84, 7, 99}, {0, 8, 127}, {0, 8, 63}, {0, 9, 223},
	{82, 7, 27}, {0, 8, 111}, {0, 8, 47}, {0, 9, 191}, {0, 8, 15}, {0, 8, 143}, {0, 8, 79}, {0, 9, 255}
};

static s_inflate_huft fixed_td[32] =
{
	{80, 5, 1}, {87, 5, 257}, {83, 5, 17}, {91, 5, 4097}, {81, 5, 5}, {89, 5, 1025}, {85, 5, 65}, {93, 5, 16385},
	{80, 5, 3}, {88, 5, 513}, {84, 5, 33}, {92, 5, 8193}, {82, 5, 9}, {90, 5, 2049}, {86, 5, 129}, {192, 5, 24577},
	{80, 5, 2}, {87, 5, 385}, {83, 5, 25}, {91, 5, 6145}, {81, 5, 7}, {89, 5, 1537}, {85, 5, 97}, {93, 5, 24577},
	{80, 5, 4}, {88, 5, 769}, {84, 5, 49}, {92, 5, 12289}, {82, 5, 13}, {90, 5, 3073}, {86, 5, 193}, {192, 5, 24577}
};

/* copies as much as possible from the sliding window to the output buffer */
// @retail 0x2cfbf0
long function_2cfbf0(s_block_state *blocks, s_inflate_stream *stream, long result)
{
	dword n;
	byte *p;
	byte *q;

	p = stream->output;
	q = blocks->read;
	n = (dword)((q <= blocks->write ? blocks->write : blocks->window_end) - q);
	if (n > stream->output_size)
		n = stream->output_size;
	if (n && result == -5)
		result = 0;

	stream->output_size -= n;
	stream->total_output += n;

	if (blocks->checksum_function != NULL)
		stream->checksum = blocks->checksum = blocks->checksum_function(blocks->checksum, q, n);

	memcpy(p, q, n);
	p += n;
	q += n;

	if (q == blocks->window_end)
	{
		q = blocks->window;
		if (blocks->write == blocks->window_end)
			blocks->write = blocks->window;

		n = (dword)(blocks->write - q);
		if (n > stream->output_size)
			n = stream->output_size;
		if (n && result == -5)
			result = 0;

		stream->output_size -= n;
		stream->total_output += n;

		if (blocks->checksum_function != NULL)
			stream->checksum = blocks->checksum = blocks->checksum_function(blocks->checksum, q, n);

		memcpy(p, q, n);
		p += n;
		q += n;
	}

	stream->output = p;
	blocks->read = q;
	return result;
}

/* builds Huffman decoding tables from bit lengths */
// @retail 0x2cf4f0
long function_2cf4f0(dword *b, dword n, dword s, dword const *d, dword const *e, s_inflate_huft **t, dword *m,
	s_inflate_huft *hp, dword *hn, dword *v)
{
	dword a;
	dword c[BMAX + 1];
	dword f;
	long g;
	long h;
	dword i;
	dword j;
	long k;
	long l;
	dword left;
	dword *p;
	s_inflate_huft *q;
	s_inflate_huft r;
	s_inflate_huft *u[BMAX];
	long w;
	dword x[BMAX + 1];
	dword *xp;
	long y;
	dword z;

	p = c;
#define C0 *p++ = 0;
#define C2 C0 C0 C0 C0
#define C4 C2 C2 C2 C2
	C4
#undef C4
#undef C2
#undef C0
	p = b;
	i = n;
	do
	{
		c[*p++]++;
	} while (--i);
	if (c[0] == n)
	{
		*t = NULL;
		*m = 0;
		return 0;
	}

	l = *m;
	for (j = 1; j <= BMAX; j++)
		if (c[j])
			break;
	k = j;
	if ((dword)l < j)
		l = j;
	for (i = BMAX; i; i--)
		if (c[i])
			break;
	g = i;
	if ((dword)l > i)
		l = i;
	*m = l;

	for (y = 1 << j; j < i; j++, y <<= 1)
		if ((y -= c[j]) < 0)
			return -3;
	if ((y -= c[i]) < 0)
		return -3;
	c[i] += y;

	x[1] = j = 0;
	p = c + 1;
	xp = x + 2;
	while (--i)
		*xp++ = (j += *p++);

	p = b;
	i = 0;
	do
	{
		if ((j = *p++) != 0)
			v[x[j]++] = i;
	} while (++i < n);
	n = x[g];

	x[0] = i = 0;
	p = v;
	h = -1;
	w = -l;
	u[0] = NULL;
	q = NULL;
	z = 0;

	for (; k <= g; k++)
	{
		a = c[k];
		while (a--)
		{
			while (k > w + l)
			{
				h++;
				w += l;

				z = g - w;
				z = z > (dword)l ? l : z;
				if ((f = 1 << (j = k - w)) > a + 1)
				{
					f -= a + 1;
					xp = c + k;
					if (j < z)
						while (++j < z)
						{
							if ((f <<= 1) <= *++xp)
								break;
							f -= *xp;
						}
				}
				z = 1 << j;

				if (*hn + z > MANY)
					return -3;
				u[h] = q = hp + *hn;
				*hn += z;

				if (h)
				{
					x[h] = i;
					r.bits = (byte)l;
					r.exop = (byte)j;
					j = i >> (w - l);
					r.base = (dword)(q - u[h - 1] - j);
					u[h - 1][j] = r;
				}
				else
				{
					*t = q;
				}
			}

			r.bits = (byte)(k - w);
			if (p >= v + n)
				r.exop = 128 + 64;
			else if (*p < s)
			{
				r.exop = (byte)(*p < 256 ? 0 : 32 + 64);
				r.base = *p++;
			}
			else
			{
				r.exop = (byte)(e[*p - s] + 16 + 64);
				r.base = d[*p++ - s];
			}

			f = 1 << (k - w);
			for (j = i >> w; j < z; j += f)
				q[j] = r;

			for (j = 1 << (k - 1); i & j; j >>= 1)
				i ^= j;
			i ^= j;

			left = (1 << w) - 1;
			while ((i & left) != x[h])
			{
				h--;
				w -= l;
				left = (1 << w) - 1;
			}
		}
	}

	return y != 0 && g != 1 ? -5 : 0;
}

/* builds the dynamic Huffman tree for bit lengths */
// @retail 0x2cf9e0
long function_2cf9e0(dword *c, dword *bb, s_inflate_huft **tb, s_inflate_huft *hp, s_inflate_stream *z)
{
	long r;
	dword hn = 0;
	dword *v;

	if ((v = (dword *)z->allocate(z->opaque, 19, sizeof(dword))) == NULL)
		return -4;
	r = function_2cf4f0(c, 19, 19, NULL, NULL, tb, bb, hp, &hn, v);
	if (r == -3)
		z->message = "oversubscribed dynamic bit lengths tree";
	else if (r == -5 || *bb == 0)
	{
		z->message = "incomplete dynamic bit lengths tree";
		r = -3;
	}
	z->release(z->opaque, v);
	return r;
}

/* builds the dynamic Huffman trees for literal/length and distance codes */
// @retail 0x2cfa80
long function_2cfa80(dword nl, dword nd, dword *c, dword *bl, dword *bd, s_inflate_huft **tl, s_inflate_huft **td,
	s_inflate_huft *hp, s_inflate_stream *z)
{
	long r;
	dword hn = 0;
	dword *v;

	if ((v = (dword *)z->allocate(z->opaque, 288, sizeof(dword))) == NULL)
		return -4;

	r = function_2cf4f0(c, nl, 257, cplens, cplext, tl, bl, hp, &hn, v);
	if (r != 0 || *bl == 0)
	{
		if (r == -3)
			z->message = "oversubscribed literal/length tree";
		else if (r != -4)
		{
			z->message = "incomplete literal/length tree";
			r = -3;
		}
		z->release(z->opaque, v);
		return r;
	}

	r = function_2cf4f0(c + nl, nd, 0, cpdist, cpdext, td, bd, hp, &hn, v);
	if (r != 0 || (*bd == 0 && nl > 257))
	{
		if (r == -3)
			z->message = "oversubscribed distance tree";
		else if (r == -5)
		{
			z->message = "incomplete distance tree";
			r = -3;
		}
		else if (r != -4)
		{
			z->message = "empty distance tree with lengths";
			r = -3;
		}
		z->release(z->opaque, v);
		return r;
	}

	z->release(z->opaque, v);
	return 0;
}

#define UPDBITS {s->bit_buffer = b; s->bit_count = k;}
#define UPDIN {z->input_left = n; z->total_input += p - z->input; z->input = p;}
#define UPDOUT {s->write = q;}
#define UPDATE {UPDBITS UPDIN UPDOUT}
#define LEAVE {UPDATE return function_2cfbf0(s, z, r);}
#define LOADIN {p = z->input; n = z->input_left; b = s->bit_buffer; k = s->bit_count;}
#define NEEDBYTE {if (n) r = 0; else LEAVE}
#define NEXTBYTE (n--, *p++)
#define NEEDBITS(j) {while (k < (j)) {NEEDBYTE; b |= ((dword)NEXTBYTE) << k; k += 8;}}
#define DUMPBITS(j) {b >>= (j); k -= (j);}
#define WAVAIL (dword)(q < s->read ? s->read - q - 1 : s->window_end - q)
#define LOADOUT {q = s->write; m = WAVAIL;}
#define WRAP {if (q == s->window_end && s->read != s->window) {q = s->window; m = WAVAIL;}}
#define FLUSH {UPDOUT r = function_2cfbf0(s, z, r); LOADOUT}
#define NEEDOUT {if (m == 0) {WRAP if (m == 0) {FLUSH WRAP if (m == 0) LEAVE}} r = 0;}
#define OUTBYTE(a) {*q++ = (byte)(a); m--;}
#define LOAD {LOADIN LOADOUT}

#define GRAB(j) {while (k < (j)) {b |= ((dword)NEXTBYTE) << k; k += 8;}}
#define UNGRAB {c = z->input_left - n; c = (k >> 3) < c ? k >> 3 : c; n += c; p -= c; k -= c << 3;}

/* decodes literal/length and distance codes on the fast path */
// @retail 0x2d0460
long function_2d0460(dword bl, dword bd, s_inflate_huft const *tl, s_inflate_huft const *td, s_block_state *s, s_inflate_stream *z)
{
	s_inflate_huft const *t;
	dword e;
	dword b;
	dword k;
	byte const *p;
	dword n;
	byte *q;
	dword m;
	dword ml;
	dword md;
	dword c;
	dword d;
	byte *r;

	LOAD
	ml = inflate_mask[bl];
	md = inflate_mask[bd];

	do
	{
		GRAB(20)
		if ((e = (t = tl + (b & ml))->exop) == 0)
		{
			DUMPBITS(t->bits)
			*q++ = (byte)t->base;
			m--;
			continue;
		}
		for (;;)
		{
			DUMPBITS(t->bits)
			if (e & 16)
			{
				e &= 15;
				c = t->base + (b & inflate_mask[e]);
				DUMPBITS(e)

				GRAB(15)
				e = (t = td + (b & md))->exop;
				for (;;)
				{
					DUMPBITS(t->bits)
					if (e & 16)
					{
						e &= 15;
						GRAB(e)
						d = t->base + (b & inflate_mask[e]);
						DUMPBITS(e)

						m -= c;
						r = q - d;
						if (r < s->window)
						{
							do
							{
								r += s->window_end - s->window;
							} while (r < s->window);
							e = (dword)(s->window_end - r);
							if (c > e)
							{
								c -= e;
								do
								{
									*q++ = *r++;
								} while (--e);
								r = s->window;
								do
								{
									*q++ = *r++;
								} while (--c);
							}
							else
							{
								*q++ = *r++; c--;
								*q++ = *r++; c--;
								do
								{
									*q++ = *r++;
								} while (--c);
							}
						}
						else
						{
							*q++ = *r++; c--;
							*q++ = *r++; c--;
							do
							{
								*q++ = *r++;
							} while (--c);
						}
						break;
					}
					else if ((e & 64) == 0)
					{
						t += t->base;
						t += (b & inflate_mask[e]);
						e = t->exop;
					}
					else
					{
						z->message = "invalid distance code";
						UNGRAB
						UPDATE
						return -3;
					}
				}
				break;
			}
			if ((e & 64) == 0)
			{
				t += t->base;
				t += (b & inflate_mask[e]);
				if ((e = t->exop) == 0)
				{
					DUMPBITS(t->bits)
					*q++ = (byte)t->base;
					m--;
					break;
				}
			}
			else if (e & 32)
			{
				UNGRAB
				UPDATE
				return 1;
			}
			else
			{
				z->message = "invalid literal/length code";
				UNGRAB
				UPDATE
				return -3;
			}
		}
	} while (m >= 258 && n >= 10);

	UNGRAB
	UPDATE
	return 0;
}

/* decodes Huffman-coded data into the block decoder's window */
// @retail 0x2cfd70
long function_2cfd70(s_block_state *s, s_inflate_stream *z, long r)
{
	dword j;
	s_inflate_huft *t;
	dword e;
	dword b;
	dword k;
	byte *q;
	dword m;
	byte const *p;
	dword n;
	byte *f;
	s_inflate_codes_state *c = (s_inflate_codes_state *)s->sub.decode.codes;

	LOAD

	for (;;) switch (c->mode)
	{
	case _codes_start:
		if (m >= 258 && n >= 10)
		{
			UPDATE
			r = function_2d0460(c->lbits, c->dbits, (s_inflate_huft const *)c->ltree, (s_inflate_huft const *)c->dtree, s, z);
			LOAD
			if (r != 0)
			{
				c->mode = r == 1 ? _codes_wash : _codes_bad_code;
				break;
			}
		}
		c->sub.code.need = c->lbits;
		c->sub.code.tree = (void *)c->ltree;
		c->mode = _codes_len;
	case _codes_len:
		j = c->sub.code.need;
		NEEDBITS(j)
		t = (s_inflate_huft *)c->sub.code.tree + (b & inflate_mask[j]);
		DUMPBITS(t->bits)
		e = t->exop;
		if (e == 0)
		{
			c->sub.lit = t->base;
			c->mode = _codes_lit;
			break;
		}
		if (e & 16)
		{
			c->sub.copy.get = e & 15;
			c->len = t->base;
			c->mode = _codes_len_ext;
			break;
		}
		if ((e & 64) == 0)
		{
			c->sub.code.need = e;
			c->sub.code.tree = t + t->base;
			break;
		}
		if (e & 32)
		{
			c->mode = _codes_wash;
			break;
		}
		c->mode = _codes_bad_code;
		z->message = "invalid literal/length code";
		r = -3;
		LEAVE
	case _codes_len_ext:
		j = c->sub.copy.get;
		NEEDBITS(j)
		c->len += b & inflate_mask[j];
		DUMPBITS(j)
		c->sub.code.need = c->dbits;
		c->sub.code.tree = (void *)c->dtree;
		c->mode = _codes_dist;
	case _codes_dist:
		j = c->sub.code.need;
		NEEDBITS(j)
		t = (s_inflate_huft *)c->sub.code.tree + (b & inflate_mask[j]);
		DUMPBITS(t->bits)
		e = t->exop;
		if (e & 16)
		{
			c->sub.copy.get = e & 15;
			c->sub.copy.dist = t->base;
			c->mode = _codes_dist_ext;
			break;
		}
		if ((e & 64) == 0)
		{
			c->sub.code.need = e;
			c->sub.code.tree = t + t->base;
			break;
		}
		c->mode = _codes_bad_code;
		z->message = "invalid distance code";
		r = -3;
		LEAVE
	case _codes_dist_ext:
		j = c->sub.copy.get;
		NEEDBITS(j)
		c->sub.copy.dist += b & inflate_mask[j];
		DUMPBITS(j)
		c->mode = _codes_copy;
	case _codes_copy:
		f = q - c->sub.copy.dist;
		while (f < s->window)
			f += s->window_end - s->window;
		while (c->len)
		{
			NEEDOUT
			OUTBYTE(*f++)
			if (f == s->window_end)
				f = s->window;
			c->len--;
		}
		c->mode = _codes_start;
		break;
	case _codes_lit:
		NEEDOUT
		OUTBYTE(c->sub.lit)
		c->mode = _codes_start;
		break;
	case _codes_wash:
		if (k > 7)
		{
			k -= 8;
			n++;
			p--;
		}
		FLUSH
		if (s->read != s->write)
			LEAVE
		c->mode = _codes_end;
	case _codes_end:
		r = 1;
		LEAVE
	case _codes_bad_code:
		r = -3;
		LEAVE
	default:
		r = -2;
		LEAVE
	}
}

/* decodes deflate blocks from the stream into the window */
// @retail 0x2ce9e0
long __stdcall function_2ce9e0(s_block_state *s, s_inflate_stream *z, long r)
{
	dword t;
	dword b;
	dword k;
	byte const *p;
	dword n;
	byte *q;
	dword m;

	LOAD

	for (;;) switch (s->mode)
	{
	case _block_type:
		NEEDBITS(3)
		t = b & 7;
		s->last = t & 1;
		switch (t >> 1)
		{
		case 0:
			DUMPBITS(3)
			t = k & 7;
			DUMPBITS(t)
			s->mode = _block_lens;
			break;
		case 1:
			{
				dword bl = fixed_bl;
				dword bd = fixed_bd;
				s_inflate_huft const *tl = fixed_tl;
				s_inflate_huft const *td = fixed_td;

				if ((s->sub.decode.codes = function_2cfd30(bl, bd, tl, td, z)) == NULL)
				{
					r = -4;
					LEAVE
				}
			}
			DUMPBITS(3)
			s->mode = _block_codes;
			break;
		case 2:
			DUMPBITS(3)
			s->mode = _block_table;
			break;
		case 3:
			DUMPBITS(3)
			s->mode = _block_bad;
			z->message = "invalid block type";
			r = -3;
			LEAVE
		}
		break;
	case _block_lens:
		NEEDBITS(32)
		if ((((~b) >> 16) & 0xffff) != (b & 0xffff))
		{
			s->mode = _block_bad;
			z->message = "invalid stored block lengths";
			r = -3;
			LEAVE
		}
		s->sub.stored_left = b & 0xffff;
		b = k = 0;
		s->mode = s->sub.stored_left ? _block_stored : (s->last ? _block_dry : _block_type);
		break;
	case _block_stored:
		if (n == 0)
			LEAVE
		NEEDOUT
		t = s->sub.stored_left;
		if (t > n)
			t = n;
		if (t > m)
			t = m;
		memcpy(q, p, t);
		p += t; n -= t;
		q += t; m -= t;
		if ((s->sub.stored_left -= t) != 0)
			break;
		s->mode = s->last ? _block_dry : _block_type;
		break;
	case _block_table:
		NEEDBITS(14)
		s->sub.trees.table = t = b & 0x3fff;
		if ((t & 0x1f) > 29 || ((t >> 5) & 0x1f) > 29)
		{
			s->mode = _block_bad;
			z->message = "too many length or distance symbols";
			r = -3;
			LEAVE
		}
		t = 258 + (t & 0x1f) + ((t >> 5) & 0x1f);
		if ((s->sub.trees.lengths = (dword *)z->allocate(z->opaque, t, sizeof(dword))) == NULL)
		{
			r = -4;
			LEAVE
		}
		DUMPBITS(14)
		s->sub.trees.index = 0;
		s->mode = _block_bit_tree;
	case _block_bit_tree:
		while (s->sub.trees.index < 4 + (s->sub.trees.table >> 10))
		{
			NEEDBITS(3)
			s->sub.trees.lengths[border[s->sub.trees.index++]] = b & 7;
			DUMPBITS(3)
		}
		while (s->sub.trees.index < 19)
			s->sub.trees.lengths[border[s->sub.trees.index++]] = 0;
		s->sub.trees.depth = 7;
		t = function_2cf9e0(s->sub.trees.lengths, &s->sub.trees.depth, (s_inflate_huft **)&s->sub.trees.tree,
			(s_inflate_huft *)s->tables, z);
		if (t != 0)
		{
			r = t;
			if (r == -3)
			{
				z->release(z->opaque, s->sub.trees.lengths);
				s->mode = _block_bad;
			}
			LEAVE
		}
		s->sub.trees.index = 0;
		s->mode = _block_distance_tree;
	case _block_distance_tree:
		while (t = s->sub.trees.table,
			s->sub.trees.index < 258 + (t & 0x1f) + ((t >> 5) & 0x1f))
		{
			s_inflate_huft *h;
			dword i, j, c;

			t = s->sub.trees.depth;
			NEEDBITS(t)
			h = (s_inflate_huft *)s->sub.trees.tree + (b & inflate_mask[t]);
			t = h->bits;
			c = h->base;
			if (c < 16)
			{
				DUMPBITS(t)
				s->sub.trees.lengths[s->sub.trees.index++] = c;
			}
			else
			{
				i = c == 18 ? 7 : c - 14;
				j = c == 18 ? 11 : 3;
				NEEDBITS(t + i)
				DUMPBITS(t)
				j += b & inflate_mask[i];
				DUMPBITS(i)
				i = s->sub.trees.index;
				t = s->sub.trees.table;
				if (i + j > 258 + (t & 0x1f) + ((t >> 5) & 0x1f) ||
					(c == 16 && i < 1))
				{
					z->release(z->opaque, s->sub.trees.lengths);
					s->mode = _block_bad;
					z->message = "invalid bit length repeat";
					r = -3;
					LEAVE
				}
				c = c == 16 ? s->sub.trees.lengths[i - 1] : 0;
				do
				{
					s->sub.trees.lengths[i++] = c;
				} while (--j);
				s->sub.trees.index = i;
			}
		}
		s->sub.trees.tree = NULL;
		{
			dword bl, bd;
			s_inflate_huft *tl, *td;
			s_inflate_codes_state *c;

			bl = 9;
			bd = 6;
			t = s->sub.trees.table;
			t = function_2cfa80(257 + (t & 0x1f), 1 + ((t >> 5) & 0x1f), s->sub.trees.lengths,
				&bl, &bd, &tl, &td, (s_inflate_huft *)s->tables, z);
			if (t != 0)
			{
				if (t == -3)
				{
					z->release(z->opaque, s->sub.trees.lengths);
					s->mode = _block_bad;
				}
				r = t;
				LEAVE
			}
			if ((c = function_2cfd30(bl, bd, tl, td, z)) == NULL)
			{
				r = -4;
				LEAVE
			}
			s->sub.decode.codes = c;
		}
		z->release(z->opaque, s->sub.trees.lengths);
		s->mode = _block_codes;
	case _block_codes:
		UPDATE
		if ((r = function_2cfd70(s, z, r)) != 1)
			return function_2cfbf0(s, z, r);
		r = 0;
		z->release(z->opaque, s->sub.decode.codes);
		LOAD
		if (!s->last)
		{
			s->mode = _block_type;
			break;
		}
		s->mode = _block_dry;
	case _block_dry:
		FLUSH
		if (s->read != s->write)
			LEAVE
		s->mode = _block_done;
	case _block_done:
		r = 1;
		LEAVE
	case _block_bad:
		r = -3;
		LEAVE
	default:
		r = -2;
		LEAVE
	}
}
