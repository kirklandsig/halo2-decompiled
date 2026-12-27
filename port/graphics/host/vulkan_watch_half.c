/* port/graphics/host/vulkan_watch_half.c: WATCH_HALF, a chip that keeps in 16-bit floats what a shader marks for half
   precision (RelaxedPrecision).

   The mark only allows it, and a PC's driver works out everything in full. So each marked result is rounded here to
   the nearest number that a 16-bit float holds before the shader goes to the driver. WATCH_HALF=1 does it to every
   marked result, WATCH_HALF=texels to the texture reads alone, as a chip may that has the rest in full. */

#include "vulkan_watch.h"

/* the instructions this file reads or writes, by the numbers SPIR-V gives them */
enum
{
	OP_TYPE_FLOAT = 22, OP_TYPE_VECTOR = 23, OP_VARIABLE = 59, OP_LOAD = 61, OP_DECORATE = 71, OP_SAMPLE = 87,
	OP_SAMPLE_BY = 88, OP_TO_HALF = 116, OP_PHI = 245, OP_FUNCTION = 54, MARK_HALF = 0
};
enum { WORDS_HEAD = 5, WORDS_NAMES = 3 };   /* the words before the first instruction; which of them is the most names */

/* how many results were rounded, in all shaders (write_log) */
unsigned long halves_rounded;

/* what is known of each name in a shader, a bit each */
enum { NAME_MARKED = 1, NAME_FLOATS = 2 };

/* Notes in NAMES which results are marked and which types are floats or vectors of them. */
static void half_names(uint32_t const *words, size_t count, unsigned char *names, uint32_t most)
{
	size_t k;
	for (k = WORDS_HEAD; k < count && words[k] >> 16; k += words[k] >> 16)
	{
		uint32_t const length = words[k] >> 16, op = words[k] & 0xffff;
		uint32_t name;
		if (length > count - k)
			break;
		if (length < 3)
			continue;
		name = words[k + 1];
		if (name >= most)
			continue;
		if (op == OP_DECORATE && words[k + 2] == MARK_HALF)
			names[name] |= NAME_MARKED;
		if (op == OP_TYPE_FLOAT || (op == OP_TYPE_VECTOR && words[k + 2] < most && names[words[k + 2]] & NAME_FLOATS))
			names[name] |= NAME_FLOATS;
	}
}

/* Whether this instruction of a function gives floats that the chip keeps in half precision: a marked result, or what is
   read from a marked variable. */
static int half_result(uint32_t const *word, unsigned char const *names, uint32_t most, int texels_alone)
{
	uint32_t const op = word[0] & 0xffff, length = word[0] >> 16;
	if (length < 4 || op == OP_VARIABLE || op == OP_PHI || op == OP_FUNCTION || word[1] >= most || word[2] >= most ||
		!(names[word[1]] & NAME_FLOATS))
		return 0;
	if (texels_alone && op != OP_SAMPLE && op != OP_SAMPLE_BY)
		return 0;
	return names[word[2]] & NAME_MARKED || (op == OP_LOAD && word[3] < most && names[word[3]] & NAME_MARKED);
}

/* A copy of a shader's words with each such result rounded, the caller's to free, and its length in COUNT. NULL without
   WATCH_HALF, or for a shader with nothing marked. */
uint32_t *half_shader(uint32_t const *words, size_t *count)
{
	char const *asked = getenv("WATCH_HALF");
	int const texels_alone = asked && !strcmp(asked, "texels");
	uint32_t const most = *count >= WORDS_HEAD ? words[WORDS_NAMES] : 0;
	unsigned char *names;
	uint32_t *out;
	unsigned long rounded = 0;
	size_t k, at = WORDS_HEAD;
	int inside = 0;
	if (!asked || !most || most >= 0x400000)
		return NULL;
	names = calloc(most, 1);
	out = malloc(*count * 2 * sizeof(*out));
	if (!names || !out)
	{
		free(names);
		free(out);
		return NULL;
	}
	half_names(words, *count, names, most);
	memcpy(out, words, WORDS_HEAD * sizeof(*out));
	for (k = WORDS_HEAD; k < *count && words[k] >> 16; k += words[k] >> 16)
	{
		uint32_t const length = words[k] >> 16;
		if (length > *count - k)
			break;
		memcpy(out + at, words + k, length * sizeof(*out));
		inside |= (words[k] & 0xffff) == OP_FUNCTION;
		if (inside && half_result(words + k, names, most, texels_alone))
		{
			/* the instruction gives a name of its own, and the old name is that rounded */
			uint32_t const full = most + (uint32_t)rounded++;
			out[at + 2] = full;
			out[at + length] = 4u << 16 | OP_TO_HALF;
			out[at + length + 1] = words[k + 1];
			out[at + length + 2] = words[k + 2];
			out[at + length + 3] = full;
			at += 4;
		}
		at += length;
	}
	out[WORDS_NAMES] = most + (uint32_t)rounded;
	free(names);
	*count = at;
	__sync_add_and_fetch(&halves_rounded, rounded);
	if (rounded)
		return out;
	free(out);
	return NULL;
}
