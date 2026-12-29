/* port/graphics/host/vulkan_watch_half.c simulates a chip that rounds shader results to half precision.
   RelaxedPrecision allows this rounding. A PC driver can still calculate everything at full precision.
   The watch inserts instructions that round results to the nearest value a 16-bit float can hold
   before it sends the shader to the driver.

   WATCH_HALF=1 selects marked floating-point scalars and vectors, including loads from marked
   variables. See half_result for the instructions it skips. WATCH_HALF=texels selects only marked
   texture samples, as on a chip that keeps other results at full precision. */

#include "vulkan_watch.h"

/* the instructions this file reads or writes, by the numbers SPIR-V gives them. MARK_HALF is no instruction. It is the
   number of the RelaxedPrecision decoration. For OP_SAMPLE_EXPLICIT_LOD the port supplies
   gradients so the chip can choose the level of detail (graphics_shader_light.c). */
enum
{
	OP_TYPE_FLOAT = 22, OP_TYPE_VECTOR = 23, OP_LOAD = 61, OP_SAMPLE = 87,
	OP_SAMPLE_EXPLICIT_LOD = 88, OP_TO_HALF = 116, OP_PHI = 245, OP_FUNCTION = 54, MARK_HALF = 0
};

/* OpQuantizeToF16 has an instruction word, a result type, a result ID and an operand. */
enum { ROUNDING_WORDS = 4 };

/* how many results were rounded, in all shaders (write_log) */
unsigned long halves_rounded;

/* what is known of each result ID in a shader, a bit each */
enum { ID_MARKED = 1, ID_FLOATS = 2 };

/* Record which IDs are marked and which identify float or float vector types. */
static void half_note_ids(uint32_t const *words, size_t count, unsigned char *id_notes, uint32_t id_bound)
{
	size_t k;
	for (k = WORDS_HEAD; k < count && words[k] >> 16; k += words[k] >> 16)
	{
		uint32_t const length = words[k] >> 16, op = words[k] & 0xffff;
		uint32_t id;
		if (length > count - k)
			break;
		if (length < 3)
			continue;
		id = words[k + 1];
		if (id >= id_bound)
			continue;
		if (op == OP_DECORATE && words[k + 2] == MARK_HALF)
			id_notes[id] |= ID_MARKED;
		if (op == OP_TYPE_FLOAT || (op == OP_TYPE_VECTOR && words[k + 2] < id_bound && id_notes[words[k + 2]] & ID_FLOATS))
			id_notes[id] |= ID_FLOATS;
	}
}

/* Return 1 if the chip rounds this instruction's floating-point result to half precision, and 0 otherwise.
   The caller starts checking instructions at the first OpFunction.
   The result must be marked or come from a load of a marked variable. With texels_alone set, only texture reads count.
   word[1] is the result's type and word[2] is its ID. Skip variable and function declarations and instructions
   of fewer than four words. Also skip OpPhi, which selects a value based on which path reaches it. */
static int half_result(uint32_t const *word, unsigned char const *id_notes, uint32_t id_bound, int texels_alone)
{
	uint32_t const op = word[0] & 0xffff, length = word[0] >> 16;
	if (length < ROUNDING_WORDS || op == OP_VARIABLE || op == OP_PHI || op == OP_FUNCTION)
		return 0;
	if (word[1] >= id_bound || word[2] >= id_bound || !(id_notes[word[1]] & ID_FLOATS))
		return 0;
	if (texels_alone && op != OP_SAMPLE && op != OP_SAMPLE_EXPLICIT_LOD)
		return 0;
	return id_notes[word[2]] & ID_MARKED || (op == OP_LOAD && word[3] < id_bound && id_notes[word[3]] & ID_MARKED);
}

/* Return a copy of the shader with rounding instructions and put its length in words in COUNT.
   The copy has room for twice the words. That is enough because a rounding instruction has four words
   and half_result accepts no shorter instruction.
   The caller frees the copy. Return NULL if WATCH_HALF is unset, the shader has no eligible
   results, the ID bound is missing, zero or too large, or allocation fails.
   On NULL the caller uses the original shader and its original length. */
uint32_t *half_shader(uint32_t const *words, size_t *count)
{
	char const *asked = getenv("WATCH_HALF");
	int const texels_alone = asked && !strcmp(asked, "texels");
	uint32_t const id_bound = *count >= WORDS_HEAD ? words[ID_BOUND_WORD] : 0;
	unsigned char *id_notes;
	uint32_t *out;
	unsigned long rounded = 0;
	size_t k, at = WORDS_HEAD;
	int inside = 0;
	if (!asked || !id_bound || id_bound >= RESULT_ID_LIMIT)
		return NULL;
	id_notes = calloc(id_bound, 1);
	out = malloc(*count * 2 * sizeof(*out));
	if (!id_notes || !out)
	{
		free(id_notes);
		free(out);
		return NULL;
	}
	half_note_ids(words, *count, id_notes, id_bound);
	memcpy(out, words, WORDS_HEAD * sizeof(*out));
	for (k = WORDS_HEAD; k < *count && words[k] >> 16; k += words[k] >> 16)
	{
		uint32_t const length = words[k] >> 16;
		if (length > *count - k)
			break;
		memcpy(out + at, words + k, length * sizeof(*out));
		inside |= (words[k] & 0xffff) == OP_FUNCTION;
		if (inside && half_result(words + k, id_notes, id_bound, texels_alone))
		{
			/* Give the original instruction a new result ID. The rounding instruction takes
			   the original ID so later instructions read the rounded value without any changes. */
			uint32_t const full = id_bound + (uint32_t)rounded++;
			out[at + 2] = full;
			out[at + length] = ROUNDING_WORDS << 16 | OP_TO_HALF;
			out[at + length + 1] = words[k + 1];
			out[at + length + 2] = words[k + 2];
			out[at + length + 3] = full;
			at += ROUNDING_WORDS;
		}
		at += length;
	}
	out[ID_BOUND_WORD] = id_bound + (uint32_t)rounded;
	free(id_notes);
	*count = at;
	__sync_add_and_fetch(&halves_rounded, rounded);
	if (rounded)
		return out;
	free(out);
	return NULL;
}
