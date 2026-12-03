// @flags /O2 /Ob1 /Gr /arch:SSE
/* ZLIB_DEFLATE.CPP: the deflate side of the zlib 1.1.4 copy the game links
   (deflate.c, trees.c and compress.c, built with link-time code generation).
   zlib is (C) 1995-2002 Jean-loup Gailly and Mark Adler, under the zlib
   license; these bodies are rebuilt from the game's binary */

#include "unknown_2cb5b0.h"
#include <string.h>

void *__stdcall function_2ce780(void *opaque, long count, long size);
void __stdcall function_2ce7a0(void *opaque, void *address);
dword __stdcall function_2ce7b0(dword checksum, byte const *buffer, dword size);

#define Z_NO_FLUSH      0
#define Z_PARTIAL_FLUSH 1
#define Z_SYNC_FLUSH    2
#define Z_FULL_FLUSH    3
#define Z_FINISH        4

#define Z_OK            0
#define Z_STREAM_END    1
#define Z_NEED_DICT     2
#define Z_ERRNO        (-1)
#define Z_STREAM_ERROR (-2)
#define Z_DATA_ERROR   (-3)
#define Z_MEM_ERROR    (-4)
#define Z_BUF_ERROR    (-5)
#define Z_VERSION_ERROR (-6)

#define Z_FILTERED            1
#define Z_HUFFMAN_ONLY        2
#define Z_DEFAULT_STRATEGY    0

#define Z_BINARY   0
#define Z_ASCII    1
#define Z_UNKNOWN  2

#define Z_DEFLATED 8

#define MAX_BITS 15
#define BL_CODES 19
#define D_CODES 30
#define LITERALS 256
#define LENGTH_CODES 29
#define L_CODES (LITERALS + 1 + LENGTH_CODES)
#define HEAP_SIZE (2 * L_CODES + 1)

#define STORED_BLOCK 0
#define STATIC_TREES 1
#define DYN_TREES    2

#define MIN_MATCH 3
#define MAX_MATCH 258
#define MIN_LOOKAHEAD (MAX_MATCH + MIN_MATCH + 1)
#define TOO_FAR 4096

#define INIT_STATE   42
#define BUSY_STATE   113
#define FINISH_STATE 666

#define REP_3_6      16
#define REPZ_3_10    17
#define REPZ_11_138  18
#define END_BLOCK    256
#define MAX_BL_BITS  7

#define Buf_size 16
#define DIST_CODE_LEN 512

struct s_ct_data
{
	union
	{
		word freq;
		word code;
	} fc;
	union
	{
		word dad;
		word len;
	} dl;
};
typedef char assert_ct_data_size[(sizeof(s_ct_data) == 4) ? 1 : -1];

struct s_static_tree_desc
{
	s_ct_data const *static_tree;
	long const *extra_bits;
	long extra_base;
	long elems;
	long max_length;
};
typedef char assert_static_tree_desc_size[(sizeof(s_static_tree_desc) == 20) ? 1 : -1];

struct s_tree_desc
{
	s_ct_data *dyn_tree;
	long max_code;
	s_static_tree_desc *stat_desc;
};
typedef char assert_tree_desc_size[(sizeof(s_tree_desc) == 12) ? 1 : -1];

enum e_block_state
{
	_need_more = 0,
	_block_done_state,
	_finish_started,
	_finish_done
};

struct s_deflate_state;
typedef e_block_state (__stdcall *compress_func)(s_deflate_state *s, long flush);

struct s_config
{
	word good_length;
	word max_lazy;
	word nice_length;
	word max_chain;
	compress_func func;
};
typedef char assert_config_size[(sizeof(s_config) == 12) ? 1 : -1];

struct s_deflate_state
{
	s_inflate_stream *strm;
	long status;
	byte *pending_buf;
	dword pending_buf_size;
	byte *pending_out;
	long pending;
	long noheader;
	byte data_type;
	byte method;
	long last_flush;
	dword w_size;
	dword w_bits;
	dword w_mask;
	byte *window;
	dword window_size;
	word *prev;
	word *head;
	dword ins_h;
	dword hash_size;
	dword hash_bits;
	dword hash_mask;
	dword hash_shift;
	long block_start;
	dword match_length;
	dword prev_match;
	long match_available;
	dword strstart;
	dword match_start;
	dword lookahead;
	dword prev_length;
	dword max_chain_length;
	dword max_lazy_match;
	long level;
	long strategy;
	dword good_match;
	long nice_match;
	s_ct_data dyn_ltree[HEAP_SIZE];
	s_ct_data dyn_dtree[2 * D_CODES + 1];
	s_ct_data bl_tree[2 * BL_CODES + 1];
	s_tree_desc l_desc;
	s_tree_desc d_desc;
	s_tree_desc bl_desc;
	word bl_count[MAX_BITS + 1];
	long heap[2 * L_CODES + 1];
	long heap_len;
	long heap_max;
	byte depth[2 * L_CODES + 1];
	byte *l_buf;
	dword lit_bufsize;
	dword last_lit;
	word *d_buf;
	dword opt_len;
	dword static_len;
	dword matches;
	long last_eob_len;
	word bi_buf;
	long bi_valid;
};
typedef char assert_deflate_state_size[(sizeof(s_deflate_state) == 0x16b8) ? 1 : -1];

static char const *my_version = "1.1.4";

static char const *z_errmsg[10] =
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

static long const extra_lbits[LENGTH_CODES] =
{
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};

static long const extra_dbits[D_CODES] =
{
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
	7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static long const extra_blbits[BL_CODES] =
{
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 7
};

static byte const bl_order[BL_CODES] =
{
	16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static s_ct_data const static_ltree[L_CODES + 2] =
{
	{12, 8}, {140, 8}, {76, 8}, {204, 8}, {44, 8}, {172, 8}, {108, 8}, {236, 8},
	{28, 8}, {156, 8}, {92, 8}, {220, 8}, {60, 8}, {188, 8}, {124, 8}, {252, 8},
	{2, 8}, {130, 8}, {66, 8}, {194, 8}, {34, 8}, {162, 8}, {98, 8}, {226, 8},
	{18, 8}, {146, 8}, {82, 8}, {210, 8}, {50, 8}, {178, 8}, {114, 8}, {242, 8},
	{10, 8}, {138, 8}, {74, 8}, {202, 8}, {42, 8}, {170, 8}, {106, 8}, {234, 8},
	{26, 8}, {154, 8}, {90, 8}, {218, 8}, {58, 8}, {186, 8}, {122, 8}, {250, 8},
	{6, 8}, {134, 8}, {70, 8}, {198, 8}, {38, 8}, {166, 8}, {102, 8}, {230, 8},
	{22, 8}, {150, 8}, {86, 8}, {214, 8}, {54, 8}, {182, 8}, {118, 8}, {246, 8},
	{14, 8}, {142, 8}, {78, 8}, {206, 8}, {46, 8}, {174, 8}, {110, 8}, {238, 8},
	{30, 8}, {158, 8}, {94, 8}, {222, 8}, {62, 8}, {190, 8}, {126, 8}, {254, 8},
	{1, 8}, {129, 8}, {65, 8}, {193, 8}, {33, 8}, {161, 8}, {97, 8}, {225, 8},
	{17, 8}, {145, 8}, {81, 8}, {209, 8}, {49, 8}, {177, 8}, {113, 8}, {241, 8},
	{9, 8}, {137, 8}, {73, 8}, {201, 8}, {41, 8}, {169, 8}, {105, 8}, {233, 8},
	{25, 8}, {153, 8}, {89, 8}, {217, 8}, {57, 8}, {185, 8}, {121, 8}, {249, 8},
	{5, 8}, {133, 8}, {69, 8}, {197, 8}, {37, 8}, {165, 8}, {101, 8}, {229, 8},
	{21, 8}, {149, 8}, {85, 8}, {213, 8}, {53, 8}, {181, 8}, {117, 8}, {245, 8},
	{13, 8}, {141, 8}, {77, 8}, {205, 8}, {45, 8}, {173, 8}, {109, 8}, {237, 8},
	{29, 8}, {157, 8}, {93, 8}, {221, 8}, {61, 8}, {189, 8}, {125, 8}, {253, 8},
	{19, 9}, {275, 9}, {147, 9}, {403, 9}, {83, 9}, {339, 9}, {211, 9}, {467, 9},
	{51, 9}, {307, 9}, {179, 9}, {435, 9}, {115, 9}, {371, 9}, {243, 9}, {499, 9},
	{11, 9}, {267, 9}, {139, 9}, {395, 9}, {75, 9}, {331, 9}, {203, 9}, {459, 9},
	{43, 9}, {299, 9}, {171, 9}, {427, 9}, {107, 9}, {363, 9}, {235, 9}, {491, 9},
	{27, 9}, {283, 9}, {155, 9}, {411, 9}, {91, 9}, {347, 9}, {219, 9}, {475, 9},
	{59, 9}, {315, 9}, {187, 9}, {443, 9}, {123, 9}, {379, 9}, {251, 9}, {507, 9},
	{7, 9}, {263, 9}, {135, 9}, {391, 9}, {71, 9}, {327, 9}, {199, 9}, {455, 9},
	{39, 9}, {295, 9}, {167, 9}, {423, 9}, {103, 9}, {359, 9}, {231, 9}, {487, 9},
	{23, 9}, {279, 9}, {151, 9}, {407, 9}, {87, 9}, {343, 9}, {215, 9}, {471, 9},
	{55, 9}, {311, 9}, {183, 9}, {439, 9}, {119, 9}, {375, 9}, {247, 9}, {503, 9},
	{15, 9}, {271, 9}, {143, 9}, {399, 9}, {79, 9}, {335, 9}, {207, 9}, {463, 9},
	{47, 9}, {303, 9}, {175, 9}, {431, 9}, {111, 9}, {367, 9}, {239, 9}, {495, 9},
	{31, 9}, {287, 9}, {159, 9}, {415, 9}, {95, 9}, {351, 9}, {223, 9}, {479, 9},
	{63, 9}, {319, 9}, {191, 9}, {447, 9}, {127, 9}, {383, 9}, {255, 9}, {511, 9},
	{0, 7}, {64, 7}, {32, 7}, {96, 7}, {16, 7}, {80, 7}, {48, 7}, {112, 7},
	{8, 7}, {72, 7}, {40, 7}, {104, 7}, {24, 7}, {88, 7}, {56, 7}, {120, 7},
	{4, 7}, {68, 7}, {36, 7}, {100, 7}, {20, 7}, {84, 7}, {52, 7}, {116, 7},
	{3, 8}, {131, 8}, {67, 8}, {195, 8}, {35, 8}, {163, 8}, {99, 8}, {227, 8}
};

static s_ct_data const static_dtree[D_CODES] =
{
	{0, 5}, {16, 5}, {8, 5}, {24, 5}, {4, 5}, {20, 5}, {12, 5}, {28, 5},
	{2, 5}, {18, 5}, {10, 5}, {26, 5}, {6, 5}, {22, 5}, {14, 5}, {30, 5},
	{1, 5}, {17, 5}, {9, 5}, {25, 5}, {5, 5}, {21, 5}, {13, 5}, {29, 5},
	{3, 5}, {19, 5}, {11, 5}, {27, 5}, {7, 5}, {23, 5}
};

static byte const _dist_code[DIST_CODE_LEN] =
{
	0, 1, 2, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7,
	8, 8, 8, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9,
	10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10,
	11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11,
	12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
	12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
	13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
	13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	0, 0, 16, 17, 18, 18, 19, 19, 20, 20, 20, 20, 21, 21, 21, 21,
	22, 22, 22, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 23, 23, 23,
	24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29
};

static byte const _length_code[MAX_MATCH - MIN_MATCH + 1] =
{
	0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 9, 9, 10, 10, 11, 11,
	12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 15,
	16, 16, 16, 16, 16, 16, 16, 16, 17, 17, 17, 17, 17, 17, 17, 17,
	18, 18, 18, 18, 18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19, 19,
	20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
	21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21,
	22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22,
	23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23, 23,
	24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25,
	25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 28
};

static long const base_length[LENGTH_CODES] =
{
	0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28,
	32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 0
};

static long const base_dist[D_CODES] =
{
	0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192,
	256, 384, 512, 768, 1024, 1536, 2048, 3072, 4096, 6144, 8192, 12288, 16384, 24576
};

static s_static_tree_desc static_l_desc =
{
	static_ltree, extra_lbits, LITERALS + 1, L_CODES, MAX_BITS
};

static s_static_tree_desc static_d_desc =
{
	static_dtree, extra_dbits, 0, D_CODES, MAX_BITS
};

static s_static_tree_desc static_bl_desc =
{
	NULL, extra_blbits, 0, BL_CODES, MAX_BL_BITS
};

e_block_state __stdcall function_2cc020(s_deflate_state *s, long flush);
e_block_state __stdcall function_2cc170(s_deflate_state *s, long flush);
e_block_state __stdcall function_2cc470(s_deflate_state *s, long flush);

static s_config const configuration_table[10] =
{
	{ 0, 0, 0, 0, function_2cc020 },
	{ 4, 4, 8, 4, function_2cc170 },
	{ 4, 5, 16, 8, function_2cc170 },
	{ 4, 6, 32, 32, function_2cc170 },
	{ 4, 4, 16, 16, function_2cc470 },
	{ 8, 16, 32, 32, function_2cc470 },
	{ 8, 16, 128, 128, function_2cc470 },
	{ 8, 32, 128, 256, function_2cc470 },
	{ 32, 128, 258, 1024, function_2cc470 },
	{ 32, 258, 258, 4096, function_2cc470 }
};

#define d_code(dist) ((dist) < 256 ? (dword)_dist_code[dist] : (dword)_dist_code[256 + ((dist) >> 7)])

#define put_byte(s, c) { s->pending_buf[s->pending++] = (byte)(c); }

#define put_short(s, w) \
{ \
	put_byte(s, (byte)((w) & 0xff)); \
	put_byte(s, (byte)((word)(w) >> 8)); \
}

#define send_bits(s, value, length) \
{ \
	long len = length; \
	if (s->bi_valid > (long)Buf_size - len) \
	{ \
		long val = value; \
		s->bi_buf |= (val << s->bi_valid); \
		put_short(s, s->bi_buf); \
		s->bi_buf = (word)val >> (Buf_size - s->bi_valid); \
		s->bi_valid += len - Buf_size; \
	} \
	else \
	{ \
		s->bi_buf |= (value) << s->bi_valid; \
		s->bi_valid += len; \
	} \
}

#define send_code(s, c, tree) send_bits(s, tree[c].fc.code, tree[c].dl.len)

#define pqremove(s, tree, top) \
{ \
	top = s->heap[1]; \
	s->heap[1] = s->heap[s->heap_len--]; \
	function_2cce90(s, tree, 1); \
}

#define smaller(tree, n, m, depth) \
	(tree[n].fc.freq < tree[m].fc.freq || (tree[n].fc.freq == tree[m].fc.freq && depth[n] <= depth[m]))

/* flushes the bit buffer to a byte boundary */
// @retail 0x2ce680
void function_2ce680(s_deflate_state *s)
{
	if (s->bi_valid > 8)
	{
		put_short(s, s->bi_buf);
	}
	else if (s->bi_valid > 0)
	{
		put_byte(s, s->bi_buf);
	}
	s->bi_buf = 0;
	s->bi_valid = 0;
}

/* flushes the bit buffer, keeping any bits modulo 8 */
// @retail 0x2ce600
void function_2ce600(s_deflate_state *s)
{
	if (s->bi_valid == 16)
	{
		put_short(s, s->bi_buf);
		s->bi_buf = 0;
		s->bi_valid = 0;
	}
	else if (s->bi_valid >= 8)
	{
		put_byte(s, (byte)s->bi_buf);
		s->bi_buf >>= 8;
		s->bi_valid -= 8;
	}
}

/* copies a stored block, prefixing its length and complement if header is nonzero */
// @retail 0x2ce6f0
void function_2ce6f0(s_deflate_state *s, byte *buf, dword len, long header)
{
	function_2ce680(s);
	s->last_eob_len = 8;
	if (header)
	{
		put_short(s, (word)len);
		put_short(s, (word)~len);
	}
	while (len--)
	{
		put_byte(s, *buf++);
	}
}

/* guesses whether the current block is binary or ASCII from its literal frequencies */
// @retail 0x2ce570
void function_2ce570(s_deflate_state *s)
{
	long n;
	dword non_ascii_freq = 0;
	dword ascii_freq = 0;

	for (n = 0; n < 7; n++)
		non_ascii_freq += s->dyn_ltree[n].fc.freq;
	for (; n < 128; n++)
		ascii_freq += s->dyn_ltree[n].fc.freq;
	for (; n < LITERALS; n++)
		non_ascii_freq += s->dyn_ltree[n].fc.freq;

	s->data_type = (byte)(non_ascii_freq > (ascii_freq >> 2) ? Z_BINARY : Z_ASCII);
}

/* initialises a new deflate block */
// @retail 0x2cce20
void function_2cce20(s_deflate_state *s)
{
	long n;

	for (n = 0; n < L_CODES; n++) s->dyn_ltree[n].fc.freq = 0;
	for (n = 0; n < D_CODES; n++) s->dyn_dtree[n].fc.freq = 0;
	for (n = 0; n < BL_CODES; n++) s->bl_tree[n].fc.freq = 0;

	s->dyn_ltree[END_BLOCK].fc.freq = 1;
	s->opt_len = s->static_len = 0L;
	s->last_lit = s->matches = 0;
}

/* initialises the tree data structures for a new deflate stream */
// @retail 0x2ccdc0
void function_2ccdc0(s_deflate_state *s)
{
	s->l_desc.dyn_tree = s->dyn_ltree;
	s->l_desc.stat_desc = &static_l_desc;

	s->d_desc.dyn_tree = s->dyn_dtree;
	s->d_desc.stat_desc = &static_d_desc;

	s->bl_desc.dyn_tree = s->bl_tree;
	s->bl_desc.stat_desc = &static_bl_desc;

	s->bi_buf = 0;
	s->bi_valid = 0;
	s->last_eob_len = 8;
	function_2cce20(s);
}

/* restores the heap property by moving subtree k downward */
// @retail 0x2cce90
void function_2cce90(s_deflate_state *s, s_ct_data const *tree, long k)
{
	long v = s->heap[k];
	long j = k << 1;

	while (j <= s->heap_len)
	{
		if (j < s->heap_len && smaller(tree, s->heap[j + 1], s->heap[j], s->depth))
			j++;
		if (smaller(tree, v, s->heap[j], s->depth))
			break;
		s->heap[k] = s->heap[j];
		k = j;
		j <<= 1;
	}
	s->heap[k] = v;
}

/* computes the optimal bit lengths for a Huffman tree */
// @retail 0x2ccf60
void function_2ccf60(s_deflate_state *s, s_tree_desc *desc)
{
	s_ct_data *tree = desc->dyn_tree;
	long max_code = desc->max_code;
	s_ct_data const *stree = desc->stat_desc->static_tree;
	long const *extra = desc->stat_desc->extra_bits;
	long base = desc->stat_desc->extra_base;
	long max_length = desc->stat_desc->max_length;
	long h;
	long n, m;
	long bits;
	long xbits;
	word f;
	long overflow = 0;

	for (bits = 0; bits <= MAX_BITS; bits++) s->bl_count[bits] = 0;

	tree[s->heap[s->heap_max]].dl.len = 0;

	for (h = s->heap_max + 1; h < HEAP_SIZE; h++)
	{
		n = s->heap[h];
		bits = tree[tree[n].dl.dad].dl.len + 1;
		if (bits > max_length)
		{
			bits = max_length;
			overflow++;
		}
		tree[n].dl.len = (word)bits;

		if (n > max_code)
			continue;

		s->bl_count[bits]++;
		xbits = 0;
		if (n >= base)
			xbits = extra[n - base];
		f = tree[n].fc.freq;
		s->opt_len += (dword)f * (bits + xbits);
		if (stree)
			s->static_len += (dword)f * (stree[n].dl.len + xbits);
	}
	if (overflow == 0)
		return;

	do
	{
		bits = max_length - 1;
		while (s->bl_count[bits] == 0)
			bits--;
		s->bl_count[bits]--;
		s->bl_count[bits + 1] += 2;
		s->bl_count[max_length]--;
		overflow -= 2;
	} while (overflow > 0);

	for (bits = max_length; bits != 0; bits--)
	{
		n = s->bl_count[bits];
		while (n != 0)
		{
			m = s->heap[--h];
			if (m > max_code)
				continue;
			if (tree[m].dl.len != bits)
			{
				s->opt_len += ((long)bits - (long)tree[m].dl.len) * (long)tree[m].fc.freq;
				tree[m].dl.len = (word)bits;
			}
			n--;
		}
	}
}

static __inline dword bi_reverse(dword code, long len)
{
	dword res = 0;
	do
	{
		res |= code & 1;
		code >>= 1;
		res <<= 1;
	} while (--len > 0);
	return res >> 1;
}

/* generates the Huffman codes for the given tree and bit counts */
// @retail 0x2cd1a0
void function_2cd1a0(s_ct_data *tree, long max_code, word const *bl_count)
{
	word next_code[MAX_BITS + 1];
	word code = 0;
	long bits;
	long n;

	for (bits = 1; bits <= MAX_BITS; bits++)
		next_code[bits] = code = (code + bl_count[bits - 1]) << 1;

	for (n = 0; n <= max_code; n++)
	{
		long len = tree[n].dl.len;
		if (len == 0)
			continue;
		tree[n].fc.code = (word)bi_reverse(next_code[len]++, len);
	}
}

/* constructs a Huffman tree and assigns bit lengths and codes */
// @retail 0x2cd220
void function_2cd220(s_deflate_state *s, s_tree_desc *desc)
{
	s_ct_data *tree = desc->dyn_tree;
	s_ct_data const *stree = desc->stat_desc->static_tree;
	long elems = desc->stat_desc->elems;
	long n, m;
	long max_code = -1;
	long node;

	s->heap_len = 0;
	s->heap_max = HEAP_SIZE;

	for (n = 0; n < elems; n++)
	{
		if (tree[n].fc.freq != 0)
		{
			s->heap[++s->heap_len] = max_code = n;
			s->depth[n] = 0;
		}
		else
		{
			tree[n].dl.len = 0;
		}
	}

	while (s->heap_len < 2)
	{
		node = s->heap[++s->heap_len] = (max_code < 2 ? ++max_code : 0);
		tree[node].fc.freq = 1;
		s->depth[node] = 0;
		s->opt_len--;
		if (stree)
			s->static_len -= stree[node].dl.len;
	}
	desc->max_code = max_code;

	for (n = s->heap_len / 2; n >= 1; n--)
		function_2cce90(s, tree, n);

	node = elems;
	do
	{
		pqremove(s, tree, n);
		m = s->heap[1];
		s->heap[--s->heap_max] = n;
		s->heap[--s->heap_max] = m;

		tree[node].fc.freq = (word)(tree[n].fc.freq + tree[m].fc.freq);
		s->depth[node] = (byte)((s->depth[n] >= s->depth[m] ? (dword)s->depth[n] : (dword)s->depth[m]) + 1);
		tree[n].dl.dad = tree[m].dl.dad = (word)node;
		s->heap[1] = node++;
		function_2cce90(s, tree, 1);
	} while (s->heap_len >= 2);

	s->heap[--s->heap_max] = s->heap[1];
	function_2ccf60(s, desc);
	function_2cd1a0(tree, max_code, s->bl_count);
}

/* scans a literal or distance tree to determine frequencies of bit-length codes */
// @retail 0x2cd410
void function_2cd410(s_deflate_state *s, s_ct_data *tree, long max_code)
{
	long n;
	long prevlen = -1;
	long curlen;
	long nextlen = tree[0].dl.len;
	long count = 0;
	long max_count = 7;
	long min_count = 4;

	if (nextlen == 0)
	{
		max_count = 138;
		min_count = 3;
	}
	tree[max_code + 1].dl.len = (word)0xffff;

	for (n = 0; n <= max_code; n++)
	{
		curlen = nextlen;
		nextlen = tree[n + 1].dl.len;
		if (++count < max_count && curlen == nextlen)
		{
			continue;
		}
		else if (count < min_count)
		{
			s->bl_tree[curlen].fc.freq = (word)(s->bl_tree[curlen].fc.freq + count);
		}
		else if (curlen != 0)
		{
			if (curlen != prevlen)
				s->bl_tree[curlen].fc.freq++;
			s->bl_tree[REP_3_6].fc.freq++;
		}
		else if (count <= 10)
		{
			s->bl_tree[REPZ_3_10].fc.freq++;
		}
		else
		{
			s->bl_tree[REPZ_11_138].fc.freq++;
		}
		count = 0;
		prevlen = curlen;
		if (nextlen == 0)
		{
			max_count = 138;
			min_count = 3;
		}
		else if (curlen == nextlen)
		{
			max_count = 6;
			min_count = 3;
		}
		else
		{
			max_count = 7;
			min_count = 4;
		}
	}
}

/* sends a literal or distance tree using the bit-length codes in bl_tree */
// @retail 0x2cd4f0
void function_2cd4f0(s_deflate_state *s, s_ct_data *tree, long max_code)
{
	long n;
	long prevlen = -1;
	long curlen;
	long nextlen = tree[0].dl.len;
	long count = 0;
	long max_count = 7;
	long min_count = 4;

	if (nextlen == 0)
	{
		max_count = 138;
		min_count = 3;
	}

	for (n = 0; n <= max_code; n++)
	{
		curlen = nextlen;
		nextlen = tree[n + 1].dl.len;
		if (++count < max_count && curlen == nextlen)
		{
			continue;
		}
		else if (count < min_count)
		{
			do
			{
				send_code(s, curlen, s->bl_tree);
			} while (--count != 0);
		}
		else if (curlen != 0)
		{
			if (curlen != prevlen)
			{
				send_code(s, curlen, s->bl_tree);
				count--;
			}
			send_code(s, REP_3_6, s->bl_tree);
			send_bits(s, count - 3, 2);
		}
		else if (count <= 10)
		{
			send_code(s, REPZ_3_10, s->bl_tree);
			send_bits(s, count - 3, 3);
		}
		else
		{
			send_code(s, REPZ_11_138, s->bl_tree);
			send_bits(s, count - 11, 7);
		}
		count = 0;
		prevlen = curlen;
		if (nextlen == 0)
		{
			max_count = 138;
			min_count = 3;
		}
		else if (curlen == nextlen)
		{
			max_count = 6;
			min_count = 3;
		}
		else
		{
			max_count = 7;
			min_count = 4;
		}
	}
}

/* builds the Huffman tree for the bit lengths and returns max_blindex */
// @retail 0x2cda00
long function_2cda00(s_deflate_state *s)
{
	long max_blindex;

	function_2cd410(s, s->dyn_ltree, s->l_desc.max_code);
	function_2cd410(s, s->dyn_dtree, s->d_desc.max_code);
	function_2cd220(s, &s->bl_desc);

	for (max_blindex = BL_CODES - 1; max_blindex >= 3; max_blindex--)
	{
		if (s->bl_tree[bl_order[max_blindex]].dl.len != 0)
			break;
	}
	s->opt_len += 3 * (max_blindex + 1) + 5 + 5 + 4;
	return max_blindex;
}

/* emits the header for a block using dynamic Huffman trees */
// @retail 0x2cda70
void function_2cda70(s_deflate_state *s, long lcodes, long dcodes, long blcodes)
{
	long rank;

	send_bits(s, lcodes - 257, 5);
	send_bits(s, dcodes - 1, 5);
	send_bits(s, blcodes - 4, 4);
	for (rank = 0; rank < blcodes; rank++)
		send_bits(s, s->bl_tree[bl_order[rank]].dl.len, 3);
	function_2cd4f0(s, s->dyn_ltree, lcodes - 1);
	function_2cd4f0(s, s->dyn_dtree, dcodes - 1);
}

/* sends a stored block */
// @retail 0x2cdce0
void function_2cdce0(s_deflate_state *s, byte *buf, dword stored_len, long eof)
{
	send_bits(s, (STORED_BLOCK << 1) + eof, 3);
	function_2ce6f0(s, buf, stored_len, 1);
}

/* sends one empty static block to keep byte alignment within 10 bits */
// @retail 0x2cdd80
void function_2cdd80(s_deflate_state *s)
{
	send_bits(s, STATIC_TREES << 1, 3);
	send_code(s, END_BLOCK, static_ltree);
	function_2ce600(s);
	if (1 + s->last_eob_len + 10 - s->bi_valid < 9)
	{
		send_bits(s, STATIC_TREES << 1, 3);
		send_code(s, END_BLOCK, static_ltree);
		function_2ce600(s);
	}
	s->last_eob_len = 7;
}

/* encodes the buffered literals and match distances using the given trees */
// @retail 0x2ce140
void function_2ce140(s_deflate_state *s, s_ct_data const *ltree, s_ct_data const *dtree)
{
	dword dist;
	long lc;
	dword lx = 0;
	dword code;
	long extra;

	if (s->last_lit != 0)
	{
		do
		{
			dist = s->d_buf[lx];
			lc = s->l_buf[lx++];
			if (dist == 0)
			{
				send_code(s, lc, ltree);
			}
			else
			{
				code = _length_code[lc];
				send_code(s, code + LITERALS + 1, ltree);
				extra = extra_lbits[code];
				if (extra != 0)
				{
					lc -= base_length[code];
					send_bits(s, lc, extra);
				}
				dist--;
				code = d_code(dist);
				send_code(s, code, dtree);
				extra = extra_dbits[code];
				if (extra != 0)
				{
					dist -= base_dist[code];
					send_bits(s, dist, extra);
				}
			}
		} while (lx < s->last_lit);
	}

	send_code(s, END_BLOCK, ltree);
	s->last_eob_len = ltree[END_BLOCK].dl.len;
}

/* chooses the best block encoding and emits it */
// @retail 0x2cdf70
void function_2cdf70(s_deflate_state *s, byte *buf, dword stored_len, long eof)
{
	dword opt_lenb, static_lenb;
	long max_blindex = 0;

	if (s->level > 0)
	{
		if (s->data_type == Z_UNKNOWN)
			function_2ce570(s);
		function_2cd220(s, &s->l_desc);
		function_2cd220(s, &s->d_desc);
		max_blindex = function_2cda00(s);
		opt_lenb = (s->opt_len + 3 + 7) >> 3;
		static_lenb = (s->static_len + 3 + 7) >> 3;
		if (static_lenb <= opt_lenb)
			opt_lenb = static_lenb;
	}
	else
	{
		opt_lenb = static_lenb = stored_len + 5;
	}

	if (stored_len + 4 <= opt_lenb && buf != NULL)
	{
		function_2cdce0(s, buf, stored_len, eof);
	}
	else if (static_lenb == opt_lenb)
	{
		send_bits(s, (STATIC_TREES << 1) + eof, 3);
		function_2ce140(s, static_ltree, static_dtree);
	}
	else
	{
		send_bits(s, (DYN_TREES << 1) + eof, 3);
		function_2cda70(s, s->l_desc.max_code + 1, s->d_desc.max_code + 1, max_blindex + 1);
		function_2ce140(s, s->dyn_ltree, s->dyn_dtree);
	}
	function_2cce20(s);
	if (eof)
		function_2ce680(s);
}

/* writes a 16-bit big-endian value into the pending buffer */
// @retail 0x2cb8c0
void function_2cb8c0(s_deflate_state *s, dword b)
{
	put_byte(s, (byte)(b >> 8));
	put_byte(s, (byte)(b & 0xff));
}

/* flushes as much pending output as possible to the stream */
// @retail 0x2cb8f0
void function_2cb8f0(s_inflate_stream *strm)
{
	dword len = ((s_deflate_state *)strm->state)->pending;

	if (len > strm->output_size)
		len = strm->output_size;
	if (len == 0)
		return;

	memcpy(strm->output, ((s_deflate_state *)strm->state)->pending_out, len);
	strm->output += len;
	((s_deflate_state *)strm->state)->pending_out += len;
	strm->total_output += len;
	strm->output_size -= len;
	((s_deflate_state *)strm->state)->pending -= len;
	if (((s_deflate_state *)strm->state)->pending == 0)
		((s_deflate_state *)strm->state)->pending_out = ((s_deflate_state *)strm->state)->pending_buf;
}

/* copies bytes from the input buffer into the window and updates Adler-32 */
// @retail 0x2cbc90
long function_2cbc90(s_inflate_stream *strm, byte *buf, dword size)
{
	dword len = strm->input_left;

	if (len > size)
		len = size;
	if (len == 0)
		return 0;

	strm->input_left -= len;
	if (!((s_deflate_state *)strm->state)->noheader)
		strm->checksum = function_2ce7b0(strm->checksum, strm->input, len);
	memcpy(buf, strm->input, len);
	strm->input += len;
	strm->total_input += len;
	return len;
}

/* initialises the longest-match table and configuration parameters */
// @retail 0x2cbd00
void function_2cbd00(s_deflate_state *s)
{
	s->window_size = 2 * s->w_size;
	s->head[s->hash_size - 1] = 0;
	memset(s->head, 0, (s->hash_size - 1) * sizeof(*s->head));

	s->max_lazy_match = configuration_table[s->level].max_lazy;
	s->good_match = configuration_table[s->level].good_length;
	s->nice_match = configuration_table[s->level].nice_length;
	s->max_chain_length = configuration_table[s->level].max_chain;

	s->strstart = 0;
	s->block_start = 0L;
	s->lookahead = 0;
	s->match_length = s->prev_length = MIN_MATCH - 1;
	s->match_available = 0;
	s->ins_h = 0;
}

/* searches for the longest match starting at or before cur_match */
// @retail 0x2cbd90
dword function_2cbd90(s_deflate_state *s, dword cur_match)
{
	dword chain_length = s->max_chain_length;
	byte *scan = s->window + s->strstart;
	byte *match;
	long len;
	long best_len = s->prev_length;
	long nice_match = s->nice_match;
	dword limit = s->strstart > (s->w_size - MIN_LOOKAHEAD) ?
		s->strstart - (s->w_size - MIN_LOOKAHEAD) : 0;
	word *prev = s->prev;
	dword wmask = s->w_mask;

	byte *strend = s->window + s->strstart + MAX_MATCH;
	byte scan_end1 = scan[best_len - 1];
	byte scan_end = scan[best_len];

	if (s->prev_length >= s->good_match)
		chain_length >>= 2;
	if ((dword)nice_match > s->lookahead)
		nice_match = s->lookahead;

	do
	{
		match = s->window + cur_match;
		if (match[best_len] != scan_end ||
			match[best_len - 1] != scan_end1 ||
			*match != *scan ||
			*++match != scan[1])
			continue;

		scan += 2;
		match++;
		do
		{
		} while (*++scan == *++match && *++scan == *++match &&
			*++scan == *++match && *++scan == *++match &&
			*++scan == *++match && *++scan == *++match &&
			*++scan == *++match && *++scan == *++match &&
			scan < strend);

		len = MAX_MATCH - (long)(strend - scan);
		scan = strend - MAX_MATCH;

		if (len > best_len)
		{
			s->match_start = cur_match;
			best_len = len;
			if (len >= nice_match)
				break;
			scan_end1 = scan[best_len - 1];
			scan_end = scan[best_len];
		}
	} while ((cur_match = prev[cur_match & wmask]) > limit && --chain_length != 0);

	if ((dword)best_len <= s->lookahead)
		return (dword)best_len;
	return s->lookahead;
}

#define UPDATE_HASH(s, h, c) (h = (((h) << s->hash_shift) ^ (c)) & s->hash_mask)

#define INSERT_STRING(s, str, match_head) \
	(UPDATE_HASH(s, s->ins_h, s->window[(str) + (MIN_MATCH - 1)]), \
	s->prev[(str) & s->w_mask] = match_head = s->head[s->ins_h], \
	s->head[s->ins_h] = (word)(str))

#define MAX_DIST(s) ((s)->w_size - MIN_LOOKAHEAD)

/* fills the sliding window from the input stream */
// @retail 0x2cbf00
void function_2cbf00(s_deflate_state *s)
{
	dword n, m;
	word *p;
	dword more;
	dword wsize = s->w_size;

	do
	{
		more = s->window_size - s->lookahead - s->strstart;
		if (more == 0 && s->strstart == 0 && s->lookahead == 0)
		{
			more = wsize;
		}
		else if (more == (dword)-1)
		{
			more--;
		}
		else if (s->strstart >= wsize + MAX_DIST(s))
		{
			memcpy(s->window, s->window + wsize, wsize);
			s->match_start -= wsize;
			s->strstart -= wsize;
			s->block_start -= (long)wsize;

			n = s->hash_size;
			p = &s->head[n];
			do
			{
				m = *--p;
				*p = (word)(m >= wsize ? m - wsize : 0);
			} while (--n);

			n = wsize;
			p = &s->prev[n];
			do
			{
				m = *--p;
				*p = (word)(m >= wsize ? m - wsize : 0);
			} while (--n);

			more += wsize;
		}
		if (s->strm->input_left == 0)
			return;

		n = function_2cbc90(s->strm, s->window + s->strstart + s->lookahead, more);
		s->lookahead += n;
		if (s->lookahead >= MIN_MATCH)
		{
			s->ins_h = s->window[s->strstart];
			UPDATE_HASH(s, s->ins_h, s->window[s->strstart + 1]);
		}
	} while (s->lookahead < MIN_LOOKAHEAD && s->strm->input_left != 0);
}

#define tr_tally_lit(s, c, flush) \
{ \
	byte cc = (c); \
	s->d_buf[s->last_lit] = 0; \
	s->l_buf[s->last_lit++] = cc; \
	s->dyn_ltree[cc].fc.freq++; \
	flush = (s->last_lit == s->lit_bufsize - 1); \
}

#define tr_tally_dist(s, distance, length, flush) \
{ \
	byte len = (byte)(length); \
	word dist = (word)(distance); \
	s->d_buf[s->last_lit] = dist; \
	s->l_buf[s->last_lit++] = len; \
	dist--; \
	s->dyn_ltree[_length_code[len] + LITERALS + 1].fc.freq++; \
	s->dyn_dtree[d_code(dist)].fc.freq++; \
	flush = (s->last_lit == s->lit_bufsize - 1); \
}

#define FLUSH_BLOCK_ONLY(s, eof) \
{ \
	function_2cdf70(s, s->block_start >= 0L ? &s->window[s->block_start] : NULL, \
		(dword)((long)s->strstart - s->block_start), (eof)); \
	s->block_start = (long)s->strstart; \
	function_2cb8f0(s->strm); \
}

#define FLUSH_BLOCK(s, eof) \
{ \
	FLUSH_BLOCK_ONLY(s, eof); \
	if (s->strm->output_size == 0) \
		return (eof) ? _finish_started : _need_more; \
}

/* copies input without compression (level 0) */
// @retail 0x2cc020
e_block_state __stdcall function_2cc020(s_deflate_state *s, long flush)
{
	dword max_block_size = 0xffff;
	dword max_start;

	if (max_block_size > s->pending_buf_size - 5)
		max_block_size = s->pending_buf_size - 5;

	for (;;)
	{
		if (s->lookahead <= 1)
		{
			function_2cbf00(s);
			if (s->lookahead == 0 && flush == Z_NO_FLUSH)
				return _need_more;
			if (s->lookahead == 0)
				break;
		}
		s->strstart += s->lookahead;
		s->lookahead = 0;

		max_start = (dword)s->block_start + max_block_size;
		if (s->strstart == 0 || s->strstart >= max_start)
		{
			s->lookahead = s->strstart - max_start;
			s->strstart = max_start;
			FLUSH_BLOCK(s, 0);
		}
		if (s->strstart - (dword)s->block_start >= MAX_DIST(s))
		{
			FLUSH_BLOCK(s, 0);
		}
	}
	FLUSH_BLOCK(s, flush == Z_FINISH);
	return flush == Z_FINISH ? _finish_done : _block_done_state;
}

/* compresses the stream using the fast greedy strategy (levels 1..3) */
// @retail 0x2cc170
e_block_state __stdcall function_2cc170(s_deflate_state *s, long flush)
{
	dword hash_head = 0;
	long bflush;

	for (;;)
	{
		if (s->lookahead < MIN_LOOKAHEAD)
		{
			function_2cbf00(s);
			if (s->lookahead < MIN_LOOKAHEAD && flush == Z_NO_FLUSH)
				return _need_more;
			if (s->lookahead == 0)
				break;
		}
		if (s->lookahead >= MIN_MATCH)
			INSERT_STRING(s, s->strstart, hash_head);

		if (hash_head != 0 && s->strstart - hash_head <= MAX_DIST(s))
		{
			if (s->strategy != Z_HUFFMAN_ONLY)
				s->match_length = function_2cbd90(s, hash_head);
		}
		if (s->match_length >= MIN_MATCH)
		{
			tr_tally_dist(s, s->strstart - s->match_start, s->match_length - MIN_MATCH, bflush);
			s->lookahead -= s->match_length;
			if (s->match_length <= s->max_lazy_match && s->lookahead >= MIN_MATCH)
			{
				s->match_length--;
				do
				{
					s->strstart++;
					INSERT_STRING(s, s->strstart, hash_head);
				} while (--s->match_length != 0);
				s->strstart++;
			}
			else
			{
				s->strstart += s->match_length;
				s->match_length = 0;
				s->ins_h = s->window[s->strstart];
				UPDATE_HASH(s, s->ins_h, s->window[s->strstart + 1]);
			}
		}
		else
		{
			tr_tally_lit(s, s->window[s->strstart], bflush);
			s->lookahead--;
			s->strstart++;
		}
		if (bflush)
			FLUSH_BLOCK(s, 0);
	}
	FLUSH_BLOCK(s, flush == Z_FINISH);
	return flush == Z_FINISH ? _finish_done : _block_done_state;
}

/* compresses the stream using lazy matching (levels 4..9) */
// @retail 0x2cc470
e_block_state __stdcall function_2cc470(s_deflate_state *s, long flush)
{
	dword hash_head = 0;
	long bflush;

	for (;;)
	{
		if (s->lookahead < MIN_LOOKAHEAD)
		{
			function_2cbf00(s);
			if (s->lookahead < MIN_LOOKAHEAD && flush == Z_NO_FLUSH)
				return _need_more;
			if (s->lookahead == 0)
				break;
		}
		if (s->lookahead >= MIN_MATCH)
			INSERT_STRING(s, s->strstart, hash_head);

		s->prev_length = s->match_length;
		s->prev_match = s->match_start;
		s->match_length = MIN_MATCH - 1;

		if (hash_head != 0 && s->prev_length < s->max_lazy_match &&
			s->strstart - hash_head <= MAX_DIST(s))
		{
			if (s->strategy != Z_HUFFMAN_ONLY)
				s->match_length = function_2cbd90(s, hash_head);
			if (s->match_length <= 5 && (s->strategy == Z_FILTERED ||
				(s->match_length == MIN_MATCH && s->strstart - s->match_start > TOO_FAR)))
				s->match_length = MIN_MATCH - 1;
		}

		if (s->prev_length >= MIN_MATCH && s->match_length <= s->prev_length)
		{
			dword max_insert = s->strstart + s->lookahead - MIN_MATCH;
			tr_tally_dist(s, s->strstart - 1 - s->prev_match, s->prev_length - MIN_MATCH, bflush);
			s->lookahead -= s->prev_length - 1;
			s->prev_length -= 2;
			do
			{
				if (++s->strstart <= max_insert)
					INSERT_STRING(s, s->strstart, hash_head);
			} while (--s->prev_length != 0);
			s->match_available = 0;
			s->match_length = MIN_MATCH - 1;
			s->strstart++;
			if (bflush)
				FLUSH_BLOCK(s, 0);
		}
		else if (s->match_available)
		{
			tr_tally_lit(s, s->window[s->strstart - 1], bflush);
			if (bflush)
				FLUSH_BLOCK_ONLY(s, 0);
			s->strstart++;
			s->lookahead--;
			if (s->strm->output_size == 0)
				return _need_more;
		}
		else
		{
			s->match_available = 1;
			s->strstart++;
			s->lookahead--;
		}
	}
	if (s->match_available)
	{
		tr_tally_lit(s, s->window[s->strstart - 1], bflush);
		s->match_available = 0;
	}
	FLUSH_BLOCK(s, flush == Z_FINISH);
	return flush == Z_FINISH ? _finish_done : _block_done_state;
}

/* ends a deflate stream, freeing all allocated state buffers */
// @retail 0x2cbbf0
long function_2cbbf0(s_inflate_stream *strm)
{
	long status;

	if (strm == NULL || strm->state == NULL)
		return Z_STREAM_ERROR;

	status = ((s_deflate_state *)strm->state)->status;
	if (status != INIT_STATE && status != BUSY_STATE && status != FINISH_STATE)
		return Z_STREAM_ERROR;

	if (((s_deflate_state *)strm->state)->pending_buf)
		strm->release(strm->opaque, ((s_deflate_state *)strm->state)->pending_buf);
	if (((s_deflate_state *)strm->state)->head)
		strm->release(strm->opaque, ((s_deflate_state *)strm->state)->head);
	if (((s_deflate_state *)strm->state)->prev)
		strm->release(strm->opaque, ((s_deflate_state *)strm->state)->prev);
	if (((s_deflate_state *)strm->state)->window)
		strm->release(strm->opaque, ((s_deflate_state *)strm->state)->window);

	strm->release(strm->opaque, strm->state);
	strm->state = NULL;
	return status == BUSY_STATE ? Z_DATA_ERROR : Z_OK;
}

/* resets a deflate stream without reallocating its buffers */
// @retail 0x2cb850
long function_2cb850(s_inflate_stream *strm)
{
	s_deflate_state *s;

	if (strm == NULL || strm->state == NULL ||
		strm->allocate == NULL || strm->release == NULL)
		return Z_STREAM_ERROR;

	strm->total_input = strm->total_output = 0;
	strm->message = NULL;
	strm->content_kind = Z_UNKNOWN;

	s = (s_deflate_state *)strm->state;
	s->pending = 0;
	s->pending_out = s->pending_buf;

	if (s->noheader < 0)
		s->noheader = 0;
	s->status = s->noheader ? BUSY_STATE : INIT_STATE;
	strm->checksum = 1;
	s->last_flush = Z_NO_FLUSH;

	function_2ccdc0(s);
	function_2cbd00(s);
	return Z_OK;
}

/* initialises a deflate stream with the given level, window bits and strategy */
// @retail 0x2cb640
long function_2cb640(s_inflate_stream *strm, long level, long method, long windowBits, long memLevel, long strategy,
	char const *version, long stream_size)
{
	s_deflate_state *s;
	long noheader = 0;
	word *overlay;

	if (version == NULL || version[0] != my_version[0] || stream_size != sizeof(s_inflate_stream))
		return Z_VERSION_ERROR;
	if (strm == NULL)
		return Z_STREAM_ERROR;

	strm->message = NULL;
	if (strm->allocate == NULL)
	{
		strm->allocate = function_2ce780;
		strm->opaque = NULL;
	}
	if (strm->release == NULL)
		strm->release = function_2ce7a0;

	if (level == -1)
		level = 6;
	if (windowBits < 0)
	{
		noheader = 1;
		windowBits = -windowBits;
	}
	if (memLevel < 1 || memLevel > 9 || method != Z_DEFLATED ||
		windowBits < 9 || windowBits > 15 || level < 0 || level > 9 ||
		strategy < 0 || strategy > Z_HUFFMAN_ONLY)
		return Z_STREAM_ERROR;

	s = (s_deflate_state *)strm->allocate(strm->opaque, 1, sizeof(s_deflate_state));
	if (s == NULL)
		return Z_MEM_ERROR;
	strm->state = (s_inflate_state *)s;
	s->strm = strm;

	s->noheader = noheader;
	s->w_bits = windowBits;
	s->w_size = 1 << s->w_bits;
	s->w_mask = s->w_size - 1;

	s->hash_bits = memLevel + 7;
	s->hash_size = 1 << s->hash_bits;
	s->hash_mask = s->hash_size - 1;
	s->hash_shift = (s->hash_bits + MIN_MATCH - 1) / MIN_MATCH;

	s->window = (byte *)strm->allocate(strm->opaque, s->w_size, 2 * sizeof(byte));
	s->prev = (word *)strm->allocate(strm->opaque, s->w_size, sizeof(word));
	s->head = (word *)strm->allocate(strm->opaque, s->hash_size, sizeof(word));

	s->lit_bufsize = 1 << (memLevel + 6);
	overlay = (word *)strm->allocate(strm->opaque, s->lit_bufsize, sizeof(word) + 2);
	s->pending_buf = (byte *)overlay;
	s->pending_buf_size = (dword)s->lit_bufsize * (sizeof(word) + 2L);

	if (s->window == NULL || s->prev == NULL || s->head == NULL || s->pending_buf == NULL)
	{
		strm->message = z_errmsg[2 - Z_MEM_ERROR];
		function_2cbbf0(strm);
		return Z_MEM_ERROR;
	}
	s->d_buf = overlay + s->lit_bufsize / sizeof(word);
	s->l_buf = s->pending_buf + (1 + sizeof(word)) * s->lit_bufsize;

	s->level = level;
	s->strategy = strategy;
	s->method = (byte)method;

	return function_2cb850(strm);
}

/* compresses as much data as possible for the deflate stream */
// @retail 0x2cb960
long function_2cb960(s_inflate_stream *strm, long flush)
{
	long old_flush;
	s_deflate_state *s;

	if (strm == NULL || strm->state == NULL || flush > Z_FINISH || flush < 0)
		return Z_STREAM_ERROR;
	s = (s_deflate_state *)strm->state;

	if (strm->output == NULL || (strm->input == NULL && strm->input_left != 0) ||
		(s->status == FINISH_STATE && flush != Z_FINISH))
	{
		strm->message = z_errmsg[2 - Z_STREAM_ERROR];
		return Z_STREAM_ERROR;
	}
	if (strm->output_size == 0)
	{
		strm->message = z_errmsg[2 - Z_BUF_ERROR];
		return Z_BUF_ERROR;
	}

	s->strm = strm;
	old_flush = s->last_flush;
	s->last_flush = flush;

	if (s->status == INIT_STATE)
	{
		dword header = (Z_DEFLATED + ((s->w_bits - 8) << 4)) << 8;
		dword level_flags = (s->level - 1) >> 1;

		if (level_flags > 3)
			level_flags = 3;
		header |= (level_flags << 6);
		if (s->strstart != 0)
			header |= 0x20;
		header += 31 - (header % 31);

		s->status = BUSY_STATE;
		function_2cb8c0(s, header);

		if (s->strstart != 0)
		{
			function_2cb8c0(s, strm->checksum >> 16);
			function_2cb8c0(s, strm->checksum & 0xffff);
		}
		strm->checksum = 1L;
	}

	if (s->pending != 0)
	{
		function_2cb8f0(strm);
		if (strm->output_size == 0)
		{
			s->last_flush = -1;
			return Z_OK;
		}
	}
	else if (strm->input_left == 0 && flush <= old_flush && flush != Z_FINISH)
	{
		strm->message = z_errmsg[2 - Z_BUF_ERROR];
		return Z_BUF_ERROR;
	}

	if (s->status == FINISH_STATE && strm->input_left != 0)
	{
		strm->message = z_errmsg[2 - Z_BUF_ERROR];
		return Z_BUF_ERROR;
	}

	if (strm->input_left != 0 || s->lookahead != 0 ||
		(flush != Z_NO_FLUSH && s->status != FINISH_STATE))
	{
		e_block_state bstate;

		bstate = configuration_table[s->level].func(s, flush);
		if (bstate == _finish_started || bstate == _finish_done)
			s->status = FINISH_STATE;
		if (bstate == _need_more || bstate == _finish_started)
		{
			if (strm->output_size == 0)
				s->last_flush = -1;
			return Z_OK;
		}
		if (bstate == _block_done_state)
		{
			if (flush == Z_PARTIAL_FLUSH)
			{
				function_2cdd80(s);
			}
			else
			{
				function_2cdce0(s, NULL, 0L, 0);
				if (flush == Z_FULL_FLUSH)
				{
					s->head[s->hash_size - 1] = 0;
					memset(s->head, 0, (s->hash_size - 1) * sizeof(*s->head));
				}
			}
			function_2cb8f0(strm);
			if (strm->output_size == 0)
			{
				s->last_flush = -1;
				return Z_OK;
			}
		}
	}

	if (flush != Z_FINISH)
		return Z_OK;
	if (s->noheader)
		return Z_STREAM_END;

	function_2cb8c0(s, strm->checksum >> 16);
	function_2cb8c0(s, strm->checksum & 0xffff);
	function_2cb8f0(strm);
	s->noheader = -1;
	return s->pending != 0 ? Z_OK : Z_STREAM_END;
}

/* compresses source into destination at the given compression level */
// @retail 0x2cb510
long __stdcall function_2cb510(byte *destination, long *destination_size, byte const *source, long source_size,
	long level, block_allocate allocate, block_free release, void *opaque)
{
	s_inflate_stream stream;
	long err;

	stream.input = source;
	stream.input_left = (dword)source_size;
	stream.output = destination;
	stream.output_size = (dword)*destination_size;
	stream.allocate = allocate;
	stream.release = release;
	stream.opaque = opaque;

	err = function_2cb640(&stream, level, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY, "1.1.4", sizeof(stream));
	if (err != Z_OK)
		return err;

	err = function_2cb960(&stream, Z_FINISH);
	if (err != Z_STREAM_END)
	{
		function_2cbbf0(&stream);
		return err == Z_OK ? Z_BUF_ERROR : err;
	}
	*destination_size = (long)stream.total_output;
	err = function_2cbbf0(&stream);
	return err;
}
