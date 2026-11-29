// @flags /O2 /Gr
/* UNKNOWN_2CCDC0.CPP: the Huffman trees of the game's zlib 1.1.4 deflate
   (trees.c: counting a block's literals, lengths and distances, building
   its trees and sending it stored, with the static trees or with its own).
   Built with the game's link-time code generation, so it takes its
   arguments in registers. zlib is (C) 1995-2002 Jean-loup Gailly and Mark
   Adler, under the zlib license; these bodies are rebuilt from the game's
   binary */

#include "unknown_2cb640.h"

#define BUFFER_SIZE 16
#define REP_3_6 16
#define REPZ_3_10 17
#define REPZ_11_138 18
#define SMALLEST 1

/* the extra bits of each length code (zlib's extra_lbits) */
long const g_44f9f0[LENGTH_CODES] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

/* the extra bits of each distance code (extra_dbits) */
long const g_44fa68[D_CODES] =
	{0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

/* the extra bits of each bit length code (extra_blbits) */
long const g_44fae0[BL_CODES] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 3, 7};

/* the order the bit length codes are sent in (bl_order) */
byte const g_44fb2c[BL_CODES] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

/* the static literal tree, its codes bit-reversed (zlib's static_ltree) */
s_tree_node const g_44fb40[288] =
{
	{{12}, {8}}, {{140}, {8}}, {{76}, {8}}, {{204}, {8}}, {{44}, {8}},
	{{172}, {8}}, {{108}, {8}}, {{236}, {8}}, {{28}, {8}}, {{156}, {8}},
	{{92}, {8}}, {{220}, {8}}, {{60}, {8}}, {{188}, {8}}, {{124}, {8}},
	{{252}, {8}}, {{2}, {8}}, {{130}, {8}}, {{66}, {8}}, {{194}, {8}},
	{{34}, {8}}, {{162}, {8}}, {{98}, {8}}, {{226}, {8}}, {{18}, {8}},
	{{146}, {8}}, {{82}, {8}}, {{210}, {8}}, {{50}, {8}}, {{178}, {8}},
	{{114}, {8}}, {{242}, {8}}, {{10}, {8}}, {{138}, {8}}, {{74}, {8}},
	{{202}, {8}}, {{42}, {8}}, {{170}, {8}}, {{106}, {8}}, {{234}, {8}},
	{{26}, {8}}, {{154}, {8}}, {{90}, {8}}, {{218}, {8}}, {{58}, {8}},
	{{186}, {8}}, {{122}, {8}}, {{250}, {8}}, {{6}, {8}}, {{134}, {8}},
	{{70}, {8}}, {{198}, {8}}, {{38}, {8}}, {{166}, {8}}, {{102}, {8}},
	{{230}, {8}}, {{22}, {8}}, {{150}, {8}}, {{86}, {8}}, {{214}, {8}},
	{{54}, {8}}, {{182}, {8}}, {{118}, {8}}, {{246}, {8}}, {{14}, {8}},
	{{142}, {8}}, {{78}, {8}}, {{206}, {8}}, {{46}, {8}}, {{174}, {8}},
	{{110}, {8}}, {{238}, {8}}, {{30}, {8}}, {{158}, {8}}, {{94}, {8}},
	{{222}, {8}}, {{62}, {8}}, {{190}, {8}}, {{126}, {8}}, {{254}, {8}},
	{{1}, {8}}, {{129}, {8}}, {{65}, {8}}, {{193}, {8}}, {{33}, {8}},
	{{161}, {8}}, {{97}, {8}}, {{225}, {8}}, {{17}, {8}}, {{145}, {8}},
	{{81}, {8}}, {{209}, {8}}, {{49}, {8}}, {{177}, {8}}, {{113}, {8}},
	{{241}, {8}}, {{9}, {8}}, {{137}, {8}}, {{73}, {8}}, {{201}, {8}},
	{{41}, {8}}, {{169}, {8}}, {{105}, {8}}, {{233}, {8}}, {{25}, {8}},
	{{153}, {8}}, {{89}, {8}}, {{217}, {8}}, {{57}, {8}}, {{185}, {8}},
	{{121}, {8}}, {{249}, {8}}, {{5}, {8}}, {{133}, {8}}, {{69}, {8}},
	{{197}, {8}}, {{37}, {8}}, {{165}, {8}}, {{101}, {8}}, {{229}, {8}},
	{{21}, {8}}, {{149}, {8}}, {{85}, {8}}, {{213}, {8}}, {{53}, {8}},
	{{181}, {8}}, {{117}, {8}}, {{245}, {8}}, {{13}, {8}}, {{141}, {8}},
	{{77}, {8}}, {{205}, {8}}, {{45}, {8}}, {{173}, {8}}, {{109}, {8}},
	{{237}, {8}}, {{29}, {8}}, {{157}, {8}}, {{93}, {8}}, {{221}, {8}},
	{{61}, {8}}, {{189}, {8}}, {{125}, {8}}, {{253}, {8}}, {{19}, {9}},
	{{275}, {9}}, {{147}, {9}}, {{403}, {9}}, {{83}, {9}}, {{339}, {9}},
	{{211}, {9}}, {{467}, {9}}, {{51}, {9}}, {{307}, {9}}, {{179}, {9}},
	{{435}, {9}}, {{115}, {9}}, {{371}, {9}}, {{243}, {9}}, {{499}, {9}},
	{{11}, {9}}, {{267}, {9}}, {{139}, {9}}, {{395}, {9}}, {{75}, {9}},
	{{331}, {9}}, {{203}, {9}}, {{459}, {9}}, {{43}, {9}}, {{299}, {9}},
	{{171}, {9}}, {{427}, {9}}, {{107}, {9}}, {{363}, {9}}, {{235}, {9}},
	{{491}, {9}}, {{27}, {9}}, {{283}, {9}}, {{155}, {9}}, {{411}, {9}},
	{{91}, {9}}, {{347}, {9}}, {{219}, {9}}, {{475}, {9}}, {{59}, {9}},
	{{315}, {9}}, {{187}, {9}}, {{443}, {9}}, {{123}, {9}}, {{379}, {9}},
	{{251}, {9}}, {{507}, {9}}, {{7}, {9}}, {{263}, {9}}, {{135}, {9}},
	{{391}, {9}}, {{71}, {9}}, {{327}, {9}}, {{199}, {9}}, {{455}, {9}},
	{{39}, {9}}, {{295}, {9}}, {{167}, {9}}, {{423}, {9}}, {{103}, {9}},
	{{359}, {9}}, {{231}, {9}}, {{487}, {9}}, {{23}, {9}}, {{279}, {9}},
	{{151}, {9}}, {{407}, {9}}, {{87}, {9}}, {{343}, {9}}, {{215}, {9}},
	{{471}, {9}}, {{55}, {9}}, {{311}, {9}}, {{183}, {9}}, {{439}, {9}},
	{{119}, {9}}, {{375}, {9}}, {{247}, {9}}, {{503}, {9}}, {{15}, {9}},
	{{271}, {9}}, {{143}, {9}}, {{399}, {9}}, {{79}, {9}}, {{335}, {9}},
	{{207}, {9}}, {{463}, {9}}, {{47}, {9}}, {{303}, {9}}, {{175}, {9}},
	{{431}, {9}}, {{111}, {9}}, {{367}, {9}}, {{239}, {9}}, {{495}, {9}},
	{{31}, {9}}, {{287}, {9}}, {{159}, {9}}, {{415}, {9}}, {{95}, {9}},
	{{351}, {9}}, {{223}, {9}}, {{479}, {9}}, {{63}, {9}}, {{319}, {9}},
	{{191}, {9}}, {{447}, {9}}, {{127}, {9}}, {{383}, {9}}, {{255}, {9}},
	{{511}, {9}}, {{0}, {7}}, {{64}, {7}}, {{32}, {7}}, {{96}, {7}},
	{{16}, {7}}, {{80}, {7}}, {{48}, {7}}, {{112}, {7}}, {{8}, {7}},
	{{72}, {7}}, {{40}, {7}}, {{104}, {7}}, {{24}, {7}}, {{88}, {7}},
	{{56}, {7}}, {{120}, {7}}, {{4}, {7}}, {{68}, {7}}, {{36}, {7}},
	{{100}, {7}}, {{20}, {7}}, {{84}, {7}}, {{52}, {7}}, {{116}, {7}},
	{{3}, {8}}, {{131}, {8}}, {{67}, {8}}, {{195}, {8}}, {{35}, {8}},
	{{163}, {8}}, {{99}, {8}}, {{227}, {8}}
};

/* the static distance tree (static_dtree) */
s_tree_node const g_44ffc0[30] =
{
	{{0}, {5}}, {{16}, {5}}, {{8}, {5}}, {{24}, {5}}, {{4}, {5}},
	{{20}, {5}}, {{12}, {5}}, {{28}, {5}}, {{2}, {5}}, {{18}, {5}},
	{{10}, {5}}, {{26}, {5}}, {{6}, {5}}, {{22}, {5}}, {{14}, {5}},
	{{30}, {5}}, {{1}, {5}}, {{17}, {5}}, {{9}, {5}}, {{25}, {5}},
	{{5}, {5}}, {{21}, {5}}, {{13}, {5}}, {{29}, {5}}, {{3}, {5}},
	{{19}, {5}}, {{11}, {5}}, {{27}, {5}}, {{7}, {5}}, {{23}, {5}}
};

/* the distance code of each distance - 1: the first 256 directly, the rest by their top bits (_dist_code) */
byte const g_450038[512] =
{
	 0,  1,  2,  3,  4,  4,  5,  5,  6,  6,  6,  6,  7,  7,  7,  7,  8,  8,  8,  8,
	 8,  8,  8,  8,  9,  9,  9,  9,  9,  9,  9,  9, 10, 10, 10, 10, 10, 10, 10, 10,
	10, 10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11,
	11, 11, 11, 11, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12,
	12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13,
	13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13, 13,
	13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
	14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,  0,  0, 16, 17,
	18, 18, 19, 19, 20, 20, 20, 20, 21, 21, 21, 21, 22, 22, 22, 22, 22, 22, 22, 22,
	23, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	24, 24, 24, 24, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 27, 27, 27, 27, 27, 27, 27, 27,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
	27, 27, 27, 27, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28,
	28, 28, 28, 28, 28, 28, 28, 28, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29,
	29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29, 29
};

/* the length code of each match length - 3 (_length_code) */
byte const g_450238[256] =
{
	 0,  1,  2,  3,  4,  5,  6,  7,  8,  8,  9,  9, 10, 10, 11, 11, 12, 12, 12, 12,
	13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 15, 16, 16, 16, 16, 16, 16, 16, 16,
	17, 17, 17, 17, 17, 17, 17, 17, 18, 18, 18, 18, 18, 18, 18, 18, 19, 19, 19, 19,
	19, 19, 19, 19, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20,
	21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 21, 22, 22, 22, 22,
	22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 23, 23, 23,
	23, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24, 24,
	25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25,
	25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 25, 26, 26, 26, 26, 26, 26, 26, 26,
	26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26, 26,
	26, 26, 26, 26, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27,
	27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 28
};

/* the first match length of each length code (base_length) */
long const g_450338[LENGTH_CODES] =
	{0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 0};

/* the first distance of each distance code (base_dist) */
long const g_4503b0[D_CODES] =
{
	0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024, 1536, 2048, 3072, 4096,
	6144, 8192, 12288, 16384, 24576
};

/* the static descriptors of the literal, distance and bit length trees (static_l_desc, static_d_desc,
   static_bl_desc) */
s_static_tree const g_475d84 = {g_44fb40, g_44f9f0, LITERALS + 1, L_CODES, MAX_BITS};
s_static_tree const g_475d98 = {g_44ffc0, g_44fa68, 0, D_CODES, MAX_BITS};
s_static_tree const g_475dac = {NULL, g_44fae0, 0, BL_CODES, 7};

#define PUT_BYTE(s, c) {(s)->pending_buffer[(s)->pending++] = (c);}
#define PUT_SHORT(s, w) \
	{ \
		PUT_BYTE(s, (byte)((w) & 0xff)); \
		PUT_BYTE(s, (byte)((word)(w) >> 8)); \
	}
#define SEND_BITS(s, value, length) \
	{ \
		long len = (length); \
		if ((s)->bit_valid > (long)BUFFER_SIZE - len) \
		{ \
			long val = (value); \
			(s)->bit_buffer |= (val << (s)->bit_valid); \
			PUT_SHORT(s, (s)->bit_buffer); \
			(s)->bit_buffer = (word)val >> (BUFFER_SIZE - (s)->bit_valid); \
			(s)->bit_valid += len - BUFFER_SIZE; \
		} \
		else \
		{ \
			(s)->bit_buffer |= (value) << (s)->bit_valid; \
			(s)->bit_valid += len; \
		} \
	}
#define SEND_CODE(s, c, tree) SEND_BITS(s, (tree)[c].fc.code, (tree)[c].dl.length)

#define SMALLER(tree, n, m, depth) \
	((tree)[n].fc.frequency < (tree)[m].fc.frequency || \
	((tree)[n].fc.frequency == (tree)[m].fc.frequency && (depth)[n] <= (depth)[m]))

void __stdcall function_2cce20(s_deflate_state *s);
void __stdcall function_2ce570(s_deflate_state *s);
void __stdcall function_2ce600(s_deflate_state *s);
void __stdcall function_2ce680(s_deflate_state *s);
void __stdcall function_2ce6f0(s_deflate_state *s, char *buffer, unsigned length, long header);
void __stdcall function_2ce140(s_deflate_state *s, s_tree_node const *literal_tree, s_tree_node const *distance_tree);

/* sets up the trees of a new stream */
// @retail 0x2ccdc0
void __stdcall function_2ccdc0(s_deflate_state *s)
{
	s->literal_descriptor.dynamic_tree = s->dynamic_literal_tree;
	s->literal_descriptor.static_descriptor = &g_475d84;
	s->distance_descriptor.dynamic_tree = s->dynamic_distance_tree;
	s->distance_descriptor.static_descriptor = &g_475d98;
	s->bit_length_descriptor.dynamic_tree = s->bit_length_tree;
	s->bit_length_descriptor.static_descriptor = &g_475dac;
	s->bit_buffer = 0;
	s->bit_valid = 0;
	s->last_eob_length = 8;
	function_2cce20(s);
}

/* starts a new block */
// @retail 0x2cce20
void __stdcall function_2cce20(s_deflate_state *s)
{
	long n;

	for (n = 0; n < L_CODES; n++)
		s->dynamic_literal_tree[n].fc.frequency = 0;
	for (n = 0; n < D_CODES; n++)
		s->dynamic_distance_tree[n].fc.frequency = 0;
	for (n = 0; n < BL_CODES; n++)
		s->bit_length_tree[n].fc.frequency = 0;
	s->dynamic_literal_tree[END_BLOCK].fc.frequency = 1;
	s->optimal_length = s->static_length = 0L;
	s->last_literal = s->matches = 0;
}

/* sifts the node at k of the heap down to its place */
// @retail 0x2cce90
void __stdcall function_2cce90(s_deflate_state *s, s_tree_node *tree, long k)
{
	long v = s->heap[k];
	long j = k << 1;

	while (j <= s->heap_length)
	{
		if (j < s->heap_length && SMALLER(tree, s->heap[j + 1], s->heap[j], s->depth))
			j++;
		if (SMALLER(tree, v, s->heap[j], s->depth))
			break;
		s->heap[k] = s->heap[j];
		k = j;
		j <<= 1;
	}
	s->heap[k] = v;
}

/* gives each node of a built tree its bit length, keeping them within the tree's maximum, and counts the block's
   optimal and static lengths */
// @retail 0x2ccf60
void __stdcall function_2ccf60(s_deflate_state *s, s_tree_descriptor *descriptor)
{
	s_tree_node *tree = descriptor->dynamic_tree;
	long max_code = descriptor->max_code;
	s_tree_node const *static_tree = descriptor->static_descriptor->static_tree;
	long const *extra = descriptor->static_descriptor->extra_bits;
	long base = descriptor->static_descriptor->extra_base;
	long max_length = descriptor->static_descriptor->max_length;
	long h;
	long n, m;
	long bits;
	long extra_bits;
	word f;
	long overflow = 0;

	for (bits = 0; bits <= MAX_BITS; bits++)
		s->bit_length_count[bits] = 0;
	tree[s->heap[s->heap_max]].dl.length = 0;
	for (h = s->heap_max + 1; h < HEAP_SIZE; h++)
	{
		n = s->heap[h];
		bits = tree[tree[n].dl.parent].dl.length + 1;
		if (bits > max_length)
			bits = max_length, overflow++;
		tree[n].dl.length = (word)bits;
		if (n > max_code)
			continue;
		s->bit_length_count[bits]++;
		extra_bits = 0;
		if (n >= base)
			extra_bits = extra[n - base];
		f = tree[n].fc.frequency;
		s->optimal_length += (dword)f * (bits + extra_bits);
		if (static_tree)
			s->static_length += (dword)f * (static_tree[n].dl.length + extra_bits);
	}
	if (overflow == 0)
		return;
	do
	{
		bits = max_length - 1;
		while (s->bit_length_count[bits] == 0)
			bits--;
		s->bit_length_count[bits]--;
		s->bit_length_count[bits + 1] += 2;
		s->bit_length_count[max_length]--;
		overflow -= 2;
	} while (overflow > 0);
	for (bits = max_length; bits != 0; bits--)
	{
		n = s->bit_length_count[bits];
		while (n != 0)
		{
			m = s->heap[--h];
			if (m > max_code)
				continue;
			if (tree[m].dl.length != (unsigned)bits)
			{
				s->optimal_length += ((long)bits - (long)tree[m].dl.length) * (long)tree[m].fc.frequency;
				tree[m].dl.length = (word)bits;
			}
			n--;
		}
	}
}

/* reverses the low length bits of code */
static unsigned bit_reverse(unsigned code, long length)
{
	unsigned result = 0;

	do
	{
		result |= code & 1;
		code >>= 1, result <<= 1;
	} while (--length > 0);
	return result >> 1;
}

/* gives each node of a tree up to max_code its code from the counts of each bit length */
// @retail 0x2cd1a0
void __stdcall function_2cd1a0(s_tree_node *tree, long max_code, word *bit_length_count)
{
	word next_code[MAX_BITS + 1];
	word code = 0;
	long bits;
	long n;

	for (bits = 1; bits <= MAX_BITS; bits++)
		next_code[bits] = code = (code + bit_length_count[bits - 1]) << 1;
	for (n = 0; n <= max_code; n++)
	{
		long length = tree[n].dl.length;

		if (length == 0)
			continue;
		tree[n].fc.code = (word)bit_reverse(next_code[length]++, length);
	}
}

/* builds a tree's Huffman codes from its frequencies */
// @retail 0x2cd220
void __stdcall function_2cd220(s_deflate_state *s, s_tree_descriptor *descriptor)
{
	s_tree_node *tree = descriptor->dynamic_tree;
	s_tree_node const *static_tree = descriptor->static_descriptor->static_tree;
	long elements = descriptor->static_descriptor->elements;
	long n, m;
	long max_code = -1;
	long node;

	s->heap_length = 0, s->heap_max = HEAP_SIZE;
	for (n = 0; n < elements; n++)
	{
		if (tree[n].fc.frequency != 0)
		{
			s->heap[++(s->heap_length)] = max_code = n;
			s->depth[n] = 0;
		}
		else
			tree[n].dl.length = 0;
	}
	while (s->heap_length < 2)
	{
		node = s->heap[++(s->heap_length)] = (max_code < 2 ? ++max_code : 0);
		tree[node].fc.frequency = 1;
		s->depth[node] = 0;
		s->optimal_length--;
		if (static_tree)
			s->static_length -= static_tree[node].dl.length;
	}
	descriptor->max_code = max_code;
	for (n = s->heap_length / 2; n >= 1; n--)
		function_2cce90(s, tree, n);
	node = elements;
	do
	{
		n = s->heap[SMALLEST];
		s->heap[SMALLEST] = s->heap[s->heap_length--];
		function_2cce90(s, tree, SMALLEST);
		m = s->heap[SMALLEST];
		s->heap[--(s->heap_max)] = n;
		s->heap[--(s->heap_max)] = m;
		tree[node].fc.frequency = tree[n].fc.frequency + tree[m].fc.frequency;
		/* zlib's MAX, whose arms C promotes to int */
		s->depth[node] = (byte)((s->depth[n] >= s->depth[m] ? (long)s->depth[n] : (long)s->depth[m]) + 1);
		tree[n].dl.parent = tree[m].dl.parent = (word)node;
		s->heap[SMALLEST] = node++;
		function_2cce90(s, tree, SMALLEST);
	} while (s->heap_length >= 2);
	s->heap[--(s->heap_max)] = s->heap[SMALLEST];
	function_2ccf60(s, descriptor);
	function_2cd1a0(tree, max_code, s->bit_length_count);
}

/* counts the bit length codes a tree's lengths will be sent with */
// @retail 0x2cd410
void __stdcall function_2cd410(s_deflate_state *s, s_tree_node *tree, long max_code)
{
	long n;
	long previous_length = -1;
	long current_length;
	long next_length = tree[0].dl.length;
	long count = 0;
	long max_count = 7;
	long min_count = 4;

	if (next_length == 0)
		max_count = 138, min_count = 3;
	tree[max_code + 1].dl.length = (word)0xffff;
	for (n = 0; n <= max_code; n++)
	{
		current_length = next_length;
		next_length = tree[n + 1].dl.length;
		if (++count < max_count && current_length == next_length)
			continue;
		else if (count < min_count)
			s->bit_length_tree[current_length].fc.frequency += count;
		else if (current_length != 0)
		{
			if (current_length != previous_length)
				s->bit_length_tree[current_length].fc.frequency++;
			s->bit_length_tree[REP_3_6].fc.frequency++;
		}
		else if (count <= 10)
			s->bit_length_tree[REPZ_3_10].fc.frequency++;
		else
			s->bit_length_tree[REPZ_11_138].fc.frequency++;
		count = 0;
		previous_length = current_length;
		if (next_length == 0)
			max_count = 138, min_count = 3;
		else if (current_length == next_length)
			max_count = 6, min_count = 3;
		else
			max_count = 7, min_count = 4;
	}
}

/* sends a tree's lengths with the bit length codes */
// @retail 0x2cd4f0
void __stdcall function_2cd4f0(s_deflate_state *s, s_tree_node *tree, long max_code)
{
	long n;
	long previous_length = -1;
	long current_length;
	long next_length = tree[0].dl.length;
	long count = 0;
	long max_count = 7;
	long min_count = 4;

	if (next_length == 0)
		max_count = 138, min_count = 3;
	for (n = 0; n <= max_code; n++)
	{
		current_length = next_length;
		next_length = tree[n + 1].dl.length;
		if (++count < max_count && current_length == next_length)
			continue;
		else if (count < min_count)
		{
			do
			{
				SEND_CODE(s, current_length, s->bit_length_tree);
			} while (--count != 0);
		}
		else if (current_length != 0)
		{
			if (current_length != previous_length)
			{
				SEND_CODE(s, current_length, s->bit_length_tree);
				count--;
			}
			SEND_CODE(s, REP_3_6, s->bit_length_tree);
			SEND_BITS(s, count - 3, 2);
		}
		else if (count <= 10)
		{
			SEND_CODE(s, REPZ_3_10, s->bit_length_tree);
			SEND_BITS(s, count - 3, 3);
		}
		else
		{
			SEND_CODE(s, REPZ_11_138, s->bit_length_tree);
			SEND_BITS(s, count - 11, 7);
		}
		count = 0;
		previous_length = current_length;
		if (next_length == 0)
			max_count = 138, min_count = 3;
		else if (current_length == next_length)
			max_count = 6, min_count = 3;
		else
			max_count = 7, min_count = 4;
	}
}

/* builds the bit length tree of the block's two trees; the index in the send order of the last bit length code
   to send */
// @retail 0x2cda00
long __stdcall function_2cda00(s_deflate_state *s)
{
	long max_index;

	function_2cd410(s, s->dynamic_literal_tree, s->literal_descriptor.max_code);
	function_2cd410(s, s->dynamic_distance_tree, s->distance_descriptor.max_code);
	function_2cd220(s, &s->bit_length_descriptor);
	for (max_index = BL_CODES - 1; max_index >= 3; max_index--)
	{
		if (s->bit_length_tree[g_44fb2c[max_index]].dl.length != 0)
			break;
	}
	s->optimal_length += 3 * (max_index + 1) + 5 + 5 + 4;
	return max_index;
}

/* sends the header of a block with its own trees */
// @retail 0x2cda70
void __stdcall function_2cda70(s_deflate_state *s, long literal_codes, long distance_codes, long bit_length_codes)
{
	long rank;

	SEND_BITS(s, literal_codes - 257, 5);
	SEND_BITS(s, distance_codes - 1, 5);
	SEND_BITS(s, bit_length_codes - 4, 4);
	for (rank = 0; rank < bit_length_codes; rank++)
	{
		SEND_BITS(s, s->bit_length_tree[g_44fb2c[rank]].dl.length, 3);
	}
	function_2cd4f0(s, s->dynamic_literal_tree, literal_codes - 1);
	function_2cd4f0(s, s->dynamic_distance_tree, distance_codes - 1);
}

/* sends a stored block */
// @retail 0x2cdce0
void __stdcall function_2cdce0(s_deflate_state *s, char *buffer, dword stored_length, long eof)
{
	SEND_BITS(s, (0 << 1) + eof, 3);
	function_2ce6f0(s, buffer, (unsigned)stored_length, 1);
}

/* sends an empty static block so the inflating side gets everything sent so far */
// @retail 0x2cdd80
void __stdcall function_2cdd80(s_deflate_state *s)
{
	SEND_BITS(s, 1 << 1, 3);
	SEND_CODE(s, END_BLOCK, g_44fb40);
	function_2ce600(s);
	if (1 + s->last_eob_length + 10 - s->bit_valid < 9)
	{
		SEND_BITS(s, 1 << 1, 3);
		SEND_CODE(s, END_BLOCK, g_44fb40);
		function_2ce600(s);
	}
	s->last_eob_length = 7;
}

/* ends the current block, sending it stored, with the static trees or with its own, whichever is shortest */
// @retail 0x2cdf70
void __stdcall function_2cdf70(s_deflate_state *s, char *buffer, dword stored_length, long eof)
{
	dword optimal_bytes, static_bytes;
	long max_index = 0;

	if (s->level > 0)
	{
		if (s->data_type == 2)
			function_2ce570(s);
		function_2cd220(s, &s->literal_descriptor);
		function_2cd220(s, &s->distance_descriptor);
		max_index = function_2cda00(s);
		optimal_bytes = (s->optimal_length + 3 + 7) >> 3;
		static_bytes = (s->static_length + 3 + 7) >> 3;
		if (static_bytes <= optimal_bytes)
			optimal_bytes = static_bytes;
	}
	else
		optimal_bytes = static_bytes = stored_length + 5;
	if (stored_length + 4 <= optimal_bytes && buffer != NULL)
		function_2cdce0(s, buffer, stored_length, eof);
	else if (static_bytes == optimal_bytes)
	{
		SEND_BITS(s, (1 << 1) + eof, 3);
		function_2ce140(s, g_44fb40, g_44ffc0);
	}
	else
	{
		SEND_BITS(s, (2 << 1) + eof, 3);
		function_2cda70(s, s->literal_descriptor.max_code + 1, s->distance_descriptor.max_code + 1, max_index + 1);
		function_2ce140(s, s->dynamic_literal_tree, s->dynamic_distance_tree);
	}
	function_2cce20(s);
	if (eof)
		function_2ce680(s);
}

/* sends the block's literals and matches with the given trees */
// @retail 0x2ce140
void __stdcall function_2ce140(s_deflate_state *s, s_tree_node const *literal_tree, s_tree_node const *distance_tree)
{
	unsigned distance;
	long lc;
	unsigned lx = 0;
	unsigned code;
	long extra;

	if (s->last_literal != 0)
	{
		do
		{
			distance = s->distance_buffer[lx];
			lc = s->literal_buffer[lx++];
			if (distance == 0)
			{
				SEND_CODE(s, lc, literal_tree);
			}
			else
			{
				code = g_450238[lc];
				SEND_CODE(s, code + LITERALS + 1, literal_tree);
				extra = g_44f9f0[code];
				if (extra != 0)
				{
					lc -= g_450338[code];
					SEND_BITS(s, lc, extra);
				}
				distance--;
				code = DISTANCE_CODE(distance);
				SEND_CODE(s, code, distance_tree);
				extra = g_44fa68[code];
				if (extra != 0)
				{
					distance -= g_4503b0[code];
					SEND_BITS(s, distance, extra);
				}
			}
		} while (lx < s->last_literal);
	}
	SEND_CODE(s, END_BLOCK, literal_tree);
	s->last_eob_length = literal_tree[END_BLOCK].dl.length;
}

/* guesses from the literal counts whether the block is text */
// @retail 0x2ce570
void __stdcall function_2ce570(s_deflate_state *s)
{
	long n = 0;
	unsigned ascii_frequency = 0;
	unsigned binary_frequency = 0;

	while (n < 7)
		binary_frequency += s->dynamic_literal_tree[n++].fc.frequency;
	while (n < 128)
		ascii_frequency += s->dynamic_literal_tree[n++].fc.frequency;
	while (n < LITERALS)
		binary_frequency += s->dynamic_literal_tree[n++].fc.frequency;
	s->data_type = (byte)(binary_frequency > (ascii_frequency >> 2) ? 0 : 1);
}

/* puts out whole bytes of the bit buffer, keeping at most 7 bits */
// @retail 0x2ce600
void __stdcall function_2ce600(s_deflate_state *s)
{
	if (s->bit_valid == 16)
	{
		PUT_SHORT(s, s->bit_buffer);
		s->bit_buffer = 0;
		s->bit_valid = 0;
	}
	else if (s->bit_valid >= 8)
	{
		PUT_BYTE(s, (byte)s->bit_buffer);
		s->bit_buffer >>= 8;
		s->bit_valid -= 8;
	}
}

/* puts out what is left in the bit buffer, padding it to a byte */
// @retail 0x2ce680
void __stdcall function_2ce680(s_deflate_state *s)
{
	if (s->bit_valid > 8)
	{
		PUT_SHORT(s, s->bit_buffer);
	}
	else if (s->bit_valid > 0)
	{
		PUT_BYTE(s, (byte)s->bit_buffer);
	}
	s->bit_buffer = 0;
	s->bit_valid = 0;
}

/* copies a stored block to the pending output, after its length and the length's complement when header is set */
// @retail 0x2ce6f0
void __stdcall function_2ce6f0(s_deflate_state *s, char *buffer, unsigned length, long header)
{
	function_2ce680(s);
	s->last_eob_length = 8;
	if (header)
	{
		PUT_SHORT(s, (word)length);
		PUT_SHORT(s, (word)~length);
	}
	while (length--)
	{
		PUT_BYTE(s, *buffer++);
	}
}
